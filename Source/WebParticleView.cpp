#include "WebParticleView.h"

#if JUCE_WEB_BROWSER

#include "BinaryData.h"
#include <cstdio>
#include <cstdlib>

static_assert (sizeof (ParticleSystem::ParticleSnapshot) == 3 * sizeof (float),
               "The page decodes snapshots as packed float32 triples");

WebParticleView::WebParticleView (ParticleDelayAudioProcessor& p)
    : proc (p),
      browser (juce::WebBrowserComponent::Options{}
                   .withNativeIntegrationEnabled()
                   .withResourceProvider ([] (const juce::String& path) { return getResource (path); })
                   .withEventListener ("stats", [] (const juce::var& stats) { logStats (stats); }))
{
    addAndMakeVisible (browser);
    browser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (60);
}

WebParticleView::~WebParticleView() { stopTimer(); }

bool WebParticleView::isRequested()
{
    const auto* mode = std::getenv ("PD_PARTICLE_VIEW");
    return mode != nullptr && juce::String (mode).equalsIgnoreCase ("web");
}

void WebParticleView::resized()
{
    browser.setBounds (getLocalBounds());
}

void WebParticleView::timerCallback()
{
    const int count = proc.getParticleSnapshot (dots.data(), maxDots);

    // One empty frame tells the page the field cleared; after that, stay quiet.
    if (count == 0 && lastCount == 0)
        return;

    lastCount = count;
    const auto payload = juce::Base64::toBase64 (dots.data(),
                                                 (size_t) count * sizeof (ParticleSystem::ParticleSnapshot));
    browser.emitEventIfBrowserIsVisible ("particles", payload);
}

std::optional<juce::WebBrowserComponent::Resource> WebParticleView::getResource (const juce::String& path)
{
    if (path != "/" && path != "/index.html")
        return std::nullopt;

    const auto* bytes = reinterpret_cast<const std::byte*> (BinaryData::particle_view_html);
    return juce::WebBrowserComponent::Resource {
        std::vector<std::byte> (bytes, bytes + BinaryData::particle_view_htmlSize),
        "text/html"
    };
}

void WebParticleView::logStats (const juce::var& stats)
{
    if (std::getenv ("PD_BENCH") == nullptr)
        return;

    std::fprintf (stderr, "[web] fps=%.1f msgs/s=%.1f particles=%d\n",
                  (double) stats.getProperty ("fps", 0.0),
                  (double) stats.getProperty ("msgs", 0.0),
                  (int) stats.getProperty ("particles", 0));
    std::fflush (stderr);
}

#endif
