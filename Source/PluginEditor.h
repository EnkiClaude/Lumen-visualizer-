#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "VisualizerComponent.h"

// The editor: native OpenGL visuals on the left, and a web-page sidebar (HTML/CSS/JS in
// Source/WebUI, served from memory) for all the controls on the right.
//
// Parameters are bridged with JUCE 8's web relays, so the page's sliders and menus stay
// in sync with host automation, MIDI and OSC. Everything else goes through a few native
// functions (page -> C++) and events (C++ -> page).
class LumenEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit LumenEditor (LumenProcessor&);
    ~LumenEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int sidebarWidth = 420;

private:
    void timerCallback() override;
    void togglePopOut();
    void chooseMediaFile();
    void chooseClips();
    void chooseLogo();

    juce::WebBrowserComponent::Options createWebOptions();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url) const;
    juce::var describeForPage() const;
    juce::var learnState() const;
    juce::var gamepadState (const juce::String& error = {}) const;
    juce::var statusState() const;

    LumenProcessor& processor;

    std::unique_ptr<VisualizerComponent> visualizer;

    // Order matters: relays must outlive the browser, and attachments are created last.
    std::vector<std::unique_ptr<juce::WebSliderRelay>> sliderRelays;
    std::vector<std::unique_ptr<juce::WebComboBoxRelay>> comboRelays;
    std::unique_ptr<juce::WebBrowserComponent> browser;
    std::vector<std::unique_ptr<juce::WebSliderParameterAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::WebComboBoxParameterAttachment>> comboAttachments;

    std::unique_ptr<juce::DocumentWindow> popOutWindow;
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool pageReady = false;
    int lastLearnChange = -1, statusTicks = 0, lastGamepadChange = -1;
    bool lastGamepadConnected = false;
    juce::String lastStatus, logoError;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumenEditor)
};
