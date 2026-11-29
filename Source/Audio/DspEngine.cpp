#include "DspEngine.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kPi = 3.14159265358979323846;

    inline float clampSemitones(float st) noexcept
    {
        return juce::jlimit(-12.0f, 12.0f, st);
    }
}

//==============================================================================
void DspEngine::prepare(double sampleRate, int maxBlockSize, int numChannelsIn)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock = juce::jmax(16, maxBlockSize);
    numChannels = juce::jmax(1, numChannelsIn);

    // --- pitch ---
    pitchBuffers.resize((size_t) numChannels);
    pitchGrains.resize((size_t) numChannels);
    pitchSpawnCounter.resize((size_t) numChannels);
    pitchNextGrain.resize((size_t) numChannels);
    pitchWritePos.resize((size_t) numChannels);
    pitchReadBase.resize((size_t) numChannels);

    hannTable.resize(kGrainSize);
    for (int i = 0; i < kGrainSize; ++i)
        hannTable[(size_t) i] = 0.5f * (1.0f - std::cos(static_cast<float>(2.0 * kPi * i / kGrainSize)));

    // --- formant ---
    formantChannels.resize((size_t) numChannels);
    for (auto& fc : formantChannels)
    {
        fc.inputFifo.assign(kFftSize, 0.0f);
        fc.olaBuffer.assign(kFftSize, 0.0f);
        fc.fftRe.assign(kFftSize, 0.0f);
        fc.fftIm.assign(kFftSize, 0.0f);
        fc.window.assign(kFftSize, 0.0f);
        fc.envBands.assign(kBandCount, 0.0f);
        for (int i = 0; i < kFftSize; ++i)
            fc.window[(size_t) i] = std::sqrt(0.5f * (1.0f - std::cos(static_cast<float>(2.0 * kPi * i / kFftSize))));
    }

    // Log-spaced band edges over bins [1, N/2].
    const float maxBin = static_cast<float>(kFftSize / 2);
    const float logMax = std::log(maxBin);
    for (int b = 0; b <= kBandCount; ++b)
        bandEdges[(size_t) b] = std::pow(maxBin, static_cast<float>(b) / static_cast<float>(kBandCount));

    binBandIdx[0] = 0.0f;
    for (int k = 1; k <= kFftSize / 2; ++k)
    {
        const float idx = static_cast<float>(kBandCount) * std::log(static_cast<float>(k)) / logMax;
        binBandIdx[(size_t) k] = idx;
        binBandIdx[(size_t) (kFftSize - k)] = idx;
    }

    // --- EQ ---
    eqLow.resize((size_t) numChannels);
    eqMid.resize((size_t) numChannels);
    eqHigh.resize((size_t) numChannels);

    // --- chorus / reverb / dry ---
    const auto maxDelaySamples = juce::jmax(64, static_cast<int>(currentSampleRate * 0.030));
    chorusDelayBuffer.setSize(numChannels, maxDelaySamples + 2, false, true, true);
    reverb.setSampleRate(currentSampleRate);

    dryDelayBuffer.setSize(numChannels, kDryDelayLength, false, true, true);
    dryScratch.setSize(numChannels, maxBlock, false, false, true);

    updateEqCoefficients();
    reset();
}

void DspEngine::reset()
{
    compressorEnvelope = 0.0f;
    chorusWritePosition = 0;
    chorusPhase = 0.0f;
    chorusDelayBuffer.clear();
    reverb.reset();

    dryWritePos = 0;
    dryDelayBuffer.clear();
    dryScratch.clear();

    testRequest.store(0);
    testRemaining = 0;
    testPhase = 0.0f;

    pitchRatio = 1.0f;
    formantShift = 0.0f;
    formantCoeffsDirty = true;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        std::fill(pitchBuffers[(size_t) ch].begin(), pitchBuffers[(size_t) ch].end(), 0.0f);
        pitchWritePos[(size_t) ch] = 0;
        pitchSpawnCounter[(size_t) ch] = 0;
        pitchNextGrain[(size_t) ch] = 0;
        pitchReadBase[(size_t) ch] = -static_cast<double>(kPitchHistory);

        // Seed grain 0; grain 1 spawns one hop later from the ratio-aligned cursor.
        auto& g0 = pitchGrains[(size_t) ch][0];
        g0.readPos = pitchReadBase[(size_t) ch];
        g0.phase = 0;
        g0.active = true;
        auto& g1 = pitchGrains[(size_t) ch][1];
        g1.active = false;
        g1.phase = 0;
        g1.readPos = 0.0;
        pitchNextGrain[(size_t) ch] = 1;
        pitchReadBase[(size_t) ch] += static_cast<double>(kGrainSize / 2) * 1.0; // ratio starts at 1

        auto& fc = formantChannels[(size_t) ch];
        std::fill(fc.inputFifo.begin(), fc.inputFifo.end(), 0.0f);
        std::fill(fc.olaBuffer.begin(), fc.olaBuffer.end(), 0.0f);
        fc.writePos = 0;
        fc.olaRead = 0;
        fc.hopCounter = 0;
        fc.totalIn = 0;

        for (auto* eq : { &eqLow, &eqMid, &eqHigh })
            (*eq)[(size_t) ch].reset();
    }
}

//==============================================================================
void DspEngine::triggerTestSignal(int numSamples) noexcept
{
    if (numSamples > 0)
        testRequest.store(numSamples);
}

void DspEngine::spawnGrain(int channel)
{
    auto& grains = pitchGrains[(size_t) channel];
    const int idx = pitchNextGrain[(size_t) channel];
    auto& g = grains[(size_t) idx];

    // Keep the spawn cursor inside a safe latency window behind the write head.
    const auto writePos = static_cast<double>(pitchWritePos[(size_t) channel]);
    auto& base = pitchReadBase[(size_t) channel];
    const double targetLat = static_cast<double>(kPitchHistory);
    const double lat = writePos - base;
    if (lat > targetLat * 1.5 || lat < targetLat * 0.5)
        base = writePos - targetLat;

    g.readPos = base;
    g.phase = 0;
    g.active = true;

    // Advance by hop * ratio so consecutive grains meet at the same read
    // position during the overlap - phase-aligned OLA, no pitch smearing.
    base += static_cast<double>(kGrainSize / 2) * static_cast<double>(pitchRatio);

    pitchNextGrain[(size_t) channel] = idx ^ 1;
    pitchSpawnCounter[(size_t) channel] = 0;
}

float DspEngine::readPitchBuffer(int channel, double position) const noexcept
{
    const auto& buf = pitchBuffers[(size_t) channel];
    double p = std::fmod(position, static_cast<double>(kPitchBufferSize));
    if (p < 0.0)
        p += static_cast<double>(kPitchBufferSize);

    const int i0 = static_cast<int>(p) & kPitchMask;
    const int i1 = (i0 + 1) & kPitchMask;
    const float frac = static_cast<float>(p - std::floor(p));
    return buf[(size_t) i0] + frac * (buf[(size_t) i1] - buf[(size_t) i0]);
}

//==============================================================================
void DspEngine::fftRadix2(std::vector<float>& re, std::vector<float>& im, bool inverse)
{
    const int n = static_cast<int>(re.size());

    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
        {
            std::swap(re[(size_t) i], re[(size_t) j]);
            std::swap(im[(size_t) i], im[(size_t) j]);
        }
    }

    for (int len = 2; len <= n; len <<= 1)
    {
        const float ang = static_cast<float>(2.0 * kPi / len) * (inverse ? 1.0f : -1.0f);
        const float wr = std::cos(ang);
        const float wi = std::sin(ang);

        for (int i = 0; i < n; i += len)
        {
            float curR = 1.0f, curI = 0.0f;
            for (int j = 0; j < len / 2; ++j)
            {
                const int a = i + j;
                const int b = i + j + len / 2;
                const float ur = re[(size_t) a], ui = im[(size_t) a];
                const float vr = re[(size_t) b] * curR - im[(size_t) b] * curI;
                const float vi = re[(size_t) b] * curI + im[(size_t) b] * curR;
                re[(size_t) a] = ur + vr;
                im[(size_t) a] = ui + vi;
                re[(size_t) b] = ur - vr;
                im[(size_t) b] = ui - vi;
                const float nwr = curR * wr - curI * wi;
                curI = curR * wi + curI * wr;
                curR = nwr;
            }
        }
    }

    if (inverse)
    {
        const float inv = 1.0f / static_cast<float>(n);
        for (int i = 0; i < n; ++i)
        {
            re[(size_t) i] *= inv;
            im[(size_t) i] *= inv;
        }
    }
}

void DspEngine::processFormantFrame(int channel)
{
    auto& fc = formantChannels[(size_t) channel];

    // Extract the last kFftSize input samples (frame ends at the sample just written).
    for (int j = 0; j < kFftSize; ++j)
    {
        int idx = fc.writePos - kFftSize + j;
        if (idx < 0)
            idx += kFftSize;
        fc.fftRe[(size_t) j] = fc.inputFifo[(size_t) idx] * fc.window[(size_t) j];
        fc.fftIm[(size_t) j] = 0.0f;
    }

    fftRadix2(fc.fftRe, fc.fftIm, false);

    // Magnitudes for bins 0..N/2.
    const int half = kFftSize / 2;
    std::vector<float> mag((size_t) (half + 1));
    for (int k = 0; k <= half; ++k)
        mag[(size_t) k] = std::sqrt(fc.fftRe[(size_t) k] * fc.fftRe[(size_t) k]
                                    + fc.fftIm[(size_t) k] * fc.fftIm[(size_t) k]);

    // 48-band log envelope from magnitudes.
    auto& env = fc.envBands;
    for (int b = 0; b < kBandCount; ++b)
    {
        int lo = static_cast<int>(std::ceil(bandEdges[(size_t) b]));
        int hi = static_cast<int>(std::floor(bandEdges[(size_t) (b + 1)]));
        lo = juce::jmax(1, lo);
        hi = juce::jmin(half, hi);
        if (hi < lo)
            hi = lo;

        float sum = 0.0f;
        int n = 0;
        for (int k = lo; k <= hi; ++k)
        {
            sum += mag[(size_t) k];
            ++n;
        }
        env[(size_t) b] = n > 0 ? sum / static_cast<float>(n) : 0.0f;
    }

    const auto sampleEnv = [&env](float x) noexcept
    {
        x = juce::jlimit(0.0f, static_cast<float>(kBandCount - 1), x);
        const int i = static_cast<int>(x);
        const int j = juce::jmin(i + 1, kBandCount - 1);
        const float f = x - static_cast<float>(i);
        return env[(size_t) i] * (1.0f - f) + env[(size_t) j] * f;
    };

    // Frequency shift of the envelope by formantShift semitones.
    const float r = std::pow(2.0f, formantShift / 12.0f);
    const float delta = static_cast<float>(kBandCount) * std::log(r) / std::log(static_cast<float>(kFftSize / 2));

    const float eps = 1.0e-8f;
    for (int k = 1; k <= half; ++k)
    {
        const float e = sampleEnv(binBandIdx[(size_t) k]);
        const float warped = sampleEnv(binBandIdx[(size_t) k] - delta);

        float gain = 1.0f;
        if (e > eps)
            gain = juce::jlimit(0.1f, 10.0f, warped / e);

        fc.fftRe[(size_t) k] *= gain;
        fc.fftIm[(size_t) k] *= gain;

        if (k > 0 && k < half)
        {
            const int mirror = kFftSize - k;
            fc.fftRe[(size_t) mirror] *= gain;
            fc.fftIm[(size_t) mirror] *= gain;
        }
    }
    // DC stays untouched (gain 1).

    fftRadix2(fc.fftRe, fc.fftIm, true);

    // Synthesis window + overlap-add starting at the next output sample.
    for (int j = 0; j < kFftSize; ++j)
    {
        const float s = fc.fftRe[(size_t) j] * fc.window[(size_t) j];
        int idx = fc.olaRead + j;
        if (idx >= kFftSize)
            idx -= kFftSize;
        fc.olaBuffer[(size_t) idx] += s;
    }
}

//==============================================================================
void DspEngine::updateEqCoefficients()
{
    const auto fs = static_cast<float>(currentSampleRate);

    const auto designLowShelf = [fs](Biquad& bq, float freq, float gainDb)
    {
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = 2.0f * static_cast<float>(kPi) * freq / fs;
        const float cw = std::cos(w0), sw = std::sin(w0);
        const float alpha = sw / 2.0f * std::sqrt((A + 1.0f / A) * (1.0f / 0.9f - 1.0f) + 2.0f);
        const float sq = 2.0f * std::sqrt(A) * alpha;

        const float b0 = A * ((A + 1.0f) - (A - 1.0f) * cw + sq);
        const float b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cw);
        const float b2 = A * ((A + 1.0f) - (A - 1.0f) * cw - sq);
        const float a0 = (A + 1.0f) + (A - 1.0f) * cw + sq;
        const float a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cw);
        const float a2 = (A + 1.0f) + (A - 1.0f) * cw - sq;

        bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0;
        bq.a1 = a1 / a0; bq.a2 = a2 / a0;
    };

    const auto designHighShelf = [fs](Biquad& bq, float freq, float gainDb)
    {
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = 2.0f * static_cast<float>(kPi) * freq / fs;
        const float cw = std::cos(w0), sw = std::sin(w0);
        const float alpha = sw / 2.0f * std::sqrt((A + 1.0f / A) * (1.0f / 0.9f - 1.0f) + 2.0f);
        const float sq = 2.0f * std::sqrt(A) * alpha;

        const float b0 = A * ((A + 1.0f) + (A - 1.0f) * cw + sq);
        const float b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw);
        const float b2 = A * ((A + 1.0f) + (A - 1.0f) * cw - sq);
        const float a0 = (A + 1.0f) - (A - 1.0f) * cw + sq;
        const float a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cw);
        const float a2 = (A + 1.0f) - (A - 1.0f) * cw - sq;

        bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0;
        bq.a1 = a1 / a0; bq.a2 = a2 / a0;
    };

    const auto designPeak = [fs](Biquad& bq, float freq, float gainDb, float q)
    {
        const float A = std::pow(10.0f, gainDb / 40.0f);
        const float w0 = 2.0f * static_cast<float>(kPi) * freq / fs;
        const float cw = std::cos(w0), sw = std::sin(w0);
        const float alpha = sw / 2.0f / q;

        const float b0 = 1.0f + alpha * A;
        const float b1 = -2.0f * cw;
        const float b2 = 1.0f - alpha * A;
        const float a0 = 1.0f + alpha / A;
        const float a1 = -2.0f * cw;
        const float a2 = 1.0f - alpha / A;

        bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0;
        bq.a1 = a1 / a0; bq.a2 = a2 / a0;
    };

    const float lowDb = params.eqLowShelfDb.load();
    const float midDb = params.eqMidDb.load();
    const float highDb = params.eqHighShelfDb.load();

    for (int ch = 0; ch < numChannels; ++ch)
    {
        designLowShelf(eqLow[(size_t) ch], 120.0f, lowDb);
        designPeak(eqMid[(size_t) ch], 1000.0f, midDb, 0.9f);
        designHighShelf(eqHigh[(size_t) ch], 6000.0f, highDb);
    }
}

//==============================================================================
void DspEngine::process(juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    if (numSamples <= 0 || buffer.getNumChannels() <= 0)
        return;

    // Keep scratch capacity (rare path; normal blocks are <= maxBlock).
    if (dryScratch.getNumSamples() < numSamples || dryScratch.getNumChannels() < buffer.getNumChannels())
        dryScratch.setSize(buffer.getNumChannels(), numSamples, false, false, true);

    const int channels = juce::jmin(buffer.getNumChannels(), numChannels);
    const uint32_t mask = params.bypassMask.load();

    // Neutralise pitch/formant when bypassed so latency stays constant.
    pitchRatio = (mask & (1u << 1)) != 0u
        ? 1.0f
        : std::pow(2.0f, clampSemitones(params.pitchSemitones.load()) / 12.0f);
    formantShift = (mask & (1u << 2)) != 0u ? 0.0f : clampSemitones(params.formantSemitones.load());

    // --- test tone replaces the live input ---
    int request = testRequest.exchange(0);
    if (request > 0)
    {
        testRemaining = request;
        testPhase = 0.0f;
    }

    const float testInc = static_cast<float>(2.0 * kPi * 440.0 / currentSampleRate);
    if (testRemaining > 0)
    {
        const int n = juce::jmin(numSamples, testRemaining);
        auto* ch0 = buffer.getWritePointer(0, startSample);
        for (int i = 0; i < n; ++i)
        {
            ch0[i] = 0.5f * std::sin(testPhase);
            testPhase += testInc;
            if (testPhase > static_cast<float>(2.0 * kPi))
                testPhase -= static_cast<float>(2.0 * kPi);
        }
        for (int ch = 1; ch < channels; ++ch)
            buffer.copyFrom(ch, startSample, buffer, 0, startSample, n);
        testRemaining -= n;
    }

    // --- capture delayed dry path (exact kDryDelayLength-sample delay) ---
    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* line = dryDelayBuffer.getWritePointer(ch);
            const float delayed = line[dryWritePos];
            line[dryWritePos] = buffer.getSample(ch, startSample + i);
            dryScratch.getWritePointer(ch)[i] = delayed;
        }
        dryWritePos = (dryWritePos + 1) % kDryDelayLength;
    }

    // --- Gate ---
    if ((mask & 1u) == 0u)
    {
        const auto gateThreshold = juce::Decibels::decibelsToGain(params.gateThresholdDb.load());
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = buffer.getWritePointer(ch, startSample);
            for (int i = 0; i < numSamples; ++i)
            {
                if (std::abs(x[i]) < gateThreshold)
                    x[i] *= 0.18f;
            }
        }
    }

    // --- Pitch (granular OLA) ---
    {
        const auto hop = kGrainSize / 2;
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = buffer.getWritePointer(ch, startSample);
            auto& buf = pitchBuffers[(size_t) ch];
            auto& grains = pitchGrains[(size_t) ch];
            int& writePos = pitchWritePos[(size_t) ch];
            int& spawnCounter = pitchSpawnCounter[(size_t) ch];

            for (int i = 0; i < numSamples; ++i)
            {
                if (spawnCounter >= hop)
                    spawnGrain(ch);

                buf[(size_t) writePos] = x[i];

                float out = 0.0f;
                for (auto& g : grains)
                {
                    if (! g.active || g.phase >= kGrainSize)
                    {
                        g.active = false;
                        continue;
                    }
                    out += readPitchBuffer(ch, g.readPos) * hannTable[(size_t) g.phase];
                    g.readPos += static_cast<double>(pitchRatio);
                    ++g.phase;
                    if (g.phase >= kGrainSize)
                        g.active = false;
                }

                x[i] = out;
                writePos = (writePos + 1) & kPitchMask;
                ++spawnCounter;
            }
        }
    }

    // --- Formant (STFT envelope warp) ---
    for (int ch = 0; ch < channels; ++ch)
    {
        auto& fc = formantChannels[(size_t) ch];
        auto* x = buffer.getWritePointer(ch, startSample);

        for (int i = 0; i < numSamples; ++i)
        {
            fc.inputFifo[(size_t) fc.writePos] = x[i];
            fc.writePos = (fc.writePos + 1) % kFftSize;
            ++fc.totalIn;
            ++fc.hopCounter;

            float out = fc.olaBuffer[(size_t) fc.olaRead];
            fc.olaBuffer[(size_t) fc.olaRead] = 0.0f;
            fc.olaRead = (fc.olaRead + 1) % kFftSize;
            x[i] = out;

            if (fc.hopCounter >= kFormantHop)
            {
                fc.hopCounter = 0;
                if (fc.totalIn >= kFftSize)
                    processFormantFrame(ch);
            }
        }
    }

    // --- EQ ---
    if ((mask & (1u << 3)) == 0u)
    {
        updateEqCoefficients();
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = buffer.getWritePointer(ch, startSample);
            auto& lo = eqLow[(size_t) ch];
            auto& mid = eqMid[(size_t) ch];
            auto& hi = eqHigh[(size_t) ch];
            for (int i = 0; i < numSamples; ++i)
                x[i] = hi.processSample(mid.processSample(lo.processSample(x[i])));
        }
    }

    // --- Compressor + distortion (shared envelope, sample-outer) ---
    const bool useComp = (mask & (1u << 4)) == 0u;
    const bool useDist = (mask & (1u << 5)) == 0u;
    const auto compressorThreshold = juce::Decibels::decibelsToGain(params.compressorThresholdDb.load());
    const auto compressorRatio = juce::jmax(1.0f, params.compressorRatio.load());
    const auto drive = juce::jlimit(0.0f, 1.0f, params.distortionDrive.load());
    const auto attackCoeff = std::exp(-1.0f / static_cast<float>(0.005 * currentSampleRate));
    const auto releaseCoeff = std::exp(-1.0f / static_cast<float>(0.080 * currentSampleRate));
    const auto driveAmount = 1.0f + drive * 9.0f;

    if (useComp || useDist)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float magnitude = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
                magnitude = juce::jmax(magnitude, std::abs(buffer.getSample(ch, startSample + i)));

            float compGain = 1.0f;
            if (useComp)
            {
                if (magnitude > compressorEnvelope)
                    compressorEnvelope = attackCoeff * compressorEnvelope + (1.0f - attackCoeff) * magnitude;
                else
                    compressorEnvelope = releaseCoeff * compressorEnvelope + (1.0f - releaseCoeff) * magnitude;

                if (compressorEnvelope > compressorThreshold && compressorEnvelope > 0.0f)
                {
                    const auto overDb = juce::Decibels::gainToDecibels(compressorEnvelope / compressorThreshold);
                    const auto gainReductionDb = overDb - (overDb / compressorRatio);
                    compGain = juce::Decibels::decibelsToGain(-gainReductionDb);
                }
            }

            for (int ch = 0; ch < channels; ++ch)
            {
                float x = buffer.getSample(ch, startSample + i);
                if (useComp)
                    x *= compGain;
                if (useDist && drive > 0.001f)
                    x = (1.0f - drive) * x + drive * std::tanh(x * driveAmount);
                buffer.setSample(ch, startSample + i, x);
            }
        }
    }

    // --- Chorus ---
    if ((mask & (1u << 6)) == 0u)
    {
        const auto depth = juce::jlimit(0.0f, 1.0f, params.chorusDepth.load());
        if (depth > 0.0001f && chorusDelayBuffer.getNumSamples() > 2)
        {
            const auto delayBufferSize = chorusDelayBuffer.getNumSamples();
            const auto chorusChannels = juce::jmin(channels, chorusDelayBuffer.getNumChannels());
            const auto phaseIncrement = static_cast<float>(juce::MathConstants<double>::twoPi * 0.25 / currentSampleRate);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto mod = std::sin(chorusPhase);
                const auto delayMs = 7.0f + depth * 5.0f * mod;
                const auto delaySamples = juce::jlimit(1.0f, static_cast<float>(delayBufferSize - 2),
                                                      delayMs * static_cast<float>(currentSampleRate) / 1000.0f);

                auto readPosition = static_cast<float>(chorusWritePosition) - delaySamples;
                while (readPosition < 0.0f)
                    readPosition += static_cast<float>(delayBufferSize);

                const auto indexA = static_cast<int>(readPosition) % delayBufferSize;
                const auto indexB = (indexA + 1) % delayBufferSize;
                const auto frac = readPosition - std::floor(readPosition);

                for (int ch = 0; ch < chorusChannels; ++ch)
                {
                    auto* output = buffer.getWritePointer(ch, startSample);
                    auto* delay = chorusDelayBuffer.getWritePointer(ch);
                    const auto dryS = output[i];

                    delay[chorusWritePosition] = dryS;
                    const auto delayed = delay[indexA] + frac * (delay[indexB] - delay[indexA]);
                    output[i] = dryS * 0.70f + delayed * 0.30f;
                }

                chorusWritePosition = (chorusWritePosition + 1) % delayBufferSize;
                chorusPhase += phaseIncrement;
                if (chorusPhase >= juce::MathConstants<float>::twoPi)
                    chorusPhase -= juce::MathConstants<float>::twoPi;
            }
        }
    }

    // --- Reverb ---
    if ((mask & (1u << 7)) == 0u)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.22f;
        rp.damping = 0.55f;
        rp.wetLevel = juce::jlimit(0.0f, 0.5f, params.reverbMix.load());
        rp.dryLevel = 1.0f - rp.wetLevel;
        rp.width = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters(rp);

        if (channels >= 2)
            reverb.processStereo(buffer.getWritePointer(0, startSample),
                                 buffer.getWritePointer(1, startSample), numSamples);
        else
            reverb.processMono(buffer.getWritePointer(0, startSample), numSamples);
    }

    // --- Dry/wet mix, output gain, limiter ---
    const auto mix = juce::jlimit(0.0f, 1.0f, params.mix.load());
    const auto outputGain = params.outputGain.load();
    const auto limiter = juce::Decibels::decibelsToGain(params.limiterThresholdDb.load());
    const bool useLimiter = (mask & (1u << 8)) == 0u;

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* wet = buffer.getWritePointer(ch, startSample);
        const auto* dry = dryScratch.getReadPointer(ch);
        for (int i = 0; i < numSamples; ++i)
        {
            float y = dry[i] * (1.0f - mix) + wet[i] * mix;
            y *= outputGain;
            if (useLimiter)
                y = juce::jlimit(-limiter, limiter, y);
            wet[i] = y;
        }
    }
}
