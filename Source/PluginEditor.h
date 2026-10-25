#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "VisualizerComponent.h"

class VisualsPanel;
class ModMatrixPanel;
class AnalysisPanel;
class ControlPanel;
class MeterStrip;

class LumenEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit LumenEditor (LumenProcessor&);
    ~LumenEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isLearnModeActive() const { return learnButton.getToggleState(); }

private:
    void timerCallback() override;
    void togglePopOut();

    LumenProcessor& processor;
    juce::TooltipWindow tooltips { this, 400 };

    juce::Label title;
    juce::TextButton learnButton { "MIDI Learn" }, popOutButton { "Pop Out" };

    juce::ComboBox sceneBox, paletteBox;
    juce::TextButton scenePrev { "<" }, sceneNext { ">" }, palettePrev { "<" }, paletteNext { ">" };
    juce::TextButton randomButton { "Random" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sceneAttachment, paletteAttachment;
    std::unique_ptr<juce::Component> paletteSwatch;

    std::unique_ptr<VisualizerComponent> visualizer;
    std::unique_ptr<MeterStrip> meters;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    VisualsPanel* visualsPanel = nullptr;
    ModMatrixPanel* matrixPanel = nullptr;
    AnalysisPanel* analysisPanel = nullptr;
    ControlPanel* controlPanel = nullptr;

    std::unique_ptr<juce::DocumentWindow> popOutWindow;
    int lastLearnChange = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LumenEditor)
};
