#include "WebEditor.h"

#if JUCE_WEB_BROWSER

#include "BinaryData.h"
#include "BenchHooks.h"
#include <cstdio>
#include <cstdlib>

static_assert (sizeof (ParticleSystem::ParticleSnapshot) == 4 * sizeof (float),
               "The page decodes particle snapshots as packed float32 quads");

namespace
{
    juce::String mimeTypeFor (const juce::String& fileName)
    {
        const auto ext = fileName.fromLastOccurrenceOf (".", false, false).toLowerCase();
        if (ext == "html")  return "text/html";
        if (ext == "css")   return "text/css";
        if (ext == "js")    return "text/javascript";
        if (ext == "svg")   return "image/svg+xml";
        if (ext == "json")  return "application/json";
        if (ext == "woff2") return "font/woff2";
        if (ext == "ttf")   return "font/ttf";
        if (ext == "png")   return "image/png";
        return "application/octet-stream";
    }

    juce::WebBrowserComponent::Resource makeResource (const void* data, size_t size, const juce::String& name)
    {
        const auto* bytes = static_cast<const std::byte*> (data);
        return { std::vector<std::byte> (bytes, bytes + size), mimeTypeFor (name) };
    }

    // "35", "35 %", "250ms", "6 s", "12k", "1.5 kHz" -> a plain parameter value,
    // using the parameter's current display text to tell which unit it shows.
    std::optional<float> parsePlainValue (const juce::String& input, const juce::String& currentText)
    {
        const auto text = input.trim().toLowerCase();
        const auto number = text.retainCharacters ("0123456789.-+");
        if (number.isEmpty() || ! number.containsAnyOf ("0123456789"))
            return std::nullopt;

        float value = number.getFloatValue();
        const auto shown = currentText.toLowerCase();

        if (shown.endsWith ("%"))
            return value / 100.0f;

        if (shown.endsWith ("hz"))
            return (text.contains ("k") ? value * 1000.0f : value);

        if (shown.endsWith ("ms") || shown.endsWith (" s"))
        {
            const bool seconds = text.endsWith ("s") && ! text.endsWith ("ms");
            return seconds ? value * 1000.0f : value;
        }

        return value;
    }
}

//==============================================================================
WebEditor::WebEditor (ParticleDelayAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), browser (makeOptions())
{
    for (auto* base : proc.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (param == nullptr)
            continue;

        const auto id = param->getParameterID();
        auto attachment = std::make_unique<juce::ParameterAttachment> (*param, [this, param] (float)
        {
            if (pageReady)
                browser.emitEventIfBrowserIsVisible ("param", paramAsVar (*param));
        });

        paramById[id] = param;
        attachmentById[id] = attachment.get();
        attachments.push_back (std::move (attachment));
    }

    compareStates[0] = proc.apvts.copyState();
    compareStates[1] = proc.apvts.copyState();

    addAndMakeVisible (browser);
    setSize (defaultWidth, defaultHeight);

    browser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (60);

    BenchHooks::apply (*this, proc);
}

WebEditor::~WebEditor()
{
    stopTimer();
}

void WebEditor::resized()
{
    browser.setBounds (getLocalBounds());
}

//==============================================================================
juce::WebBrowserComponent::Options WebEditor::backendOptions()
{
    return juce::WebBrowserComponent::Options{}
          #if JUCE_WINDOWS
           .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
           .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
               .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                                        .getChildFile ("ParticleDelayWebView")))
          #endif
           ;
}

bool WebEditor::isAvailable()
{
    // On Windows this tries to create a WebView2 environment, so it fails
    // exactly when the runtime is missing. Other platforms always pass.
    return juce::WebBrowserComponent::areOptionsSupported (backendOptions());
}

juce::WebBrowserComponent::Options WebEditor::makeOptions()
{
    auto options = backendOptions()
                       .withNativeIntegrationEnabled()
                       .withInitialisationData ("selftest", std::getenv ("PD_UI_SELFTEST") != nullptr)
                       .withResourceProvider ([] (const juce::String& path) { return getResource (path); });

    // PD_UI_LOG=1 prints every bridge call and page error to stderr (debugging).
    const bool log = std::getenv ("PD_UI_LOG") != nullptr;

    auto add = [&options, log] (const char* name, std::function<juce::var (const Args&)> body)
    {
        options = options.withNativeFunction (name, [body, log, name] (const Args& args, Completion complete)
        {
            if (log)
                std::fprintf (stderr, "[ui] %s %s\n", name,
                              juce::JSON::toString (juce::var (args), true).toRawUTF8());
            complete (body (args));
        });
    };

    add ("log", [log] (const Args& a)
    {
        if (log)
        {
            std::fprintf (stderr, "[page] %s\n", a[0].toString().toRawUTF8());
            std::fflush (stderr);
        }
        return juce::var();
    });

    add ("getState", [this] (const Args&) { pageReady = true; return stateAsVar(); });

    add ("beginGesture", [this] (const Args& a)
    {
        if (auto* att = findAttachment (a[0])) att->beginGesture();
        return juce::var();
    });

    add ("endGesture", [this] (const Args& a)
    {
        if (auto* att = findAttachment (a[0])) att->endGesture();
        return juce::var();
    });

    add ("setValue", [this] (const Args& a)
    {
        if (auto* param = findParam (a[0]))
            findAttachment (a[0])->setValueAsPartOfGesture (
                param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (float) (double) a[1])));
        return juce::var();
    });

    add ("setValueOnce", [this] (const Args& a)
    {
        if (auto* param = findParam (a[0]))
            findAttachment (a[0])->setValueAsCompleteGesture (
                param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, (float) (double) a[1])));
        return juce::var();
    });

    add ("setText", [this] (const Args& a)
    {
        auto* param = findParam (a[0]);
        if (param == nullptr)
            return juce::var (false);

        const auto text = a[1].toString();
        float normalised;

        // Discrete parameters and Decay (half-life text) parse their own text.
        if (param->isDiscrete() || param->getParameterID() == "DECAY")
        {
            normalised = param->getValueForText (text);
        }
        else
        {
            const auto plain = parsePlainValue (text, param->getCurrentValueAsText());
            if (! plain.has_value())
                return juce::var (false);
            normalised = param->convertTo0to1 (param->getNormalisableRange().snapToLegalValue (*plain));
        }

        findAttachment (a[0])->setValueAsCompleteGesture (param->convertFrom0to1 (normalised));
        return juce::var (true);
    });

    add ("resetParam", [this] (const Args& a)
    {
        if (auto* param = findParam (a[0]))
            findAttachment (a[0])->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
        return juce::var();
    });

    add ("loadPreset", [this] (const Args& a) { loadPreset (a[0].toString()); return presetsAsVar(); });
    add ("stepPreset", [this] (const Args& a) { stepPreset ((int) a[0]); return presetsAsVar(); });
    add ("savePreset", [this] (const Args& a)
    {
        const bool ok = savePreset (a[0].toString().trim());
        auto result = presetsAsVar();
        if (auto* obj = result.getDynamicObject()) obj->setProperty ("saved", ok);
        return result;
    });
    add ("resetAll", [this] (const Args&)
    {
        proc.resetToDefaults();
        currentPresetKey = {};
        return presetsAsVar();
    });
    add ("compare", [this] (const Args& a) { switchCompareSlot ((int) a[0]); return presetsAsVar(); });

    return options;
}

std::optional<juce::WebBrowserComponent::Resource> WebEditor::getResource (const juce::String& path)
{
    auto name = path.upToFirstOccurrenceOf ("?", false, false).trimCharactersAtStart ("/");
    if (name.isEmpty())
        name = "index.html";
    if (name.contains ("..") || name.containsChar ('\\'))
        return std::nullopt;

    // Development: serve straight from disk so the page can be edited live.
    if (const auto* devDir = std::getenv ("PD_UI_DIR"))
    {
        const auto file = juce::File (devDir).getChildFile (name);
        juce::MemoryBlock block;
        if (file.existsAsFile() && file.loadFileAsData (block))
            return makeResource (block.getData(), block.getSize(), name);
    }

    // Release: BinaryData, matched by original file name (UI file names are unique).
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const auto* resourceName = BinaryData::namedResourceList[i];
        if (name == BinaryData::getNamedResourceOriginalFilename (resourceName))
        {
            int size = 0;
            if (const auto* data = BinaryData::getNamedResource (resourceName, size))
                return makeResource (data, (size_t) size, name);
        }
    }

    return std::nullopt;
}

//==============================================================================
void WebEditor::timerCallback()
{
    if (! pageReady)
        return;

    const int count = proc.getParticleSnapshot (dots.data(), (int) dots.size());
    const float levelDb = juce::Decibels::gainToDecibels (proc.getInputLevel(), -100.0f);
    const float windowMin = proc.getEffectiveDelayMinMs();
    const float windowMax = proc.getEffectiveDelayMaxMs();

    const bool idle = count == 0 && lastCount == 0
                   && std::abs (levelDb - lastLevelDb) < 0.25f
                   && windowMin == lastWindowMin && windowMax == lastWindowMax;
    if (idle)
        return;

    lastCount = count;
    lastLevelDb = levelDb;
    lastWindowMin = windowMin;
    lastWindowMax = windowMax;

    auto* frame = new juce::DynamicObject();
    frame->setProperty ("p", juce::Base64::toBase64 (dots.data(),
                                                     (size_t) count * sizeof (ParticleSystem::ParticleSnapshot)));
    frame->setProperty ("n", count);
    frame->setProperty ("level", levelDb);
    frame->setProperty ("wmin", windowMin);
    frame->setProperty ("wmax", windowMax);
    frame->setProperty ("bpm", proc.getLastBpm());
    browser.emitEventIfBrowserIsVisible ("frame", juce::var (frame));
}

//==============================================================================
juce::RangedAudioParameter* WebEditor::findParam (const juce::var& id) const
{
    const auto it = paramById.find (id.toString());
    return it != paramById.end() ? it->second : nullptr;
}

juce::ParameterAttachment* WebEditor::findAttachment (const juce::var& id) const
{
    const auto it = attachmentById.find (id.toString());
    return it != attachmentById.end() ? it->second : nullptr;
}

juce::var WebEditor::paramAsVar (juce::RangedAudioParameter& param) const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("id", param.getParameterID());
    obj->setProperty ("name", param.getName (64));
    obj->setProperty ("value", param.getValue());
    obj->setProperty ("text", param.getCurrentValueAsText());
    obj->setProperty ("def", param.getDefaultValue());
    obj->setProperty ("steps", param.getNumSteps());

    // The range lets the page convert a plain value (e.g. ms under a dragged
    // handle) to normalised without a round trip; same maths as NormalisableRange.
    const auto& range = param.getNormalisableRange();
    obj->setProperty ("start", range.start);
    obj->setProperty ("end", range.end);
    obj->setProperty ("skew", range.skew);

    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&param))
    {
        obj->setProperty ("type", "choice");
        juce::Array<juce::var> choices;
        for (const auto& c : choice->choices)
            choices.add (c);
        obj->setProperty ("choices", choices);
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (&param) != nullptr)
        obj->setProperty ("type", "bool");
    else if (dynamic_cast<juce::AudioParameterInt*> (&param) != nullptr)
        obj->setProperty ("type", "int");
    else
        obj->setProperty ("type", "float");

    return juce::var (obj);
}

juce::var WebEditor::stateAsVar()
{
    juce::Array<juce::var> params;
    for (auto& [id, param] : paramById)
        params.add (paramAsVar (*param));

    auto* obj = new juce::DynamicObject();
    obj->setProperty ("params", params);
    obj->setProperty ("presets", presetsAsVar());
    return juce::var (obj);
}

juce::var WebEditor::presetsAsVar()
{
    auto& pm = proc.presetManager;
    juce::Array<juce::var> list;
    juce::String currentName;

    auto addEntry = [&] (const juce::String& key, const juce::String& name, bool user)
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("key", key);
        entry->setProperty ("name", name);
        entry->setProperty ("user", user);
        list.add (juce::var (entry));
        if (key == currentPresetKey)
            currentName = name;
    };

    for (int i = 0; i < pm.getNumFactoryPresets(); ++i)
        addEntry ("f:" + juce::String (i), pm.getFactoryPresetName (i), false);
    for (const auto& name : pm.getUserPresetNames())
        addEntry ("u:" + name, name, true);

    auto* obj = new juce::DynamicObject();
    obj->setProperty ("list", list);
    obj->setProperty ("current", currentPresetKey);
    obj->setProperty ("currentName", currentName);
    obj->setProperty ("compare", activeCompareSlot);
    return juce::var (obj);
}

void WebEditor::loadPreset (const juce::String& key)
{
    if (key.startsWith ("f:"))
    {
        const int index = key.substring (2).getIntValue();
        if (index < 0 || index >= proc.presetManager.getNumFactoryPresets())
            return;
        proc.setCurrentProgram (index);   // routes through the host program interface
    }
    else if (key.startsWith ("u:"))
    {
        if (! proc.presetManager.loadUserPreset (key.substring (2)))
            return;
    }
    else
    {
        return;
    }

    currentPresetKey = key;
}

void WebEditor::stepPreset (int delta)
{
    juce::StringArray keys;
    for (int i = 0; i < proc.presetManager.getNumFactoryPresets(); ++i)
        keys.add ("f:" + juce::String (i));
    for (const auto& name : proc.presetManager.getUserPresetNames())
        keys.add ("u:" + name);

    if (keys.isEmpty())
        return;

    int pos = keys.indexOf (currentPresetKey);
    if (pos < 0)
        pos = delta > 0 ? -1 : 0;

    loadPreset (keys[juce::jlimit (0, keys.size() - 1, pos + delta)]);
}

bool WebEditor::savePreset (const juce::String& name)
{
    if (name.isEmpty() || ! proc.presetManager.saveUserPreset (name))
        return false;

    currentPresetKey = "u:" + name;
    return true;
}

void WebEditor::switchCompareSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeCompareSlot)
        return;

    compareStates[(size_t) activeCompareSlot] = proc.apvts.copyState();
    activeCompareSlot = slot;

    if (compareStates[(size_t) slot].isValid())
        proc.apvts.replaceState (compareStates[(size_t) slot].createCopy());
}

#endif
