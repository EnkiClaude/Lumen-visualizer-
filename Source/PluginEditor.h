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

private:
    // The handle between the visuals and the sidebar: drag it to make the sidebar wider or
    // narrower; double-click it for the usual width.
    class SidebarDivider : public juce::Component
    {
    public:
        SidebarDivider();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

        std::function<void()> onDragStart, onReset;
        std::function<void (int)> onDrag;   // pixels moved since the drag started
    };

    void timerCallback() override;
    void togglePopOut();
    void chooseMediaFile();
    void chooseLayerBFile();
    static juce::File tourFile();
    void chooseClips();
    void chooseLogo();
    void chooseCymImage();

    juce::WebBrowserComponent::Options createWebOptions();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url) const;
    juce::var describeForPage() const;
    juce::var learnState() const;
    juce::var gamepadState (const juce::String& error = {}) const;
    juce::var macroState() const;
    juce::var shaderState() const;
    juce::var shaderLibrary() const;
    void chooseShaderFile (int slot);
    std::array<juce::String, Params::numShaderSlots> shaderLoadErrors;
    juce::String lastShaderStatus;
    juce::var statusState() const;

    LumenProcessor& processor;

    std::unique_ptr<VisualizerComponent> visualizer;
    SidebarDivider divider;
    int widthAtDragStart = 0;
    void setSidebarWidth (int width);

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
    juce::String lastStatus, logoError, cymImageError;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumenEditor)
};
