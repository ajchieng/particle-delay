#include "TransientDetector.h"

namespace
{
    float onePoleCoefficient (double seconds, double sampleRate)
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }
}

void TransientDetector::prepare (double newSampleRate)
{
    sampleRate = std::isfinite (newSampleRate) && newSampleRate > 0.0
        ? newSampleRate
        : 44100.0;

    fastRelease = onePoleCoefficient (0.010, sampleRate);
    slowAttack  = onePoleCoefficient (0.025, sampleRate);
    slowRelease = onePoleCoefficient (0.250, sampleRate);

    // 50 ms minimum spacing between spawns.
    cooldownLength = (int) (0.050 * sampleRate);

    reset();
}

void TransientDetector::reset()
{
    fastEnv         = 0.0f;
    slowEnv         = 0.0f;
    armed           = true;
    cooldownSamples = 0;
}

bool TransientDetector::processSample (float left, float right, float threshold)
{
    const float mono = 0.5f * (std::abs (left) + std::abs (right));

    // Fast peak follower: instant attack, short release.
    fastEnv = juce::jmax (mono, fastEnv * fastRelease);

    // Slow follower of the fast envelope: the material's running level. It
    // still holds the *previous* level on the onset sample, which is what the
    // fast envelope is compared against.
    const float slowBefore = slowEnv;
    const float coeff = fastEnv > slowEnv ? slowAttack : slowRelease;
    slowEnv = fastEnv + coeff * (slowEnv - fastEnv);

    if (cooldownSamples > 0)
        --cooldownSamples;

    if (! armed)
    {
        if (fastEnv < slowEnv * rearmRatio)
            armed = true;
        return false;
    }

    const bool aboveFloor = fastEnv > threshold;
    const bool rising     = fastEnv > slowBefore * riseRatio;

    if (aboveFloor && rising && cooldownSamples == 0)
    {
        armed = false;
        cooldownSamples = cooldownLength;
        return true;
    }

    return false;
}
