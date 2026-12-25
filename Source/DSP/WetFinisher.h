#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

//==============================================================================
// Wet-bus "lush" finishing stage. Runs on the summed wet signal after overlap
// normalisation and before the safety limiter, then the processor mixes the
// result with the dry path. The chain, in order, is:
//
//   High-pass -> Low-pass -> Diffuse -> Width
//
// At its default settings (HP 20 Hz, LP 20 kHz, diffuse 0, width 1.0) the stage
// is transparent, so sessions that never touch the SPACE panel are unchanged.
//
// Allocation-free once prepared: the diffuser's all-pass ring buffers are sized
// for the longest delay (Size = 1) in prepare() and only indexed thereafter.
//
// The setters only set targets. Cutoffs glide (in log-frequency), width and
// diffuse amount ramp, and Size glides the all-pass delay lengths with a
// fractional read, so automation never zippers or clicks.
class WetFinisher
{
public:
    WetFinisher() = default;

    void prepare (double sampleRate);
    void reset();

    // Cutoffs in Hz; clamped internally. A 20 Hz high-pass / 20 kHz low-pass is
    // effectively bypassed.
    void setHighPass (float hz);
    void setLowPass (float hz);

    // amount 0..1 crossfades dry -> diffused; size 0..1 scales the all-pass
    // delay lengths (longer = a wider, slower smear).
    void setDiffuse (float amount, float size);

    // 0 = mono, 1 = unchanged, 2 = doubled stereo width (M/S side gain).
    void setWidth (float w);

    // Jump straight to the current targets (after prepare, before playback).
    void snapToTargets();

    void process (float& left, float& right);

    static constexpr double rampSeconds = 0.03;

private:
    static constexpr int numAllpass = 4;

    // Topology-preserving one-pole. process() returns the low-pass output; the
    // high-pass complement is (input - low-pass).
    struct OnePoleTPT
    {
        float z = 0.0f;
        void reset() noexcept { z = 0.0f; }
        float lowpass (float x, float G) noexcept
        {
            const float v = (x - z) * G;
            const float y = v + z;
            z = y + v;
            return y;
        }
    };

    // Schroeder all-pass: H(z) = (-g + z^-D) / (1 - g z^-D). Used in series to
    // smear transients into a diffuse tail. D is fractional (linear-interpolated
    // read) so Size changes glide instead of jumping the delay length.
    struct Allpass
    {
        std::vector<float> buffer;
        int writeIndex = 0;

        void prepareTo (int capacity)
        {
            buffer.assign ((size_t) juce::jmax (4, capacity), 0.0f);
            writeIndex = 0;
        }
        void reset()
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writeIndex = 0;
        }
        float process (float x, float delaySamples, float g) noexcept
        {
            const int size = (int) buffer.size();
            const float d = juce::jlimit (1.0f, (float) (size - 2), delaySamples);
            float readPos = (float) writeIndex - d;
            if (readPos < 0.0f)
                readPos += (float) size;
            const int i0 = (int) readPos;
            const int i1 = i0 + 1 < size ? i0 + 1 : 0;
            const float frac = readPos - (float) i0;
            const float vDelayed = buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);

            const float v = x + g * vDelayed;
            const float y = -g * v + vDelayed;
            buffer[(size_t) writeIndex] = v;
            if (++writeIndex >= size)
                writeIndex = 0;
            return y;
        }
    };

    void updateFilterCoefficients();

    double sampleRate = 44100.0;

    // Cutoff targets glide multiplicatively; G = g/(1+g) where g = tan(pi*fc/fs)
    // is recomputed every coefficientInterval samples while gliding.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> highPassHz { 20.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowPassHz  { 20000.0f };
    float highPassG = 0.0f;
    float lowPassG  = 1.0f;
    int coefficientCountdown = 0;
    static constexpr int coefficientInterval = 16;
    OnePoleTPT highPass[2];
    OnePoleTPT lowPass[2];

    Allpass diffuser[2][numAllpass];
    juce::SmoothedValue<float> diffuseAmount { 0.0f };
    juce::SmoothedValue<float> sizeScale     { 0.6f };
    float baseDelaySamples[2][numAllpass] {};   // delay at Size = 1, per channel

    juce::SmoothedValue<float> width { 1.0f };

    // Base all-pass delays (ms). The right channel is stretched a little for
    // stereo decorrelation; Size scales both between minSizeScale and 1.0.
    static constexpr std::array<float, numAllpass> baseDelaysMs { 13.6f, 19.2f, 27.3f, 38.4f };
    static constexpr float rightDecorrelation = 1.18f;
    static constexpr float minSizeScale       = 0.20f;
    static constexpr float allpassG           = 0.6f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WetFinisher)
};
