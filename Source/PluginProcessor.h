#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

#include "DSP/CapturedHit.h"
#include "DSP/TransientDetector.h"
#include "DSP/ParticleSystem.h"
#include "DSP/EchoEvent.h"
#include "DSP/DelaySync.h"
#include "DSP/WetFinisher.h"
#include "PresetManager.h"

//==============================================================================
// Particle Delay
//
// A physics-inspired delay. Input transients release virtual particles from the
// centre of a 2D box; gravity drops them onto the floor and they bounce there,
// losing energy each time. Every floor bounce replays the stereo transient that
// spawned that particle. The particle state decides where, how loud, and how
// bright each replay is:
//
//   x position   -> stereo pan   elapsed time -> audible bounce window
//   energy       -> gain         impact speed -> brightness (low-pass cutoff)
//
// The particle physics runs at a fixed 250 Hz control rate, independent of the
// host sample rate. The default gravity/scatter/decay values are tuned for that
// tick rate (~4 ms), which is what spaces the echoes out into musical taps
// rather than an audio-rate buzz. (Velocity, gravity and decay are all per-tick,
// so the control rate is the single knob that scales the whole sim in wall time.)
class ParticleDelayAudioProcessor : public juce::AudioProcessor
{
public:
    ParticleDelayAudioProcessor();
    ~ParticleDelayAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Host bypass drives the same BYPASS parameter as the editor button, so it
    // gets the click-free crossfade in processBlock.
    juce::AudioProcessorParameter* getBypassParameter() const override
    {
        return apvts.getParameter ("BYPASS");
    }

    //==========================================================================
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Cover the worst case: max Feedback stretches a particle's life to ~20 s
    // (see ParticleSystem effMaxAge), matching the maximum delay window.
    double getTailLengthSeconds() const override { return juce::jmax (maxDelayMs * 0.001, 20.0) + 0.2; }

    //==========================================================================
    // Programs are the factory presets, surfaced in the host's preset menu.
    int getNumPrograms() override { return presetManager.getNumFactoryPresets(); }
    int getCurrentProgram() override { return juce::jmax (0, presetManager.getCurrentFactoryIndex()); }
    void setCurrentProgram (int index) override
    {
        if (index >= 0 && index < presetManager.getNumFactoryPresets())
            presetManager.applyFactoryPreset (index);
    }
    const juce::String getProgramName (int index) override { return presetManager.getFactoryPresetName (index); }
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    // The saved state also carries the preset selection and A/B slots (see
    // PresetManager::writeSessionState).
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Reset every parameter to its default value (the editor's Reset button),
    // which leaves no preset current.
    void resetToDefaults();

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;

    // Factory + user preset handling (used by the editor's preset bar and the
    // host program interface). Declared after apvts so its reference is valid.
    PresetManager presetManager { *this, apvts };

    // Used by the editor's visualiser (safe to call from the message thread).
    int getParticleSnapshot (ParticleSystem::ParticleSnapshot* dest, int maxOut) const
    {
        return particleSystem.getSnapshot (dest, maxOut);
    }

    // Threshold parameter range (dBFS).
    static constexpr float minThresholdDb     = -60.0f;
    static constexpr float defaultThresholdDb = -16.5f;   // ~0.15 linear

    // Latest input peak (0..1), for the editor's threshold meter. Lock-free.
    float getInputLevel() const noexcept
    {
        return inputLevel.load (std::memory_order_relaxed);
    }

    // The echo window actually in use (after tempo sync) and the tempo it was
    // derived from, published each block for the editor. Lock-free.
    float getEffectiveDelayMinMs() const noexcept { return effectiveDelayMinMs.load (std::memory_order_relaxed); }
    float getEffectiveDelayMaxMs() const noexcept { return effectiveDelayMaxMs.load (std::memory_order_relaxed); }
    double getLastBpm() const noexcept            { return lastBpm.load (std::memory_order_relaxed); }

   #if defined (PARTICLEDELAY_ENABLE_TEST_HOOKS)
    int getActiveReplayVoiceCountForTests() const noexcept
    {
        return activeVoiceCount;
    }

    float getOverlapGainForTests() const noexcept
    {
        return overlapGainSmoothed.getCurrentValue();
    }
   #endif

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //==========================================================================
    // A live replay of one captured stereo transient.
    struct ReplayVoice
    {
        uint64_t sourceId = 0;
        int captureSlot = -1;
        float gain = 1.0f;
        float pan = 0.5f;
        float lpCoeff = 1.0f;
        float lpStateLeft = 0.0f;
        float lpStateRight = 0.0f;
        float lastLevel = 0.0f;
        int currentSample = 0;
        int attackSamples = 1;
        int releaseSamples = 1;
        // Samples to wait before the first replayed sample, so the echo starts
        // on the exact sample its bounce reached the floor (at most ~2 ticks).
        int startDelay = 0;
    };

    void triggerReplay (const EchoEvent& e, float smoothness);
    void clearEngine();

    // SPIKE: synthetic hits for repeatable UI benchmarks. PD_BENCH_HITS=1 adds a
    // 12 ms noise burst to the input every 450 ms. Output is silenced while
    // PD_BENCH_HITS is set (see also PD_BENCH in the editor). Off unless the environment asks for it.
    void injectBenchHits (juce::AudioBuffer<float>&, int numSamples);
    bool benchHits = false;
    int benchCountdown = 0;
    int benchBurstPos = -1;
    juce::Random benchRandom;
    void pushWetFinisherParameters();
    void retireSource (uint64_t sourceId);
    void removeReplayVoice (int index);

    //==========================================================================
    CapturedHitBank   capturedHits;
    StereoSafetyLimiter wetLimiter;
    WetFinisher       wetFinisher;
    TransientDetector transientDetector;
    ParticleSystem    particleSystem;

    std::vector<EchoEvent> echoEvents;   // refilled each control tick
    static constexpr int maxReplayVoices = 256;
    std::array<ReplayVoice, maxReplayVoices> activeVoices;
    int activeVoiceCount = 0;

    juce::SmoothedValue<float> mixSmoothed;
    juce::SmoothedValue<float> outputSmoothed;

    // Slews the wet overlap-normalisation gain so the level doesn't jump when a
    // replay voice starts or ends.
    juce::SmoothedValue<float> overlapGainSmoothed;

    // Click-free bypass crossfade (1 = processing, 0 = dry).
    juce::SmoothedValue<float> bypassFade;
    bool engineCleared = false;

    // Decaying input peak published for the editor's threshold meter.
    std::atomic<float> inputLevel { 0.0f };
    std::atomic<float> effectiveDelayMinMs { 60.0f };
    std::atomic<float> effectiveDelayMaxMs { 6000.0f };
    std::atomic<double> lastBpm { 120.0 };
    float inputLevelEnv = 0.0f;

    // Fixed control rate for the particle physics. Lower = slower, more spaced-out
    // scatter and bounces (everything in the sim is per-tick, so this scales it all).
    static constexpr double controlRateHz = 250.0;
    double samplesPerControlTick = 192.0;
    double controlAccumulator    = 0.0;

    // Samples processed since prepareToPlay: the clock hits and echo starts use.
    int64_t samplePosition = 0;

    static constexpr float maxDelayMs = 20000.0f;

    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParticleDelayAudioProcessor)
};
