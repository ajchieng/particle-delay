#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

#if JUCE_WEB_BROWSER

//==============================================================================
// SPIKE: the particle field drawn by a WebView (WebGL) instead of juce::Graphics.
//
// The page (Assets/Web/particle_view.html) is served from BinaryData through the
// WebBrowserComponent resource provider, so nothing touches the network or disk.
// A 60 Hz timer pulls the same lock-free snapshot the native view uses and emits
// it to the page as base64 float32 {x, y, energy} triples. Nothing is sent while
// the field stays empty, and the WebView itself drops events while hidden.
//
// Selected at runtime with PD_PARTICLE_VIEW=web so one binary can A/B both views.
class WebParticleView : public juce::Component,
                        private juce::Timer
{
public:
    explicit WebParticleView (ParticleDelayAudioProcessor&);
    ~WebParticleView() override;

    void resized() override;

    // True when the environment asks for this view (PD_PARTICLE_VIEW=web).
    static bool isRequested();

private:
    void timerCallback() override;

    static std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& path);
    static void logStats (const juce::var& stats);

    ParticleDelayAudioProcessor& proc;

    static constexpr int maxDots = ParticleSystem::maxParticles;
    std::array<ParticleSystem::ParticleSnapshot, maxDots> dots {};
    int lastCount = -1;

    juce::WebBrowserComponent browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebParticleView)
};

#endif
