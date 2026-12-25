#pragma once

#include <JuceHeader.h>

//==============================================================================
// Detects note/hit onsets in the input so we know when to launch particles.
//
// Two envelopes track the rectified input:
//   - fast: instant attack, ~10 ms release (follows each hit's peak)
//   - slow: ~25 ms attack / ~250 ms release smoothing of the fast envelope
//           (follows the running level of the material)
//
// An onset fires when the fast envelope jumps at least `riseRatio` above the
// slow one *and* clears the absolute threshold. Comparing against the running
// level, not just a fixed line, keeps hits detectable over a sustained bed
// (compressed mixes, pads, dense loops), where a plain threshold crossing never
// re-arms. After firing, the detector re-arms once fast falls back near slow,
// and a 50 ms cooldown stops one hit from machine-gunning the spawner.
class TransientDetector
{
public:
    TransientDetector() = default;

    void prepare (double sampleRate);
    void reset();

    // threshold is a linear gain (the Threshold parameter converted from dB).
    // Returns true exactly once at the start of each detected transient.
    bool processSample (float left, float right, float threshold);

    // Fast must exceed slow by this factor (+6 dB) to count as an onset, and
    // fall back below rearmRatio (~+2 dB) before another can fire.
    static constexpr float riseRatio  = 2.0f;
    static constexpr float rearmRatio = 1.25f;

private:
    double sampleRate      = 44100.0;
    float  fastEnv         = 0.0f;
    float  slowEnv         = 0.0f;
    float  fastRelease     = 0.998f;  // recomputed in prepare()
    float  slowAttack      = 0.999f;  // recomputed in prepare()
    float  slowRelease     = 0.9999f; // recomputed in prepare()
    bool   armed           = true;
    int    cooldownSamples = 0;
    int    cooldownLength  = 0;       // ~50 ms, recomputed in prepare()

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransientDetector)
};
