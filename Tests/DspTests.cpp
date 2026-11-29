// Headless DSP regression tests for AnonymousVoice.
// Exits 0 on success; prints a line per check.
#include <JuceHeader.h>
#include "Audio/DspEngine.h"
#include "Audio/VirtualMicOutput.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    int failures = 0;

    void check(bool ok, const char* name, const char* detail = "")
    {
        std::printf("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", name,
                    (detail != nullptr && detail[0] != '\0') ? " - " : "", detail);
        if (! ok)
            ++failures;
    }

    // Goertzel magnitude of `freq` over `x`.
    float goertzel(const float* x, int n, double freq, double sampleRate)
    {
        const double w = 2.0 * 3.14159265358979323846 * freq / sampleRate;
        const double coeff = 2.0 * std::cos(w);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s0 = static_cast<double>(x[i]) + coeff * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        return static_cast<float>(std::sqrt(s1 * s1 + s2 * s2 - coeff * s1 * s2)) * 2.0f
               / static_cast<float>(n);
    }

    // Sum of Goertzel power across a frequency grid (band energy estimate).
    double bandEnergy(const float* x, int n, double fLo, double fHi, double sampleRate, int bins = 24)
    {
        double total = 0.0;
        for (int b = 0; b < bins; ++b)
        {
            const double f = fLo + (fHi - fLo) * (bins == 1 ? 0.5 : static_cast<double>(b) / (bins - 1));
            const double m = goertzel(x, n, f, sampleRate);
            total += m * m;
        }
        return total;
    }

    //==========================================================================
    void testVirtualMicFifo()
    {
        VirtualMicOutput fifo;
        fifo.prepare(4096);

        std::vector<float> in(3000), out(3000);
        for (int i = 0; i < 3000; ++i)
            in[(size_t) i] = static_cast<float>(i);

        fifo.pushMono(in.data(), 3000);
        check(fifo.getBufferedSamples() == 3000, "FIFO buffers pushed samples");

        const int got = fifo.popMono(out.data(), 3000);
        check(got == 3000, "FIFO pops all samples");
        bool ordered = true;
        for (int i = 0; i < got; ++i)
            if (std::abs(out[(size_t) i] - static_cast<float>(i)) > 0.0f)
                ordered = false;
        check(ordered, "FIFO preserves sample order");

        // Overflow: fill beyond capacity, dropped counter must increase.
        fifo.reset();
        std::vector<float> big(8192, 1.0f);
        fifo.pushMono(big.data(), 8192);
        check(fifo.getDroppedSamples() > 0, "FIFO counts dropped samples on overflow");
        check(fifo.getBufferedSamples() <= 4096, "FIFO never exceeds capacity");
    }

    //==========================================================================
    void testNoNaNAtExtremes()
    {
        DspEngine engine;
        engine.prepare(48000.0, 512, 2);

        auto& p = engine.parameters();
        p.bypassMask.store(0u);
        p.gateThresholdDb.store(-80.0f);
        p.compressorThresholdDb.store(0.0f);
        p.compressorRatio.store(20.0f);
        p.distortionDrive.store(1.0f);
        p.chorusDepth.store(1.0f);
        p.reverbMix.store(1.0f);
        p.limiterThresholdDb.store(-12.0f);
        p.outputGain.store(4.0f);
        p.pitchSemitones.store(12.0f);
        p.formantSemitones.store(-12.0f);
        p.mix.store(1.0f);
        p.eqLowShelfDb.store(12.0f);
        p.eqMidDb.store(-12.0f);
        p.eqHighShelfDb.store(12.0f);

        juce::Random rng(42);
        juce::AudioBuffer<float> buf(2, 512);
        bool allFinite = true;

        for (int block = 0; block < 80; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = buf.getWritePointer(ch);
                for (int i = 0; i < 512; ++i)
                    d[i] = rng.nextFloat() * 2.0f - 1.0f;
            }
            engine.process(buf, 0, 512);
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* d = buf.getReadPointer(ch);
                for (int i = 0; i < 512; ++i)
                    if (! std::isfinite(d[i]))
                        allFinite = false;
            }
        }
        check(allFinite, "No NaN/Inf at parameter extremes");

        // Silence in -> finite out.
        buf.clear();
        engine.process(buf, 0, 512);
        bool silentFinite = true;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* d = buf.getReadPointer(ch);
            for (int i = 0; i < 512; ++i)
                if (! std::isfinite(d[i]))
                    silentFinite = false;
        }
        check(silentFinite, "Silence stays finite");
    }

    //==========================================================================
    void testDryIdentity(double mixValue, uint32_t bypass, const char* label)
    {
        DspEngine engine;
        engine.prepare(48000.0, 512, 1);

        auto& p = engine.parameters();
        p.bypassMask.store(bypass);
        p.mix.store(static_cast<float>(mixValue));
        p.outputGain.store(1.0f);
        p.pitchSemitones.store(0.0f);
        p.formantSemitones.store(0.0f);

        const int total = DspEngine::kDryDelayLength + 8192;
        std::vector<float> input((size_t) total), output((size_t) total);

        for (int i = 0; i < total; ++i)
            input[(size_t) i] = 0.5f * std::sin(2.0 * 3.14159265358979323846 * 220.0 * i / 48000.0);

        juce::AudioBuffer<float> buf(1, 512);
        int written = 0;
        while (written < total)
        {
            const int n = juce::jmin(512, total - written);
            std::copy_n(input.data() + written, n, buf.getWritePointer(0));
            engine.process(buf, 0, n);
            std::copy_n(buf.getReadPointer(0), n, output.data() + written);
            written += n;
        }

        const int D = DspEngine::kDryDelayLength;
        double maxErr = 0.0;
        for (int i = D + 256; i < total; ++i)
            maxErr = juce::jmax(maxErr, static_cast<double>(std::abs(output[(size_t) i] - input[(size_t) (i - D)])));

        char detail[128];
        std::snprintf(detail, sizeof(detail), "maxErr=%.2e mix=%.2f mask=0x%x", maxErr, mixValue, (unsigned) bypass);
        check(maxErr < 1.0e-4, label, detail);
    }

    //==========================================================================
    void testPitchShift(double semitones, double expectedHz)
    {
        DspEngine engine;
        engine.prepare(48000.0, 512, 1);

        auto& p = engine.parameters();
        // Bypass everything except pitch.
        p.bypassMask.store(0x1FFu & ~0x02u);
        p.mix.store(1.0f);
        p.outputGain.store(1.0f);
        p.pitchSemitones.store(static_cast<float>(semitones));
        p.formantSemitones.store(0.0f);

        const double sr = 48000.0;
        const double f0 = 440.0;
        const int warmup = DspEngine::kDryDelayLength + 4096;
        const int measure = 8192;
        const int total = warmup + measure;

        std::vector<float> input((size_t) total), output((size_t) total);
        for (int i = 0; i < total; ++i)
            input[(size_t) i] = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * f0 * i / sr));

        juce::AudioBuffer<float> buf(1, 512);
        int written = 0;
        while (written < total)
        {
            const int n = juce::jmin(512, total - written);
            std::copy_n(input.data() + written, n, buf.getWritePointer(0));
            engine.process(buf, 0, n);
            std::copy_n(buf.getReadPointer(0), n, output.data() + written);
            written += n;
        }

        const float* y = output.data() + warmup;
        // Coarse scan to find the peak.
        double bestF = 0.0;
        double bestM = -1.0;
        for (double f = 80.0; f <= 1600.0; f += 4.0)
        {
            const double m = goertzel(y, measure, f, sr);
            if (m > bestM)
            {
                bestM = m;
                bestF = f;
            }
        }

        const double err = std::abs(bestF - expectedHz) / expectedHz;
        char detail[128];
        std::snprintf(detail, sizeof(detail), "peak=%.1f Hz expected=%.1f Hz err=%.1f%%",
                      bestF, expectedHz, err * 100.0);
        check(err <= 0.08, semitones >= 0 ? "Pitch +12 shifts 440 -> ~880 Hz" : "Pitch -12 shifts 440 -> ~220 Hz",
              detail);

        // Dominant energy should be at the target, not the original.
        const double atTarget = goertzel(y, measure, expectedHz, sr);
        const double atOriginal = goertzel(y, measure, f0, sr);
        check(atTarget > atOriginal * 1.5f, "Target frequency dominates the original");
    }

    //==========================================================================
    void testFormantWarp()
    {
        DspEngine engine;
        engine.prepare(48000.0, 512, 1);

        auto& p = engine.parameters();
        // Bypass everything except formant.
        p.bypassMask.store(0x1FFu & ~0x04u);
        p.mix.store(1.0f);
        p.outputGain.store(1.0f);
        p.pitchSemitones.store(0.0f);
        p.formantSemitones.store(12.0f);

        const double sr = 48000.0;
        const int warmup = DspEngine::kDryDelayLength + 8192;
        const int measure = 16384;
        const int total = warmup + measure;

        // Synthetic "vowel": harmonic series with formant peaks at ~500 and ~1500 Hz.
        std::vector<float> input((size_t) total), output((size_t) total);
        for (int i = 0; i < total; ++i)
        {
            const double t = static_cast<double>(i) / sr;
            double s = 0.0;
            for (int n = 1; n <= 60; ++n)
            {
                const double f = 140.0 * n;
                if (f > 8000.0)
                    break;
                const double env = std::exp(-0.5 * std::pow((f - 500.0) / 180.0, 2))
                                 + 0.35 * std::exp(-0.5 * std::pow((f - 1500.0) / 350.0, 2));
                s += env * std::sin(2.0 * 3.14159265358979323846 * f * t) / std::sqrt(static_cast<double>(n));
            }
            input[(size_t) i] = static_cast<float>(0.15 * s);
        }

        juce::AudioBuffer<float> buf(1, 512);
        int written = 0;
        while (written < total)
        {
            const int n = juce::jmin(512, total - written);
            std::copy_n(input.data() + written, n, buf.getWritePointer(0));
            engine.process(buf, 0, n);
            std::copy_n(buf.getReadPointer(0), n, output.data() + written);
            written += n;
        }

        // +12 st formant shift should move F1 energy from ~500 Hz toward ~1000 Hz.
        const double f1In  = bandEnergy(input.data() + warmup, measure, 420.0, 580.0, sr);
        const double f1Out = bandEnergy(output.data() + warmup, measure, 420.0, 580.0, sr);
        const double upIn  = bandEnergy(input.data() + warmup, measure, 900.0, 1150.0, sr);
        const double upOut = bandEnergy(output.data() + warmup, measure, 900.0, 1150.0, sr);

        char detail[192];
        std::snprintf(detail, sizeof(detail),
                      "F1 in=%.5f out=%.5f | shifted-up in=%.5f out=%.5f (x%.1f)",
                      f1In, f1Out, upIn, upOut, upIn > 1e-12 ? upOut / upIn : 0.0);

        const bool f1Dropped = f1Out < f1In * 0.75;
        const bool upBoosted = upOut > upIn * 5.0 && upOut > f1Out * 0.02;
        check(f1Dropped && upBoosted, "Formant +12 moves F1 energy upward", detail);
    }

    //==========================================================================
    void testTestTone()
    {
        DspEngine engine;
        engine.prepare(48000.0, 512, 1);

        auto& p = engine.parameters();
        p.bypassMask.store(0x1FFu); // neutral wet path
        p.mix.store(1.0f);
        p.outputGain.store(1.0f);

        engine.triggerTestSignal(48000);

        juce::AudioBuffer<float> buf(1, 512);
        double energy = 0.0;
        for (int block = 0; block < 94; ++block) // ~1 s
        {
            buf.clear();
            engine.process(buf, 0, 512);
            energy += static_cast<double>(buf.getMagnitude(0, 0, 512));
        }
        check(energy > 1.0, "TEST VOICE tone produces audible output");

        const float* y = buf.getReadPointer(0);
        const double peak = goertzel(y, 512, 440.0, 48000.0);
        check(peak > 0.05, "Test tone energy at 440 Hz");
    }
}

int main()
{
    std::printf("AnonymousVoice DSP tests\n");

    testVirtualMicFifo();
    testNoNaNAtExtremes();

    // mix=0 must be an exact delay of the input (all effects still running).
    testDryIdentity(0.0, 0u, "mix=0 is exact input delay D (all effects active)");
    // mix=0 with everything bypassed - dry path only.
    testDryIdentity(0.0, 0x1FFu, "mix=0 is exact input delay D (all bypassed)");

    testPitchShift(+12.0, 880.0);
    testPitchShift(-12.0, 220.0);

    testFormantWarp();
    testTestTone();

    if (failures == 0)
    {
        std::printf("All DSP tests passed.\n");
        return 0;
    }
    std::printf("%d DSP test(s) failed.\n", failures);
    return 1;
}
