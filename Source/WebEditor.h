#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <map>
#include <memory>
#include <vector>

#if JUCE_WEB_BROWSER

//==============================================================================
// The plugin editor as a web page (Assets/Web/ui), hosted in a WebView.
//
// Bridge, page -> native (WebBrowserComponent native functions, all async):
//   getState()                      -> { params, presets, compare }
//   beginGesture(id) / endGesture(id)
//   setValue(id, normalised)        inside a gesture (drags)
//   setValueOnce(id, normalised)    a complete gesture (clicks, keys)
//   setText(id, text)               parsed by the parameter itself
//   resetParam(id)                  back to its default
//   loadPreset(key) / stepPreset(delta) / savePreset(name) / resetAll()
//   compare(slot)
//   log(message)                    page errors, printed when PD_UI_LOG is set
//
// Native -> page (events):
//   "param"   { id, value, text }   whenever a parameter changes (host automation too)
//   "frame"   { p, n, level, wmin, wmax, bpm } at up to 60 Hz while anything moves;
//             p = base64 float32 quads { x, y, energy, elapsedMs } per particle.
//
// Display text and text parsing come from the parameters themselves, so the page
// never duplicates value formatting. Set PD_UI_DIR to serve the page from disk
// while editing it (reload the page with Cmd/Ctrl+R).
class WebEditor : public juce::AudioProcessorEditor,
                  private juce::Timer
{
public:
    explicit WebEditor (ParticleDelayAudioProcessor&);
    ~WebEditor() override;

    void resized() override;

    // False when this machine can't run the page: on Windows, when the WebView2
    // Runtime is missing. JUCE would then fall back to the legacy IE control,
    // which can't load the page, so the processor opens the native editor.
    static bool isAvailable();

    static constexpr int defaultWidth  = 960;
    static constexpr int defaultHeight = 640;

private:
    using Completion = juce::WebBrowserComponent::NativeFunctionCompletion;
    using Args = juce::Array<juce::var>;

    // Backend choice only; shared by makeOptions() and isAvailable().
    static juce::WebBrowserComponent::Options backendOptions();
    juce::WebBrowserComponent::Options makeOptions();
    static std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& path);

    void timerCallback() override;

    juce::RangedAudioParameter* findParam (const juce::var& id) const;
    juce::ParameterAttachment* findAttachment (const juce::var& id) const;
    juce::var paramAsVar (juce::RangedAudioParameter&) const;
    juce::var stateAsVar();
    juce::var presetsAsVar();

    void loadPreset (const juce::String& key);
    void stepPreset (int delta);
    bool savePreset (const juce::String& name);
    void switchCompareSlot (int slot);

    ParticleDelayAudioProcessor& proc;

    std::vector<std::unique_ptr<juce::ParameterAttachment>> attachments;
    std::map<juce::String, juce::ParameterAttachment*> attachmentById;
    std::map<juce::String, juce::RangedAudioParameter*> paramById;

    // Preset keys: "f:<index>" for factory, "u:<name>" for user presets.
    juce::String currentPresetKey;
    std::array<juce::ValueTree, 2> compareStates;
    int activeCompareSlot = 0;

    std::array<ParticleSystem::ParticleSnapshot, ParticleSystem::maxParticles> dots {};
    // Set once the page has called getState(): before that, window.__JUCE__ may not
    // exist yet and emitted events fail (and assert in Debug).
    bool pageReady = false;
    int lastCount = -1;
    float lastLevelDb = -100.0f;
    float lastWindowMin = -1.0f, lastWindowMax = -1.0f;

    // Declared last: its options capture 'this', and it must be destroyed first.
    juce::WebBrowserComponent browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebEditor)
};

#endif
