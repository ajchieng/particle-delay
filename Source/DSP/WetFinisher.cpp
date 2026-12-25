#include "WetFinisher.h"
#include <cmath>

namespace
{
    // G = g/(1+g) for a TPT one-pole at cutoff fc. Cutoff is clamped away from
    // 0 and Nyquist so tan() stays finite.
    float onePoleG (double fc, double fs)
    {
        fc = juce::jlimit (1.0, fs * 0.49, fc);
        const float g = std::tan ((float) (juce::MathConstants<double>::pi * fc / fs));
        return g / (1.0f + g);
    }
}

void WetFinisher::prepare (double newSampleRate)
{
    sampleRate = std::isfinite (newSampleRate) && newSampleRate > 0.0
        ? newSampleRate
        : 44100.0;

    // Size the all-pass ring buffers for the longest delay (Size = 1.0).
    for (int ch = 0; ch < 2; ++ch)
    {
        const float decorrel = ch == 1 ? rightDecorrelation : 1.0f;
        for (int s = 0; s < numAllpass; ++s)
        {
            baseDelaySamples[ch][s] = baseDelaysMs[(size_t) s] * decorrel * 0.001f * (float) sampleRate;
            diffuser[ch][s].prepareTo ((int) std::ceil (baseDelaySamples[ch][s]) + 4);
        }
    }

    highPassHz.reset (sampleRate, rampSeconds);
    lowPassHz.reset (sampleRate, rampSeconds);
    diffuseAmount.reset (sampleRate, rampSeconds);
    sizeScale.reset (sampleRate, 0.08);   // slower: gliding delay lengths bend pitch
    width.reset (sampleRate, rampSeconds);

    // Neutral defaults; the processor pushes real values every block.
    setHighPass (20.0f);
    setLowPass (20000.0f);
    setDiffuse (0.0f, 0.5f);
    setWidth (1.0f);
    snapToTargets();

    reset();
}

void WetFinisher::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        highPass[ch].reset();
        lowPass[ch].reset();
        for (int s = 0; s < numAllpass; ++s)
            diffuser[ch][s].reset();
    }
}

void WetFinisher::snapToTargets()
{
    highPassHz.setCurrentAndTargetValue (highPassHz.getTargetValue());
    lowPassHz.setCurrentAndTargetValue (lowPassHz.getTargetValue());
    diffuseAmount.setCurrentAndTargetValue (diffuseAmount.getTargetValue());
    sizeScale.setCurrentAndTargetValue (sizeScale.getTargetValue());
    width.setCurrentAndTargetValue (width.getTargetValue());
    updateFilterCoefficients();
}

void WetFinisher::setHighPass (float hz)
{
    highPassHz.setTargetValue (juce::jlimit (1.0f, 22000.0f, hz));
}

void WetFinisher::setLowPass (float hz)
{
    lowPassHz.setTargetValue (juce::jlimit (1.0f, 22000.0f, hz));
}

void WetFinisher::setDiffuse (float amount, float size)
{
    diffuseAmount.setTargetValue (juce::jlimit (0.0f, 1.0f, amount));
    sizeScale.setTargetValue (minSizeScale
                              + (1.0f - minSizeScale) * juce::jlimit (0.0f, 1.0f, size));
}

void WetFinisher::setWidth (float w)
{
    width.setTargetValue (juce::jlimit (0.0f, 2.0f, w));
}

void WetFinisher::updateFilterCoefficients()
{
    highPassG = onePoleG ((double) highPassHz.getCurrentValue(), sampleRate);
    lowPassG  = onePoleG ((double) lowPassHz.getCurrentValue(), sampleRate);
}

void WetFinisher::process (float& left, float& right)
{
    // Advance the cutoff glides; recompute the (tan) coefficients sparsely.
    if (highPassHz.isSmoothing() || lowPassHz.isSmoothing())
    {
        highPassHz.getNextValue();
        lowPassHz.getNextValue();
        if (--coefficientCountdown <= 0)
        {
            coefficientCountdown = coefficientInterval;
            updateFilterCoefficients();
        }
    }
    else if (coefficientCountdown > 0)
    {
        // The glide just finished: land exactly on the target coefficients.
        coefficientCountdown = 0;
        updateFilterCoefficients();
    }

    const float amount = diffuseAmount.getNextValue();
    const float scale  = sizeScale.getNextValue();

    float ch[2] = { left, right };

    for (int c = 0; c < 2; ++c)
    {
        float x = ch[c];

        // High-pass (complement of the one-pole low-pass), then low-pass.
        x -= highPass[c].lowpass (x, highPassG);
        x  = lowPass[c].lowpass (x, lowPassG);

        // Series all-pass diffuser, crossfaded against the dry filtered signal.
        // Kept running while the amount ramps down so fading it out is smooth.
        if (amount > 0.0f || diffuseAmount.isSmoothing())
        {
            float wet = x;
            for (int s = 0; s < numAllpass; ++s)
                wet = diffuser[c][s].process (wet, baseDelaySamples[c][s] * scale, allpassG);
            x += amount * (wet - x);
        }

        ch[c] = x;
    }

    // Stereo width via mid/side.
    const float w    = width.getNextValue();
    const float mid  = 0.5f * (ch[0] + ch[1]);
    const float side = 0.5f * (ch[0] - ch[1]) * w;
    left  = mid + side;
    right = mid - side;
}
