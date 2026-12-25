#include "PresetManager.h"
#include <array>
#include <cmath>
#include <utility>

PresetManager::PresetManager (juce::AudioProcessor& processor,
                              juce::AudioProcessorValueTreeState& state)
    : proc (processor), apvts (state)
{
}

//==============================================================================
const std::vector<PresetManager::FactoryPreset>& PresetManager::factoryPresets()
{
    // Values are plain parameter values; applyFactoryPreset converts to 0..1.
    static const std::vector<FactoryPreset> presets {
        { "Default", {} },
        { "Subtle Scatter", {
            { "MIX", 0.25f }, { "PARTICLES", 5.0f }, { "GRAVITY", 0.75f },
            { "BOUNCE", 0.65f }, { "SCATTER", 0.30f }, { "DECAY", 0.990f },
            { "DELAY_MIN_MS", 60.0f }, { "DELAY_MAX_MS", 700.0f } } },
        { "Bouncing Ball", {
            { "MIX", 0.40f }, { "PARTICLES", 8.0f }, { "GRAVITY", 1.0f },
            { "BOUNCE", 0.82f }, { "SCATTER", 0.45f }, { "DECAY", 0.995f },
            { "DELAY_MIN_MS", 40.0f }, { "DELAY_MAX_MS", 1200.0f } } },
        { "Chaos Cloud", {
            { "MIX", 0.65f }, { "PARTICLES", 20.0f }, { "GRAVITY", 3.0f },
            { "BOUNCE", 0.92f }, { "SCATTER", 0.90f }, { "DECAY", 0.998f },
            { "DELAY_MIN_MS", 20.0f }, { "DELAY_MAX_MS", 1800.0f } } },
        { "Lush", {
            { "MIX", 0.45f }, { "PARTICLES", 10.0f }, { "GRAVITY", 0.90f },
            { "BOUNCE", 0.80f }, { "SCATTER", 0.60f }, { "DECAY", 0.996f },
            { "SMOOTHNESS", 0.60f }, { "DELAY_MIN_MS", 80.0f }, { "DELAY_MAX_MS", 1500.0f },
            { "FEEDBACK", 0.50f }, { "WET_LP", 9000.0f }, { "DIFFUSE", 0.55f },
            { "DIFFUSE_SIZE", 0.60f }, { "WET_WIDTH", 1.40f } } },
        { "Drum Tight Slap", {
            { "MIX", 0.22f }, { "PARTICLES", 4.0f }, { "GRAVITY", 2.50f },
            { "BOUNCE", 0.55f }, { "SCATTER", 0.20f }, { "DECAY", 0.985f },
            { "CAPTURE_MAX_MS", 120.0f }, { "SMOOTHNESS", 0.25f },
            { "DELAY_MIN_MS", 35.0f }, { "DELAY_MAX_MS", 260.0f },
            { "THRESHOLD", -14.9f }, { "WET_HP", 80.0f }, { "WET_LP", 12000.0f },
            { "WET_WIDTH", 1.10f } } },
        { "Drum Room Scatter", {
            { "MIX", 0.32f }, { "PARTICLES", 9.0f }, { "GRAVITY", 1.40f },
            { "BOUNCE", 0.68f }, { "SCATTER", 0.55f }, { "DECAY", 0.992f },
            { "CAPTURE_MAX_MS", 160.0f }, { "SMOOTHNESS", 0.45f },
            { "DELAY_MIN_MS", 45.0f }, { "DELAY_MAX_MS", 700.0f },
            { "THRESHOLD", -15.9f }, { "WET_HP", 90.0f }, { "WET_LP", 10000.0f },
            { "DIFFUSE", 0.20f }, { "DIFFUSE_SIZE", 0.35f }, { "WET_WIDTH", 1.25f } } },
        { "Snare Ghosts", {
            { "MIX", 0.38f }, { "PARTICLES", 6.0f }, { "GRAVITY", 0.80f },
            { "BOUNCE", 0.75f }, { "SCATTER", 0.35f }, { "DECAY", 0.994f },
            { "CAPTURE_MAX_MS", 180.0f }, { "SMOOTHNESS", 0.35f },
            { "DELAY_MIN_MS", 90.0f }, { "DELAY_MAX_MS", 950.0f },
            { "THRESHOLD", -16.5f }, { "WET_HP", 110.0f }, { "WET_LP", 8500.0f },
            { "WET_WIDTH", 1.15f } } },
        { "Vocal Doubler Cloud", {
            { "MIX", 0.18f }, { "PARTICLES", 4.0f }, { "GRAVITY", 0.65f },
            { "BOUNCE", 0.60f }, { "SCATTER", 0.30f }, { "DECAY", 0.990f },
            { "CAPTURE_MAX_MS", 220.0f }, { "SMOOTHNESS", 0.75f },
            { "DELAY_MIN_MS", 70.0f }, { "DELAY_MAX_MS", 450.0f },
            { "THRESHOLD", -21.9f }, { "WET_HP", 160.0f }, { "WET_LP", 12000.0f },
            { "DIFFUSE", 0.25f }, { "DIFFUSE_SIZE", 0.45f }, { "WET_WIDTH", 1.35f } } },
        { "Vocal Throw", {
            { "MIX", 0.42f }, { "PARTICLES", 7.0f }, { "GRAVITY", 0.45f },
            { "BOUNCE", 0.78f }, { "SCATTER", 0.45f }, { "DECAY", 0.996f },
            { "CAPTURE_MAX_MS", 300.0f }, { "SMOOTHNESS", 0.65f },
            { "DELAY_MIN_MS", 180.0f }, { "DELAY_MAX_MS", 1600.0f },
            { "THRESHOLD", -20.0f }, { "FEEDBACK", 0.35f }, { "WET_HP", 140.0f },
            { "WET_LP", 7500.0f }, { "DIFFUSE", 0.20f }, { "WET_WIDTH", 1.20f } } },
        { "Piano Sparkle", {
            { "MIX", 0.28f }, { "PARTICLES", 8.0f }, { "GRAVITY", 1.15f },
            { "BOUNCE", 0.70f }, { "SCATTER", 0.50f }, { "DECAY", 0.993f },
            { "CAPTURE_MAX_MS", 250.0f }, { "SMOOTHNESS", 0.40f },
            { "DELAY_MIN_MS", 80.0f }, { "DELAY_MAX_MS", 1000.0f },
            { "THRESHOLD", -20.0f }, { "WET_HP", 120.0f }, { "WET_LP", 14000.0f },
            { "DIFFUSE", 0.15f }, { "WET_WIDTH", 1.30f } } },
        { "Guitar Halo", {
            { "MIX", 0.25f }, { "PARTICLES", 7.0f }, { "GRAVITY", 0.70f },
            { "BOUNCE", 0.73f }, { "SCATTER", 0.45f }, { "DECAY", 0.995f },
            { "CAPTURE_MAX_MS", 220.0f }, { "SMOOTHNESS", 0.55f },
            { "DELAY_MIN_MS", 110.0f }, { "DELAY_MAX_MS", 1300.0f },
            { "THRESHOLD", -20.9f }, { "WET_HP", 120.0f }, { "WET_LP", 9000.0f },
            { "DIFFUSE", 0.35f }, { "DIFFUSE_SIZE", 0.55f }, { "WET_WIDTH", 1.25f } } },
        { "Dub Send", {
            { "MIX", 1.0f }, { "PARTICLES", 5.0f }, { "GRAVITY", 0.55f },
            { "BOUNCE", 0.85f }, { "SCATTER", 0.40f }, { "DECAY", 0.997f },
            { "CAPTURE_MAX_MS", 260.0f }, { "SMOOTHNESS", 0.55f },
            { "DELAY_MIN_MS", 220.0f }, { "DELAY_MAX_MS", 2400.0f },
            { "THRESHOLD", -18.4f }, { "FEEDBACK", 0.65f }, { "WET_HP", 150.0f },
            { "WET_LP", 5500.0f }, { "DIFFUSE", 0.25f }, { "WET_WIDTH", 1.15f } } },
        { "Ambient Wash", {
            { "MIX", 0.55f }, { "PARTICLES", 14.0f }, { "GRAVITY", 0.25f },
            { "BOUNCE", 0.88f }, { "SCATTER", 0.75f }, { "DECAY", 0.998f },
            { "CAPTURE_MAX_MS", 420.0f }, { "SMOOTHNESS", 0.85f },
            { "DELAY_MIN_MS", 250.0f }, { "DELAY_MAX_MS", 6000.0f },
            { "THRESHOLD", -23.1f }, { "FEEDBACK", 0.60f }, { "WET_HP", 180.0f },
            { "WET_LP", 7000.0f }, { "DIFFUSE", 0.75f }, { "DIFFUSE_SIZE", 0.85f },
            { "WET_WIDTH", 1.50f } } },
        { "Bass Safe Space", {
            { "MIX", 0.20f }, { "PARTICLES", 5.0f }, { "GRAVITY", 0.90f },
            { "BOUNCE", 0.64f }, { "SCATTER", 0.25f }, { "DECAY", 0.990f },
            { "CAPTURE_MAX_MS", 160.0f }, { "SMOOTHNESS", 0.50f },
            { "DELAY_MIN_MS", 70.0f }, { "DELAY_MAX_MS", 650.0f },
            { "THRESHOLD", -15.9f }, { "FEEDBACK", 0.15f }, { "WET_HP", 220.0f },
            { "WET_LP", 8000.0f }, { "DIFFUSE", 0.20f }, { "WET_WIDTH", 1.0f } } },
        { "Wide Micro Scatter", {
            { "MIX", 0.12f }, { "PARTICLES", 6.0f }, { "GRAVITY", 1.80f },
            { "BOUNCE", 0.45f }, { "SCATTER", 0.75f }, { "DECAY", 0.985f },
            { "CAPTURE_MAX_MS", 100.0f }, { "SMOOTHNESS", 0.30f },
            { "DELAY_MIN_MS", 20.0f }, { "DELAY_MAX_MS", 220.0f },
            { "THRESHOLD", -18.4f }, { "WET_HP", 120.0f }, { "WET_LP", 16000.0f },
            { "DIFFUSE", 0.10f }, { "WET_WIDTH", 1.70f } } },
    };
    return presets;
}

int PresetManager::getNumFactoryPresets() const
{
    return (int) factoryPresets().size();
}

juce::String PresetManager::getFactoryPresetName (int index) const
{
    const auto& presets = factoryPresets();
    if (index >= 0 && index < (int) presets.size())
        return presets[(size_t) index].name;
    return {};
}

void PresetManager::resetAllToDefaults()
{
    for (auto* param : proc.getParameters())
        param->setValueNotifyingHost (param->getDefaultValue());
}

void PresetManager::applyFactoryPreset (int index)
{
    const auto& presets = factoryPresets();
    if (index < 0 || index >= (int) presets.size())
        return;

    resetAllToDefaults();
    for (const auto& [id, value] : presets[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));

    setCurrentPreset ("f:" + juce::String (index));
}

//==============================================================================
juce::File PresetManager::presetDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Chieng")
        .getChildFile ("Particle Delay")
        .getChildFile ("Presets");
}

juce::String PresetManager::userPresetFileName (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim()).trim();
}

juce::StringArray PresetManager::getUserPresetNames() const
{
    juce::StringArray names;
    const auto dir = presetDirectory();
    if (dir.isDirectory())
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.xml"))
            names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

PresetManager::SaveResult PresetManager::saveUserPreset (const juce::String& name, bool overwrite)
{
    const auto fileName = userPresetFileName (name);
    if (fileName.isEmpty())
        return SaveResult::failed;

    auto dir = presetDirectory();
    dir.createDirectory();
    auto file = dir.getChildFile (fileName + ".xml");
    if (! overwrite && file.existsAsFile())
        return SaveResult::exists;

    const auto state = apvts.copyState();
    const auto xml = state.createXml();
    if (xml == nullptr || ! file.replaceWithText (xml->toString()))
        return SaveResult::failed;

    setCurrentPreset ("u:" + fileName, referenceValuesFor (state));
    return SaveResult::saved;
}

bool PresetManager::loadUserPreset (const juce::String& name)
{
    const auto fileName = userPresetFileName (name);
    auto file = presetDirectory().getChildFile (fileName + ".xml");
    if (fileName.isEmpty() || ! file.existsAsFile())
        return false;

    if (auto xml = juce::XmlDocument::parse (file))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            migrateState (tree);
            // Before restoring: the APVTS adopts 'tree' and later edits change it.
            auto reference = referenceValuesFor (tree);
            restoreState (tree);
            setCurrentPreset ("u:" + fileName, std::move (reference));
            return true;
        }
    return false;
}

bool PresetManager::deleteUserPreset (const juce::String& name)
{
    const auto fileName = userPresetFileName (name);
    auto file = presetDirectory().getChildFile (fileName + ".xml");
    if (fileName.isEmpty() || ! file.existsAsFile())
        return false;

    // The trash keeps it recoverable; some sandboxed hosts refuse that.
    if (! file.moveToTrash() && ! file.deleteFile())
        return false;

    if (getCurrentPresetKey() == "u:" + fileName)
        clearCurrentPreset();
    return true;
}

//==============================================================================
juce::StringArray PresetManager::allPresetKeys() const
{
    juce::StringArray keys;
    for (int i = 0; i < getNumFactoryPresets(); ++i)
        keys.add ("f:" + juce::String (i));
    for (const auto& name : getUserPresetNames())
        keys.add ("u:" + name);
    return keys;
}

bool PresetManager::loadPreset (const juce::String& key)
{
    if (key.startsWith ("f:"))
    {
        const int index = key.substring (2).getIntValue();
        if (index < 0 || index >= getNumFactoryPresets())
            return false;
        applyFactoryPreset (index);
        return true;
    }

    if (key.startsWith ("u:"))
        return loadUserPreset (key.substring (2));

    return false;
}

bool PresetManager::stepPreset (int delta)
{
    const auto keys = allPresetKeys();
    if (keys.isEmpty())
        return false;

    int pos = keys.indexOf (getCurrentPresetKey());
    if (pos < 0)
        pos = delta > 0 ? -1 : 0;   // step into the list from "Custom"

    return loadPreset (keys[juce::jlimit (0, keys.size() - 1, pos + delta)]);
}

void PresetManager::clearCurrentPreset()
{
    setCurrentPreset ({}, {});
}

juce::String PresetManager::getCurrentPresetKey() const
{
    const juce::ScopedLock sl (selectionLock);
    return currentKey;
}

juce::String PresetManager::getCurrentPresetName() const
{
    const auto key = getCurrentPresetKey();
    if (key.startsWith ("f:"))
        return getFactoryPresetName (key.substring (2).getIntValue());
    if (key.startsWith ("u:"))
        return key.substring (2);
    return {};
}

int PresetManager::getCurrentFactoryIndex() const
{
    const auto key = getCurrentPresetKey();
    return key.startsWith ("f:") ? key.substring (2).getIntValue() : -1;
}

bool PresetManager::isCurrentPresetModified() const
{
    const juce::ScopedLock sl (selectionLock);
    if (currentKey.isEmpty())
        return false;

    const auto& params = proc.getParameters();
    if (currentReference.size() != (size_t) params.size())
        return false;

    const auto* bypass = proc.getBypassParameter();
    for (int i = 0; i < params.size(); ++i)
        if (params[i] != bypass
            && std::abs (params[i]->getValue() - currentReference[(size_t) i]) > 1.0e-4f)
            return true;

    return false;
}

std::vector<float> PresetManager::referenceValuesFor (const juce::String& key) const
{
    if (key.startsWith ("f:"))
    {
        const int index = key.substring (2).getIntValue();
        const auto& presets = factoryPresets();
        if (index < 0 || index >= (int) presets.size())
            return {};

        std::vector<float> values;
        for (auto* param : proc.getParameters())
        {
            float value = param->getDefaultValue();
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            {
                const auto& overrides = presets[(size_t) index].values;
                const auto it = overrides.find (ranged->getParameterID());
                if (it != overrides.end())
                    value = ranged->convertTo0to1 (ranged->getNormalisableRange().snapToLegalValue (it->second));
            }
            values.push_back (value);
        }
        return values;
    }

    if (key.startsWith ("u:"))
    {
        const auto file = presetDirectory().getChildFile (userPresetFileName (key.substring (2)) + ".xml");
        if (auto xml = juce::XmlDocument::parse (file))
            if (xml->hasTagName (apvts.state.getType()))
            {
                auto tree = juce::ValueTree::fromXml (*xml);
                migrateState (tree);
                return referenceValuesFor (tree);
            }
    }

    return {};
}

std::vector<float> PresetManager::referenceValuesFor (const juce::ValueTree& state) const
{
    std::vector<float> values;
    for (auto* param : proc.getParameters())
    {
        float value = param->getDefaultValue();
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const auto child = state.getChildWithProperty ("id", ranged->getParameterID());
            if (child.hasProperty ("value"))
                value = ranged->convertTo0to1 (ranged->getNormalisableRange()
                                                   .snapToLegalValue ((float) child.getProperty ("value")));
        }
        values.push_back (value);
    }
    return values;
}

void PresetManager::setCurrentPreset (const juce::String& key, std::vector<float> reference)
{
    {
        const juce::ScopedLock sl (selectionLock);
        currentKey = reference.empty() ? juce::String() : key;
        currentReference = std::move (reference);
    }
    ++selectionVersion;
}

void PresetManager::setCurrentPreset (const juce::String& key)
{
    setCurrentPreset (key, key.isEmpty() ? std::vector<float>() : referenceValuesFor (key));
}

void PresetManager::restoreState (juce::ValueTree state)
{
    apvts.replaceState (state);
    syncParametersToState (proc, apvts);
}

//==============================================================================
int PresetManager::getCompareSlot() const
{
    const juce::ScopedLock sl (selectionLock);
    return activeCompareSlot;
}

void PresetManager::switchCompareSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    const auto current = apvts.copyState();

    juce::ValueTree target;
    juce::String targetKey;
    {
        const juce::ScopedLock sl (selectionLock);
        if (slot == activeCompareSlot)
            return;

        compareSlots[(size_t) activeCompareSlot] = { current, currentKey };
        activeCompareSlot = slot;
        target = compareSlots[(size_t) slot].state;
        targetKey = compareSlots[(size_t) slot].presetKey;
    }

    // A slot's first use starts it as a copy of the other: nothing to restore.
    if (target.isValid())
    {
        restoreState (target.createCopy());
        setCurrentPreset (targetKey);
    }
    else
    {
        ++selectionVersion;
    }
}

//==============================================================================
namespace
{
    const juce::Identifier sessionType { "PRESET_SESSION" };
    const juce::Identifier compareSlotType { "COMPARE_SLOT" };
}

void PresetManager::writeSessionState (juce::ValueTree& root) const
{
    juce::ValueTree session (sessionType);

    const juce::ScopedLock sl (selectionLock);
    session.setProperty ("key", currentKey, nullptr);
    session.setProperty ("slot", activeCompareSlot, nullptr);

    for (int i = 0; i < (int) compareSlots.size(); ++i)
    {
        const auto& stored = compareSlots[(size_t) i];
        if (i == activeCompareSlot || ! stored.state.isValid())
            continue;   // the active slot is the live state itself

        juce::ValueTree slotTree (compareSlotType);
        slotTree.setProperty ("index", i, nullptr);
        slotTree.setProperty ("key", stored.presetKey, nullptr);
        slotTree.appendChild (stored.state.createCopy(), nullptr);
        session.appendChild (slotTree, nullptr);
    }

    root.appendChild (session, nullptr);
}

juce::ValueTree PresetManager::extractSessionState (juce::ValueTree& root)
{
    auto session = root.getChildWithName (sessionType);
    if (session.isValid())
        root.removeChild (session, nullptr);
    return session;
}

void PresetManager::restoreSessionState (const juce::ValueTree& session)
{
    std::array<CompareSlot, 2> slots;
    int slot = 0;
    juce::String key;

    if (session.isValid())
    {
        key  = session.getProperty ("key").toString();
        slot = juce::jlimit (0, 1, (int) session.getProperty ("slot", 0));

        for (const auto& child : session)
        {
            const int index = (int) child.getProperty ("index", -1);
            auto state = child.getChild (0).createCopy();
            if (! child.hasType (compareSlotType) || index < 0 || index > 1 || index == slot
                || ! state.hasType (apvts.state.getType()))
                continue;

            migrateState (state);
            slots[(size_t) index] = { state, child.getProperty ("key").toString() };
        }
    }

    {
        const juce::ScopedLock sl (selectionLock);
        compareSlots = slots;
        activeCompareSlot = slot;
    }
    setCurrentPreset (key);
}

//==============================================================================
void PresetManager::syncParametersToState (juce::AudioProcessor& processor,
                                           juce::AudioProcessorValueTreeState& state)
{
    for (auto* param : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (auto* stored = state.getRawParameterValue (ranged->getParameterID()))
            {
                const float target = ranged->convertTo0to1 (stored->load());
                if (! juce::approximatelyEqual (ranged->getValue(), target))
                    ranged->setValueNotifyingHost (target);
            }
}

void PresetManager::migrateState (juce::ValueTree& state)
{
    // APVTS stores each parameter as a <PARAM id="..." value="..."/> child.
    const auto findParam = [&state] (const char* id)
    {
        return state.getChildWithProperty ("id", juce::String (id));
    };

    const auto addIfMissing = [&] (const char* id, float value)
    {
        if (! findParam (id).isValid())
        {
            juce::ValueTree param ("PARAM");
            param.setProperty ("id", juce::String (id), nullptr);
            param.setProperty ("value", value, nullptr);
            state.appendChild (param, nullptr);
        }
    };

    const int version = (int) state.getProperty (stateVersionProperty, 1);

    if (version < 2)
    {
        // Pre-1.0 Threshold was a linear gain (0.001..1); it is now dBFS.
        auto threshold = findParam ("THRESHOLD");
        if (threshold.isValid())
        {
            const float linear = (float) threshold.getProperty ("value", 0.15f);
            if (linear > 0.0f)
                threshold.setProperty ("value",
                                       juce::jlimit (-60.0f, 0.0f, juce::Decibels::gainToDecibels (linear, -60.0f)),
                                       nullptr);
        }

        // The legacy Sync choice was never read and has been removed.
        auto sync = findParam ("SYNC");
        if (sync.isValid())
            state.removeChild (sync, nullptr);
    }

    // Parameters added during development: default any a state is missing so
    // the processor does not keep a stale value from the previous session.
    const std::array<std::pair<const char*, float>, 10> addedDefaults {{
        { "GRAVITY",      1.0f     },
        { "TIMING_MODE",  0.0f     },
        { "TIMING_DIV",   9.0f     },
        { "FEEDBACK",     0.0f     },
        { "WET_HP",       20.0f    },
        { "WET_LP",       20000.0f },
        { "DIFFUSE",      0.0f     },
        { "DIFFUSE_SIZE", 0.5f     },
        { "WET_WIDTH",    1.0f     },
        { "BYPASS",       0.0f     },
    }};
    for (const auto& [id, value] : addedDefaults)
        addIfMissing (id, value);

    state.setProperty (stateVersionProperty, currentStateVersion, nullptr);
}
