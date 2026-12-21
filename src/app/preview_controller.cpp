// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#include "app/preview_controller.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <utility>

#include <juce_audio_basics/juce_audio_basics.h>

#include "core/constants.h"
#include "core/diagnostic_log.h"
#include "dsp/loop_conditioning.h"
#include "dsp/analysis.h"
#include "export/packager_internal.h"

namespace david303ttl::wfcTTL::app {

namespace {
constexpr int kPreviewInputChannels = 0;
constexpr int kPreviewOutputChannels = 2;
constexpr int kUnderrunIncrement = 1;
constexpr double kDefaultPosition = 0.0;
constexpr float kMinPositiveRate = 0.0f;
constexpr float kMutedGain = 0.0f;
constexpr float kMsToSeconds = 0.001f;
constexpr float kEnvelopeActive = 1.0f;
constexpr float kEnvelopeInactive = 0.0f;
constexpr float kNoSampleValue = 0.0f;
constexpr float kZeroRate = 0.0f;
constexpr int kPreviewWorkerSleepMs = 2;
constexpr uint64_t kRingBufferCapacity = 32768U;
constexpr uint64_t kMinRingSpaceBeforeRender = 128U;
constexpr uint64_t kRenderChunkFrames = 512U;
constexpr float kGainSmoothingMs = 5.0f;
constexpr float kEdgeRampMs = 5.0f;
constexpr int kNoUnderruns = 0;
constexpr char kLogComponent[] = "preview";
constexpr double kRenderPositionStep = 1.0;
constexpr char kDeviceDisconnectedMessage[] = "Preview device disconnected. Restart preview explicitly.";
constexpr char kDeviceReopenFailedMessage[] = "Preview device unavailable. Restart preview explicitly.";

void logPreparationFailure(const core::Error &error)
{
    core::diagnostics::write(core::diagnostics::Level::Warning, kLogComponent,
                             "loop preparation failed error=" + std::string(core::toString(error.code)) +
                                 " message=" + error.message);
}
}

core::Result<std::vector<float>> preparePreviewAudio(const PreviewRequest &request, const int deviceSampleRate)
{
    const auto &preparation = request.preparation;
    if (!request.hasSamples() || preparation.sampleRate <= 0 || deviceSampleRate <= 0 || preparation.frameLength <= 0)
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }
    const auto source = std::span<const float>(*request.sourceSamples);
    const auto end = request.sourceStartSample + request.sourceSampleCount;
    if (end > static_cast<size_t>(std::numeric_limits<int>::max()))
    {
        return core::makeError(core::ErrorCode::InvalidAudio);
    }
    exporting::CycleInput cycle;
    if (request.sourceStartSample == 0 && request.sourceSampleCount == source.size())
        cycle.samples.assign(source.begin(), source.end());
    else
        cycle.samples = dsp::extractLoop(source, static_cast<int>(request.sourceStartSample), static_cast<int>(end));

    auto frame = exporting::prepareFrame(cycle, preparation);
    if (!frame)
        return frame.error();
    if (deviceSampleRate == preparation.sampleRate)
        return std::move(frame.value().samples);

    const auto deviceLength = std::max(1, static_cast<int>(std::round(
        static_cast<double>(preparation.frameLength) * deviceSampleRate / preparation.sampleRate)));
    return dsp::resampleLoopBandlimited(frame.value().samples, deviceLength, core::constants::kResamplerKernelRadius);
}

PreviewController::LoopingPreviewSource::LoopingPreviewSource() : ringBuffer_(static_cast<size_t>(kRingBufferCapacity))
{
    startRenderWorker();
}

PreviewController::LoopingPreviewSource::~LoopingPreviewSource()
{
    releaseResources();
}

void PreviewController::LoopingPreviewSource::releaseResources()
{
    const auto wasRunning = running_.exchange(false);
    if (!wasRunning)
    {
        return;
    }

    workerCv_.notify_one();
    if (renderWorker_.joinable())
    {
        renderWorker_.join();
    }
}

void PreviewController::LoopingPreviewSource::prepareToPlay(int, const double sampleRate)
{
    const auto rate = sampleRate > static_cast<double>(kMinPositiveRate)
                          ? static_cast<float>(sampleRate)
                          : static_cast<float>(core::constants::kDefaultSampleRate);
    outputSampleRate_.store(rate);
    gainRampSamples_ = std::max(kMinimumRampSamples, static_cast<int>(std::round(rate * (kGainSmoothingMs * kMsToSeconds))));
    envelopeRampSamples_ =
        std::max(kMinimumRampSamples, static_cast<int>(std::round(rate * (kEdgeRampMs * kMsToSeconds))));
    startRenderWorker();
}

void PreviewController::LoopingPreviewSource::getNextAudioBlock(const juce::AudioSourceChannelInfo &bufferToFill)
{
    bufferToFill.clearActiveBufferRegion();

    if (bufferToFill.buffer == nullptr)
    {
        return;
    }

    const auto targetGain = muted_.load() ? kMutedGain : targetLinearGain_.load();
    const auto active = activeRequested_.load();
    const auto envelopeTarget = active ? kEnvelopeActive : kEnvelopeInactive;
    const auto gainDelta = (targetGain - smoothedGain_) / static_cast<float>(gainRampSamples_);
    const auto envelopeDelta = (envelopeTarget - envelope_) / static_cast<float>(envelopeRampSamples_);

    bool blockUnderrun = false;

    for (int i = 0; i < bufferToFill.numSamples; ++i)
    {
        smoothedGain_ += gainDelta;
        envelope_ += envelopeDelta;

        float sample = kNoSampleValue;
        if (!popSample(sample) && envelope_ > kEnvelopeInactive && active)
        {
            blockUnderrun = true;
        }
        const auto value = sample * smoothedGain_ * envelope_;

        for (int channel = 0; channel < bufferToFill.buffer->getNumChannels(); ++channel)
        {
            bufferToFill.buffer->setSample(channel, bufferToFill.startSample + i, value);
        }
    }

    smoothedGain_ = juce::jlimit(kMutedGain, juce::Decibels::decibelsToGain(core::constants::kPreviewGainMaxDb), smoothedGain_);
    envelope_ = juce::jlimit(kEnvelopeInactive, kEnvelopeActive, envelope_);
    if (blockUnderrun)
    {
        underruns_.fetch_add(kUnderrunIncrement);
    }
}

void PreviewController::LoopingPreviewSource::setLoop(PreviewRequest request)
{
    const auto outputRate = outputSampleRate_.load();
    const auto targetSampleRate = outputRate > kMinPositiveRate
                                      ? static_cast<int>(outputRate)
                                      : core::constants::kDefaultSampleRate;
    queueLoop(LoopRequest{std::move(request), targetSampleRate});
}

std::vector<float> PreviewController::LoopingPreviewSource::prepareLoop(const LoopRequest &request)
{
    auto result = preparePreviewAudio(request.audio, request.targetSampleRate);
    if (!result)
    {
        logPreparationFailure(result.error());
        return {};
    }

    return std::move(result.value());
}

void PreviewController::LoopingPreviewSource::clearLoop()
{
    queueLoop(std::nullopt);
}

void PreviewController::LoopingPreviewSource::setGainDb(const float gainDb)
{
    targetLinearGain_.store(juce::Decibels::decibelsToGain(gainDb));
}

void PreviewController::LoopingPreviewSource::setMuted(const bool muted)
{
    muted_.store(muted);
}

int PreviewController::LoopingPreviewSource::underrunCount() const noexcept
{
    return underruns_.load();
}

void PreviewController::LoopingPreviewSource::startRenderWorker()
{
    if (!running_.exchange(true))
    {
        renderWorker_ = std::thread([this]() { renderWorkerMain(); });
    }
}

void PreviewController::LoopingPreviewSource::renderWorkerMain()
{
    while (running_.load())
    {
        std::optional<LoopRequest> request;
        bool pendingDirty = false;
        {
            std::unique_lock lock(workerMutex_);
            if (!pendingLoopDirty_ && running_.load())
            {
                workerCv_.wait_for(lock, std::chrono::milliseconds(kPreviewWorkerSleepMs));
            }
            if (!running_.load())
            {
                break;
            }
            if (pendingLoopDirty_)
            {
                request = std::move(pendingLoop_);
                pendingLoop_.reset();
                pendingLoopDirty_ = false;
                pendingDirty = true;
            }
        }

        if (pendingDirty)
        {
            auto prepared = request ? prepareLoop(*request) : std::vector<float>{};
            const std::scoped_lock lock(workerMutex_);
            if (pendingLoopDirty_ || !running_.load())
            {
                continue;
            }
            activeLoop_ = std::move(prepared);
            renderPosition_ = kDefaultPosition;
            discardBeforeIndex_.store(writeIndex_.load());
            activeRequested_.store(!activeLoop_.empty());
        }

        if (!activeRequested_.load() || activeLoop_.empty())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(kPreviewWorkerSleepMs));
            continue;
        }

        auto read = readIndex_.load();
        auto write = writeIndex_.load();
        const auto used = write - read;
        const auto freeSpace = kRingBufferCapacity - used;
        if (freeSpace < kMinRingSpaceBeforeRender)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(kPreviewWorkerSleepMs));
            continue;
        }

        const auto sampleCount = static_cast<uint32_t>(activeLoop_.size());
        const auto toWrite = std::min(freeSpace, kRenderChunkFrames);
        for (uint64_t i = 0; i < toWrite; ++i)
        {
            const auto index = static_cast<uint32_t>(renderPosition_) % sampleCount;
            ringBuffer_[static_cast<size_t>(write % kRingBufferCapacity)] = activeLoop_[index];
            ++write;
            renderPosition_ += kRenderPositionStep;
            while (renderPosition_ >= static_cast<double>(sampleCount))
            {
                renderPosition_ -= static_cast<double>(sampleCount);
            }
        }
        writeIndex_.store(write);
    }
}

void PreviewController::LoopingPreviewSource::queueLoop(std::optional<LoopRequest> request)
{
    {
        const std::scoped_lock lock(workerMutex_);
        if (!request)
        {
            activeRequested_.store(false);
        }
        pendingLoop_ = std::move(request);
        pendingLoopDirty_ = true;
    }
    workerCv_.notify_one();
}

bool PreviewController::LoopingPreviewSource::popSample(float &sample) noexcept
{
    auto read = readIndex_.load();
    const auto discardBefore = discardBeforeIndex_.load();
    if (discardBefore > read)
    {
        read = discardBefore;
    }
    const auto write = writeIndex_.load();
    if (write == read)
    {
        readIndex_.store(read);
        sample = kNoSampleValue;
        return false;
    }

    sample = ringBuffer_[static_cast<size_t>(read % kRingBufferCapacity)];
    ++read;
    readIndex_.store(read);
    return true;
}

PreviewController::PreviewController(const HostAudio hostAudio)
    : source_(std::make_unique<LoopingPreviewSource>()), hostAudioEnabled_(hostAudio == HostAudio::Open)
{
}

PreviewController::~PreviewController()
{
    shutdown();
}

bool PreviewController::initialize(std::string &error)
{
    if (initialized_)
    {
        return true;
    }

    if (!hostAudioEnabled_)
    {
        initialized_ = true;
        return true;
    }

    const auto initError = deviceManager_.initialise(kPreviewInputChannels, kPreviewOutputChannels, nullptr, true);
    if (initError.isNotEmpty())
    {
        error = initError.toStdString();
        core::diagnostics::write(core::diagnostics::Level::Error, kLogComponent, "device initialisation failed: " + error);
        return false;
    }

    sourcePlayer_.setSource(source_.get());
    deviceManager_.addAudioCallback(&sourcePlayer_);
    deviceManager_.addChangeListener(this);
    initialized_ = true;
    return true;
}

void PreviewController::shutdown()
{
    if (!initialized_)
    {
        return;
    }
    stopPlayback();
    sourcePlayer_.setSource(nullptr);
    deviceManager_.removeAudioCallback(&sourcePlayer_);
    deviceManager_.removeChangeListener(this);
    deviceManager_.closeAudioDevice();
    initialized_ = false;
}

bool PreviewController::startPlayback(PreviewRequest request, const float gainDb, const bool muted, std::string &error)
{
    if (!initialize(error))
    {
        return false;
    }
    source_->setLoop(std::move(request));
    source_->setGainDb(gainDb);
    source_->setMuted(muted);
    return true;
}

void PreviewController::stopPlayback()
{
    source_->clearLoop();
}

void PreviewController::setGainDb(const float gainDb)
{
    source_->setGainDb(gainDb);
}

void PreviewController::setMuted(const bool muted)
{
    source_->setMuted(muted);
}

std::vector<PreviewDeviceOption> PreviewController::outputDevices() const
{
    std::vector<PreviewDeviceOption> options;
    if (!initialized_)
    {
        return options;
    }

    auto *deviceType = deviceManager_.getCurrentDeviceTypeObject();
    if (deviceType == nullptr)
    {
        return options;
    }

    const auto names = deviceType->getDeviceNames(false);
    options.reserve(static_cast<size_t>(names.size()));
    for (const auto &name : names)
    {
        const auto deviceName = name.toStdString();
        options.push_back({deviceName, deviceName});
    }
    return options;
}

bool PreviewController::setOutputDevice(const std::string &deviceId, std::string &error)
{
    if (!initialized_)
    {
        error = "preview runtime is not initialized";
        return false;
    }

    if (!hostAudioEnabled_)
    {
        error = "host audio is disabled for this preview runtime";
        return false;
    }

    auto setup = juce::AudioDeviceManager::AudioDeviceSetup{};
    deviceManager_.getAudioDeviceSetup(setup);
    setup.outputDeviceName = juce::String(deviceId);
    const auto openError = deviceId == core::constants::kSystemOutputDeviceId
                               ? deviceManager_.initialiseWithDefaultDevices(kPreviewInputChannels,
                                                                            kPreviewOutputChannels)
                               : deviceManager_.setAudioDeviceSetup(setup, true);
    if (openError.isNotEmpty())
    {
        error = openError.toStdString();
        core::diagnostics::write(core::diagnostics::Level::Warning, kLogComponent, "device open failed: " + error);
        notifyDeviceDisconnected(kDeviceReopenFailedMessage);
        return false;
    }

    return true;
}

float PreviewController::currentDeviceSampleRate() const
{
    if (!initialized_)
    {
        return kZeroRate;
    }

    auto *device = deviceManager_.getCurrentAudioDevice();
    if (device == nullptr)
    {
        return kZeroRate;
    }
    return static_cast<float>(device->getCurrentSampleRate());
}

int PreviewController::underrunCount() const noexcept
{
    if (source_ == nullptr)
    {
        return kNoUnderruns;
    }
    return source_->underrunCount();
}

void PreviewController::setDeviceDisconnectHandler(DeviceDisconnectHandler handler)
{
    const std::scoped_lock lock(deviceDisconnectHandlerMutex_);
    deviceDisconnectHandler_ = std::move(handler);
}

void PreviewController::changeListenerCallback(juce::ChangeBroadcaster *source)
{
    if (source != &deviceManager_ || !initialized_)
    {
        return;
    }

    if (deviceManager_.getCurrentAudioDevice() == nullptr)
    {
        source_->clearLoop();
        core::diagnostics::write(core::diagnostics::Level::Warning, kLogComponent, "device disconnected");
        notifyDeviceDisconnected(kDeviceDisconnectedMessage);
    }
}

void PreviewController::notifyDeviceDisconnected(const std::string &message)
{
    DeviceDisconnectHandler handler;
    {
        const std::scoped_lock lock(deviceDisconnectHandlerMutex_);
        handler = deviceDisconnectHandler_;
    }
    if (handler)
    {
        handler(message);
    }
}

}
