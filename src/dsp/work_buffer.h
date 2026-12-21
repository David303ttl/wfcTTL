// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Pawel Marczak

#ifndef DAVID303TTL_WFCTTL_DSP_WORK_BUFFER_H
#define DAVID303TTL_WFCTTL_DSP_WORK_BUFFER_H

#include <complex>
#include <vector>

namespace david303ttl::wfcTTL::dsp {

struct WorkBuffer
{
    std::vector<float> real;
    std::vector<std::complex<float>> complex;
    std::vector<std::complex<float>> fftOutput;
    std::vector<float> magnitudes;

    void ensureReal(const size_t size)
    {
        if (real.size() < size)
        {
            real.resize(size);
        }
    }

    void ensureComplex(const size_t size)
    {
        if (complex.size() < size)
        {
            complex.resize(size);
        }
    }

    void ensureMagnitudes(const size_t size)
    {
        if (magnitudes.size() < size)
        {
            magnitudes.resize(size);
        }
    }
};

}

#endif
