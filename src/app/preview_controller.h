// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_APP_PREVIEW_CONTROLLER_H
#define DAVID303TTL_WFCTTL_APP_PREVIEW_CONTROLLER_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>

#include "core/constants.h"
#include "app/preview_request.h"

namespace david303ttl::wfcTTL::app {

struct PreviewDeviceOption
{
    std::string deviceId;
    std::string deviceName;
};

enum class HostAudio
{
    Open,
    Offline
};

class PreviewController
    : private juce::ChangeListener
{
  public:
    using DeviceDisconnectHandler = std::function<void(const std::string &)>;

    explicit PreviewController(HostAudio hostAudio = HostAudio::Open);
    ~PreviewController();

    [[nodiscard]] bool initialize(std::string &error);
    void shutdown();

    [[nodiscard]] bool startPlayback(PreviewRequest request, float gainDb, bool muted, std::string &error);
    void stopPlayback();
    void setGainDb(float gainDb);
    void setMuted(bool muted);

    [[nodiscard]] std::vector<PreviewDeviceOption> outputDevices() const;
    [[nodiscard]] bool setOutputDevice(const std::string &deviceId, std::string &error);
    [[nodiscard]] float currentDeviceSampleRate() const;
    [[nodiscard]] int underrunCount() const noexcept;
    void setDeviceDisconnectHandler(DeviceDisconnectHandler handler);

  private:
    class LoopingPreviewSource : public juce::AudioSource
    {
      public:
        LoopingPreviewSource();
        ~LoopingPreviewSource() override;

        void prepareToPlay(int, double sampleRate) override;
        void releaseResources() override;
        void getNextAudioBlock(const juce::AudioSourceChannelInfo &bufferToFill) override;
        void setLoop(PreviewRequest request);
        void clearLoop();
        void setGainDb(float gainDb);
        void setMuted(bool muted);
        [[nodiscard]] int underrunCount() const noexcept;

      private:
        static constexpr float kDefaultOutputSampleRate = static_cast<float>(core::constants::kDefaultSampleRate);
        static constexpr float kUnityGain = 1.0f;
        static constexpr float kSilentEnvelope = 0.0f;
        static constexpr int kMinimumRampSamples = 1;

        struct LoopRequest
        {
            PreviewRequest audio;
            int targetSampleRate;
        };

        void startRenderWorker();
        void renderWorkerMain();
        [[nodiscard]] static std::vector<float> prepareLoop(const LoopRequest &request);
        void queueLoop(std::optional<LoopRequest> request);
        [[nodiscard]] bool popSample(float &sample) noexcept;

        std::atomic<float> outputSampleRate_{kDefaultOutputSampleRate};
        std::atomic<float> targetLinearGain_{kUnityGain};
        std::atomic<bool> muted_{false};
        std::atomic<bool> activeRequested_{false};
        std::atomic<bool> running_{false};
        std::atomic<int> underruns_{0};

        std::vector<float> ringBuffer_;
        std::atomic<uint64_t> readIndex_{0};
        std::atomic<uint64_t> writeIndex_{0};
        std::atomic<uint64_t> discardBeforeIndex_{0};

        std::mutex workerMutex_;
        std::condition_variable workerCv_;
        std::optional<LoopRequest> pendingLoop_;
        bool pendingLoopDirty_{false};
        std::thread renderWorker_;
        std::vector<float> activeLoop_;
        double renderPosition_{0.0};
        float smoothedGain_{kUnityGain};
        float envelope_{kSilentEnvelope};
        int gainRampSamples_{kMinimumRampSamples};
        int envelopeRampSamples_{kMinimumRampSamples};
    };

    void changeListenerCallback(juce::ChangeBroadcaster *source) override;
    void notifyDeviceDisconnected(const std::string &message);

    std::unique_ptr<LoopingPreviewSource> source_;
    juce::AudioSourcePlayer sourcePlayer_;
    juce::AudioDeviceManager deviceManager_;
    bool hostAudioEnabled_{true};
    bool initialized_{false};
    mutable std::mutex deviceDisconnectHandlerMutex_;
    DeviceDisconnectHandler deviceDisconnectHandler_;
};

}

#endif
