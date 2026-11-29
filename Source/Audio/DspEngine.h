#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

class DspEngine final
{
public:
    DspEngine() = default;
    ~DspEngine() = default;

    // Latency constants - the wet path (pitch + STFT formant) delays the signal
    // by exactly these amounts; the dry path is delayed by latencySamples() so a
    // dry/wet mix stays phase-aligned and mix=0 is an exact delay of the input.
    static constexpr int kGrainSize        = 1024;
    static constexpr int kPitchHistory     = kGrainSize * 2 + 32;  // covers ratio <= 2 (+12 st)
    static constexpr int kFftSize          = 1024;
    static constexpr int kFormantHop       = kFftSize / 2;
    static constexpr int kFormantLatency   = kFftSize;
    static constexpr int kDryDelayLength   = kPitchHistory + kFormantLatency;

    struct Parameters
    {
        std::atomic<float> gateThresholdDb     { -45.0f };
        std::atomic<float> compressorThresholdDb { -18.0f };
        std::atomic<float> compressorRatio     { 4.0f };
        std::atomic<float> distortionDrive     { 0.08f };
        std::atomic<float> chorusDepth         { 0.06f };
        std::atomic<float> reverbMix           { 0.20f };
        std::atomic<float> limiterThresholdDb  { -1.0f };
        std::atomic<float> outputGain          { 1.0f };

        std::atomic<float> pitchSemitones      { 0.0f };
        std::atomic<float> formantSemitones    { 0.0f };
        std::atomic<float> mix                 { 1.0f };   // 0..1
        std::atomic<float> eqLowShelfDb        { 0.0f };
        std::atomic<float> eqMidDb             { 0.0f };
        std::atomic<float> eqHighShelfDb       { 0.0f };

        // bit i set => effect i bypassed. Bits follow the UI card order:
        // 0 Gate, 1 Pitch, 2 Formant, 3 EQ, 4 Compressor, 5 Distortion,
        // 6 Chorus, 7 Reverb, 8 Limiter.
        std::atomic<uint32_t> bypassMask { 0u };
    };

    void prepare(double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process(juce::AudioBuffer<float>& buffer, int startSample, int numSamples);

    // Replace the live input with a 440 Hz test tone for numSamples (audio-thread safe).
    void triggerTestSignal(int numSamples) noexcept;

    int latencySamples() const noexcept { return kDryDelayLength; }

    Parameters& parameters() noexcept { return params; }
    const Parameters& parameters() const noexcept { return params; }

private:
    // ---- granular OLA pitch shifter ----
    struct Grain
    {
        double  readPos     = 0.0;
        int     phase       = 0;
        bool    active      = false;
    };

    void spawnGrain(int channel);
    float readPitchBuffer(int channel, double position) const noexcept;

    // ---- STFT formant shifter ----
    void processFormantFrame(int channel);
    static void fftRadix2(std::vector<float>& re, std::vector<float>& im, bool inverse);

    // ---- RBJ biquad ----
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        float processSample(float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void reset() noexcept { z1 = z2 = 0.0f; }
    };

    void updateEqCoefficients();

    Parameters params;

    double currentSampleRate = 48000.0;
    int    maxBlock          = 512;
    int    numChannels       = 2;

    // dynamics state
    float compressorEnvelope = 0.0f;

    // pitch state (per channel)
    static constexpr int kPitchBufferSize = 8192; // power of two
    static constexpr int kPitchMask       = kPitchBufferSize - 1;
    std::vector<std::array<float, kPitchBufferSize>> pitchBuffers;
    std::vector<std::array<Grain, 2>> pitchGrains;
    std::vector<int>  pitchSpawnCounter;
    std::vector<int>  pitchNextGrain;
    std::vector<int>  pitchWritePos;
    std::vector<double> pitchReadBase;   // ratio-aligned grain spawn cursor
    std::vector<float> hannTable;
    float pitchRatio = 1.0f;

    // formant state (per channel)
    struct FormantChannel
    {
        std::vector<float> inputFifo;   // kFftSize
        std::vector<float> olaBuffer;   // kFftSize
        int writePos   = 0;             // inputFifo write index
        int olaRead    = 0;             // olaBuffer read index
        int hopCounter = 0;
        int totalIn    = 0;
        std::vector<float> fftRe, fftIm;
        std::vector<float> window;      // sqrt-Hann
        std::vector<float> envBands;    // kBandCount magnitudes
    };
    std::vector<FormantChannel> formantChannels;
    float formantShift = 0.0f; // semitones currently applied (0 when bypassed)
    bool  formantCoeffsDirty = true;

    static constexpr int kBandCount = 48;
    std::array<float, kBandCount + 1> bandEdges {};   // bin indices (continuous)
    std::array<float, kFftSize>       binBandIdx {};  // band index per FFT bin
    std::array<float, kFftSize>       binGainCap {};  // unused reserve

    // EQ
    std::vector<Biquad> eqLow, eqMid, eqHigh;

    // chorus
    juce::AudioBuffer<float> chorusDelayBuffer;
    int   chorusWritePosition = 0;
    float chorusPhase = 0.0f;

    // reverb
    juce::Reverb reverb;

    // dry delay + scratch
    juce::AudioBuffer<float> dryDelayBuffer;
    juce::AudioBuffer<float> dryScratch;
    int dryWritePos = 0;

    // test tone generator
    std::atomic<int> testRequest { 0 };
    int   testRemaining = 0;
    float testPhase     = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DspEngine)
};
