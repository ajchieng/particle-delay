#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <map>
#include <vector>

//==============================================================================
// Factory presets (also surfaced through the host program interface) plus
// user-preset save/load to disk. Decoupled from the concrete processor: it only
// needs the AudioProcessor (for parameter enumeration) and its APVTS.
//
// Applying a factory preset first resets every parameter to its default, then
// applies the preset's overrides, so parameters a preset doesn't mention (e.g.
// the SPACE panel) return to neutral rather than keeping stale values.
//
// It also owns the session's preset selection: which preset is current, whether
// the controls still match it, and the two A/B compare slots. That lives here,
// not in an editor, so it survives closing the plugin window and is saved with
// the host session (see writeSessionState / restoreSessionState).
//
// Preset keys: "f:<index>" for a factory preset, "u:<file name>" for a user
// preset, empty for none ("Custom").
class PresetManager
{
public:
    PresetManager (juce::AudioProcessor& processor,
                   juce::AudioProcessorValueTreeState& state);

    // ---- Factory presets ----------------------------------------------------
    int getNumFactoryPresets() const;
    juce::String getFactoryPresetName (int index) const;
    void applyFactoryPreset (int index);   // and makes it the current preset

    // ---- User presets (XML files on disk) -----------------------------------
    juce::StringArray getUserPresetNames() const;

    enum class SaveResult { saved, exists, failed };

    // Saves the current state and makes it the current preset. With overwrite
    // false, an existing preset of that name is left alone and 'exists' returned.
    SaveResult saveUserPreset (const juce::String& name, bool overwrite = true);
    bool loadUserPreset (const juce::String& name);   // and makes it current
    bool deleteUserPreset (const juce::String& name); // moves the file to the trash

    // The file name (and so the "u:" key) a user preset of this name is stored as.
    static juce::String userPresetFileName (const juce::String& name);

    static juce::File presetDirectory();

    // ---- The current preset -------------------------------------------------
    bool loadPreset (const juce::String& key);
    bool stepPreset (int delta);              // previous / next in factory-then-user order
    void clearCurrentPreset();                // e.g. after Init: back to "Custom"

    juce::String getCurrentPresetKey() const;
    juce::String getCurrentPresetName() const;
    int getCurrentFactoryIndex() const;       // -1 unless a factory preset is current

    // True once any control (Bypass aside) differs from the current preset.
    bool isCurrentPresetModified() const;

    // Bumped whenever the current preset or compare slot changes, so an editor
    // can redraw for changes it didn't make (host program change, A/B, restore).
    uint32_t getSelectionVersion() const noexcept { return selectionVersion.load(); }

    // ---- A/B compare -------------------------------------------------------
    // Each slot keeps its own state and preset. A slot that was never used
    // starts as a copy of the other, so the first switch changes nothing.
    int getCompareSlot() const;
    void switchCompareSlot (int slot);

    // ---- Session state ------------------------------------------------------
    // Adds the preset selection and the inactive compare slot to a copy of the
    // APVTS state being saved for the host.
    void writeSessionState (juce::ValueTree& root) const;

    // Removes that data from a state about to be restored and returns it, so the
    // APVTS only ever sees its own parameters. Pass it to restoreSessionState
    // after the parameters themselves are restored.
    static juce::ValueTree extractSessionState (juce::ValueTree& root);
    void restoreSessionState (const juce::ValueTree& session);

    // Fill any parameters a loaded state/preset is missing with their defaults,
    // so older sessions and presets stay forward-compatible. Shared with the
    // processor's setStateInformation.
    static void migrateState (juce::ValueTree& state);

    // Call after apvts.replaceState(). APVTS skips a parameter whose snapped
    // value already matches the restored one, but a bool parameter can still
    // hold a raw in-between value a host pushed (e.g. 0.14, which reads as off).
    // This sets every parameter that differs from the restored state.
    static void syncParametersToState (juce::AudioProcessor& processor,
                                       juce::AudioProcessorValueTreeState& state);

    // Stored on the state root so future releases can migrate old sessions.
    // Version 2 = 1.0 parameter set (Threshold in dB, no legacy Sync).
    static constexpr const char* stateVersionProperty = "pdStateVersion";
    static constexpr int currentStateVersion = 2;

private:
    struct FactoryPreset
    {
        juce::String name;
        std::map<juce::String, float> values;   // parameter ID -> plain value
    };

    struct CompareSlot
    {
        juce::ValueTree state;     // invalid until the slot is first left
        juce::String presetKey;
    };

    static const std::vector<FactoryPreset>& factoryPresets();

    void resetAllToDefaults();
    juce::StringArray allPresetKeys() const;

    // Normalised value of every parameter (in getParameters() order) that the
    // preset 'key' sets; empty when the key names nothing that exists.
    std::vector<float> referenceValuesFor (const juce::String& key) const;
    std::vector<float> referenceValuesFor (const juce::ValueTree& state) const;
    void setCurrentPreset (const juce::String& key, std::vector<float> reference);
    void setCurrentPreset (const juce::String& key);
    void restoreState (juce::ValueTree state);

    juce::AudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;

    // Guards everything below. Hosts may call program changes and state
    // save/restore off the message thread. Never held while parameters change.
    juce::CriticalSection selectionLock;
    juce::String currentKey;
    std::vector<float> currentReference;
    std::array<CompareSlot, 2> compareSlots;
    int activeCompareSlot = 0;
    std::atomic<uint32_t> selectionVersion { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};
