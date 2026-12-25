#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <cstdlib>

//==============================================================================
// Opt-in benchmark/comparison hooks shared by both editors. Nothing happens
// unless PD_BENCH is set in the environment:
//   PD_BENCH_PARTICLES=n  sets Particles (applied after the host restores state)
//   PD_WINDOW_POS=x,y     places the window
//   PD_BENCH              keeps the window on top, so views are measured visible
namespace BenchHooks
{
    inline void apply (juce::Component& editor, ParticleDelayAudioProcessor& proc)
    {
        if (std::getenv ("PD_BENCH") == nullptr)
            return;

        if (const auto* n = std::getenv ("PD_BENCH_PARTICLES"))
            if (auto* param = proc.apvts.getParameter ("PARTICLES"))
                param->setValueNotifyingHost (param->convertTo0to1 ((float) juce::String (n).getIntValue()));

        juce::Component::SafePointer<juce::Component> safe (&editor);
        juce::Timer::callAfterDelay (300, [safe]
        {
            if (safe == nullptr)
                return;
            if (auto* top = safe->getTopLevelComponent())
            {
                if (const auto* pos = std::getenv ("PD_WINDOW_POS"))
                {
                    const auto xy = juce::StringArray::fromTokens (pos, ",", "");
                    if (xy.size() == 2)
                        top->setTopLeftPosition (xy[0].getIntValue(), xy[1].getIntValue());
                }
                top->setAlwaysOnTop (true);
                top->toFront (false);
            }
        });
    }
}
