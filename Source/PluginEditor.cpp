#include "PluginEditor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    const auto accent      = juce::Colour (0xffff8a3d);
    const auto background  = juce::Colour (0xff15161a);
    const auto panelColour = juce::Colour (0xff1e2026);
}

//==============================================================================
// A slider that can be armed for MIDI learn. In learn mode, left-click arms it and
// right-click removes its mapping; otherwise it behaves like a normal slider.
class LearnableSlider : public juce::Slider
{
public:
    LearnableSlider (LumenEditor& e, MidiLearn& m, const juce::String& id)
        : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow),
          editor (e), learn (m), paramID (id)
    {
        setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
        setColour (juce::Slider::rotarySliderFillColourId, accent);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! editor.isLearnModeActive())
            return juce::Slider::mouseDown (e);

        if (e.mods.isPopupMenu())
            learn.clearMapping (paramID);
        else
            learn.startLearning (paramID);
    }

    void mouseDrag (const juce::MouseEvent& e) override { if (! editor.isLearnModeActive()) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! editor.isLearnModeActive()) juce::Slider::mouseUp (e); }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! editor.isLearnModeActive())
            return;

        const auto armed  = learn.getLearningTarget() == paramID;
        const auto mapped = learn.getMappingFor (paramID);

        g.setColour (armed ? accent : juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f, armed ? 2.0f : 1.0f);

        if (mapped.isNotEmpty())
        {
            g.setColour (accent);
            g.setFont (11.0f);
            g.drawText (mapped, getLocalBounds().removeFromTop (14), juce::Justification::centred);
        }
    }

    void refreshLearnState()
    {
        const auto mapped = learn.getMappingFor (paramID);
        setTooltip (mapped.isEmpty() ? "OSC: /lumen/" + paramID
                                     : "MIDI: " + mapped + "   OSC: /lumen/" + paramID);
        repaint();
    }

private:
    LumenEditor& editor;
    MidiLearn& learn;
    juce::String paramID;
};

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

struct LabelledSlider
{
    std::unique_ptr<LearnableSlider> slider;
    std::unique_ptr<juce::Label> label;
    std::unique_ptr<SliderAttachment> attachment;
};

static LabelledSlider makeSlider (juce::Component& parent, LumenEditor& editor, LumenProcessor& p,
                                  const juce::String& id, const juce::String& name)
{
    LabelledSlider s;
    s.slider = std::make_unique<LearnableSlider> (editor, p.midiLearn, id);
    s.label  = std::make_unique<juce::Label> (juce::String(), name);
    s.label->setJustificationType (juce::Justification::centred);
    s.label->setFont (juce::FontOptions (12.0f));
    s.attachment = std::make_unique<SliderAttachment> (p.state, id, *s.slider);
    parent.addAndMakeVisible (*s.slider);
    parent.addAndMakeVisible (*s.label);
    return s;
}

//==============================================================================
class VisualsPanel : public juce::Component
{
public:
    VisualsPanel (LumenEditor& editor, LumenProcessor& p)
    {
        for (int i = 0; i < Params::numVisuals; ++i)
            controls.push_back (makeSlider (*this, editor, p, Params::visualIds[i], Params::visualNames[i]));

        analysisHeader.setText ("Analysis", juce::dontSendNotification);
        analysisHeader.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        addAndMakeVisible (analysisHeader);

        controls.push_back (makeSlider (*this, editor, p, Params::inputGain,   "Input Gain"));
        controls.push_back (makeSlider (*this, editor, p, Params::attack,      "Attack"));
        controls.push_back (makeSlider (*this, editor, p, Params::release,     "Release"));
        controls.push_back (makeSlider (*this, editor, p, Params::sensitivity, "Onset Sens"));
        controls.push_back (makeSlider (*this, editor, p, Params::fallbackBpm, "Free BPM"));

        busBox.addItemList (p.state.getParameter (Params::analyseBus)->getAllValueStrings(), 1);
        busAttachment = std::make_unique<ComboAttachment> (p.state, Params::analyseBus, busBox);
        addAndMakeVisible (busBox);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6);
        constexpr int cols = 4, cellH = 98;
        const auto cellW = area.getWidth() / cols;

        auto layoutCells = [&] (size_t first, size_t last, juce::Rectangle<int>& region)
        {
            for (size_t i = first; i < last; ++i)
            {
                if ((i - first) % cols == 0)
                    rowArea = region.removeFromTop (cellH);

                auto cell = rowArea.removeFromLeft (cellW);
                controls[i].label->setBounds (cell.removeFromTop (16));
                controls[i].slider->setBounds (cell);
            }
        };

        layoutCells (0, (size_t) Params::numVisuals, area);
        area.removeFromTop (6);
        auto header = area.removeFromTop (24);
        busBox.setBounds (header.removeFromRight (130));
        analysisHeader.setBounds (header);
        layoutCells ((size_t) Params::numVisuals, controls.size(), area);
    }

    void refreshLearnState()
    {
        for (auto& c : controls)
            c.slider->refreshLearnState();
    }

private:
    std::vector<LabelledSlider> controls;
    juce::Label analysisHeader;
    juce::ComboBox busBox;
    std::unique_ptr<ComboAttachment> busAttachment;
    juce::Rectangle<int> rowArea;
};

//==============================================================================
class ModMatrixPanel : public juce::Component
{
public:
    ModMatrixPanel (LumenEditor& editor, LumenProcessor& p)
    {
        for (int s = 0; s < Params::numModSlots; ++s)
        {
            auto row = std::make_unique<Row>();
            row->number.setText (juce::String (s + 1), juce::dontSendNotification);
            row->source.addItemList (Params::sourceNames, 1);
            row->destination.addItemList (Params::destinationNames(), 1);

            row->amount = std::make_unique<LearnableSlider> (editor, p.midiLearn, Params::slotAmount (s));
            row->amount->setSliderStyle (juce::Slider::LinearHorizontal);
            row->amount->setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);

            row->sourceAttachment      = std::make_unique<ComboAttachment> (p.state, Params::slotSource (s), row->source);
            row->destinationAttachment = std::make_unique<ComboAttachment> (p.state, Params::slotDestination (s), row->destination);
            row->amountAttachment      = std::make_unique<SliderAttachment> (p.state, Params::slotAmount (s), *row->amount);

            for (auto* c : { (juce::Component*) &row->number, (juce::Component*) &row->source,
                             (juce::Component*) &row->destination, (juce::Component*) row->amount.get() })
                addAndMakeVisible (c);

            rows.push_back (std::move (row));
        }

        hint.setText ("Route an audio cue to a visual parameter. Amount is bipolar: negative values push the parameter down.",
                      juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, juce::Colours::grey);
        addAndMakeVisible (hint);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8);
        hint.setBounds (area.removeFromTop (36));

        for (auto& row : rows)
        {
            auto r = area.removeFromTop (34).reduced (0, 4);
            row->number.setBounds (r.removeFromLeft (22));
            row->source.setBounds (r.removeFromLeft (r.getWidth() / 3).reduced (2, 0));
            row->destination.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (2, 0));
            row->amount->setBounds (r);
        }
    }

    void refreshLearnState()
    {
        for (auto& row : rows)
            row->amount->refreshLearnState();
    }

private:
    struct Row
    {
        juce::Label number;
        juce::ComboBox source, destination;
        std::unique_ptr<LearnableSlider> amount;
        std::unique_ptr<ComboAttachment> sourceAttachment, destinationAttachment;
        std::unique_ptr<SliderAttachment> amountAttachment;
    };

    std::vector<std::unique_ptr<Row>> rows;
    juce::Label hint;
};

//==============================================================================
class ControlPanel : public juce::Component
{
public:
    explicit ControlPanel (LumenProcessor& p) : processor (p)
    {
        portLabel.setText ("OSC port", juce::dontSendNotification);
        portEditor.setInputRestrictions (5, "0123456789");
        portEditor.setText (juce::String (p.osc.getPort()), false);
        portEditor.onReturnKey = [this] { applyPort(); };
        portEditor.onFocusLost = [this] { applyPort(); };

        clearButton.onClick = [this] { processor.midiLearn.clearAll(); };

        for (auto* t : { &mappings, &oscHelp })
        {
            t->setMultiLine (true);
            t->setReadOnly (true);
            t->setCaretVisible (false);
            t->setFont (juce::FontOptions (12.0f));
        }

        juce::String help;
        help << "Send floats 0..1 to /lumen/<id>, or real values to /lumen/<id>/raw\n\n";
        for (auto* param : p.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                help << "/lumen/" << ranged->getParameterID() << "   (" << ranged->getName (40) << ")\n";
        oscHelp.setText (help, false);

        midiHeader.setText ("MIDI mappings", juce::dontSendNotification);
        midiHeader.setFont (juce::FontOptions (14.0f, juce::Font::bold));

        for (auto* c : { (juce::Component*) &portLabel, (juce::Component*) &portEditor, (juce::Component*) &oscStatus,
                         (juce::Component*) &oscHelp, (juce::Component*) &midiHeader, (juce::Component*) &clearButton,
                         (juce::Component*) &mappings })
            addAndMakeVisible (c);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8);

        auto portRow = area.removeFromTop (26);
        portLabel.setBounds (portRow.removeFromLeft (70));
        portEditor.setBounds (portRow.removeFromLeft (70));
        oscStatus.setBounds (portRow.withTrimmedLeft (8));

        area.removeFromTop (6);
        oscHelp.setBounds (area.removeFromTop (area.getHeight() / 2));

        area.removeFromTop (8);
        auto header = area.removeFromTop (26);
        clearButton.setBounds (header.removeFromRight (80));
        midiHeader.setBounds (header);
        mappings.setBounds (area.withTrimmedTop (4));
    }

    void refresh()
    {
        auto status = processor.osc.isConnected() ? juce::String ("Listening")
                                                  : juce::String ("Port unavailable");
        if (processor.osc.getMessageCount() > 0)
            status << "  |  last: " << processor.osc.getLastMessage();

        oscStatus.setText (status, juce::dontSendNotification);
        oscStatus.setColour (juce::Label::textColourId, processor.osc.isConnected() ? juce::Colours::lightgreen : juce::Colours::orangered);
    }

    void refreshMappings()
    {
        const auto lines = processor.midiLearn.describeMappings();
        mappings.setText (lines.isEmpty() ? "None yet. Turn on MIDI Learn, click a control, then move a knob or fader on your controller."
                                          : lines.joinIntoString ("\n"), false);
    }

private:
    void applyPort()
    {
        const auto port = portEditor.getText().getIntValue();
        if (port != processor.osc.getPort() || ! processor.osc.isConnected())
            processor.setOscPort (port);
    }

    LumenProcessor& processor;
    juce::Label portLabel, oscStatus, midiHeader;
    juce::TextEditor portEditor, oscHelp, mappings;
    juce::TextButton clearButton { "Clear All" };
};

//==============================================================================
class MeterStrip : public juce::Component
{
public:
    explicit MeterStrip (AudioAnalyzer& a) : analyzer (a) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (panelColour);

        auto area = getLocalBounds().reduced (8, 6);
        const auto count = Params::numSources - 1;
        const auto width = area.getWidth() / count;

        for (int src = 1; src < Params::numSources; ++src)
        {
            auto cell = area.removeFromLeft (width).reduced (4, 0);
            g.setColour (juce::Colours::grey);
            g.setFont (11.0f);
            g.drawText (Params::sourceNames[src], cell.removeFromBottom (14), juce::Justification::centred);

            auto bar = cell.reduced (0, 2).toFloat();
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (bar, 3.0f);

            const auto value = analyzer.getSource (src);
            g.setColour (accent.withAlpha (0.5f + 0.5f * value));
            g.fillRoundedRectangle (bar.removeFromBottom (bar.getHeight() * value), 3.0f);
        }
    }

private:
    AudioAnalyzer& analyzer;
};

//==============================================================================
class PopOutWindow : public juce::DocumentWindow
{
public:
    PopOutWindow (LumenProcessor& p, std::function<void()> onClose)
        : juce::DocumentWindow ("Lumen", juce::Colours::black, juce::DocumentWindow::allButtons),
          closeCallback (std::move (onClose))
    {
        setUsingNativeTitleBar (true);

        auto* view = new VisualizerComponent (p);
        view->onDoubleClick = [this] { setFullScreen (! isFullScreen()); };
        setContentOwned (view, false);

        setResizable (true, false);
        centreWithSize (1280, 720);
        setVisible (true);
    }

    void closeButtonPressed() override { closeCallback(); }

private:
    std::function<void()> closeCallback;
};

//==============================================================================
LumenEditor::LumenEditor (LumenProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p)
{
    title.setText ("LUMEN", juce::dontSendNotification);
    title.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, accent);
    addAndMakeVisible (title);

    learnButton.setClickingTogglesState (true);
    learnButton.setColour (juce::TextButton::buttonOnColourId, accent);
    learnButton.setTooltip ("Click a control, then move a MIDI knob/fader to bind it. Right-click a control to unbind.");
    learnButton.onClick = [this]
    {
        if (! learnButton.getToggleState())
            processor.midiLearn.cancelLearning();
        lastLearnChange = -1;
    };
    addAndMakeVisible (learnButton);

    popOutButton.setTooltip ("Open the visuals in their own window. Double-click it to go full screen.");
    popOutButton.onClick = [this] { togglePopOut(); };
    addAndMakeVisible (popOutButton);

    visualizer = std::make_unique<VisualizerComponent> (p);
    visualizer->onDoubleClick = [this] { togglePopOut(); };
    addAndMakeVisible (*visualizer);

    meters = std::make_unique<MeterStrip> (p.analyzer);
    addAndMakeVisible (*meters);

    visualsPanel = new VisualsPanel (*this, p);
    matrixPanel  = new ModMatrixPanel (*this, p);
    controlPanel = new ControlPanel (p);
    tabs.addTab ("Visuals",    panelColour, visualsPanel, true);
    tabs.addTab ("Mod Matrix", panelColour, matrixPanel,  true);
    tabs.addTab ("MIDI / OSC", panelColour, controlPanel, true);
    tabs.setTabBarDepth (28);
    addAndMakeVisible (tabs);

   #if JucePlugin_Build_Standalone
    // The standalone app mutes its input by default to stop feedback. Lumen never plays
    // its input back, so unmute it: the microphone is the whole point there.
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            holder->getMuteInputValue().setValue (false);
   #endif

    setResizable (true, true);
    setResizeLimits (820, 560, 3000, 2000);
    setSize (1120, 700);

    startTimerHz (30);
}

LumenEditor::~LumenEditor()
{
    stopTimer();
    popOutWindow.reset();
}

void LumenEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void LumenEditor::resized()
{
    auto area = getLocalBounds();

    auto header = area.removeFromTop (40).reduced (10, 6);
    title.setBounds (header.removeFromLeft (120));
    popOutButton.setBounds (header.removeFromRight (90));
    header.removeFromRight (8);
    learnButton.setBounds (header.removeFromRight (100));

    meters->setBounds (area.removeFromBottom (78));
    tabs.setBounds (area.removeFromRight (400));
    visualizer->setBounds (area.reduced (6));
}

void LumenEditor::timerCallback()
{
    meters->repaint();
    controlPanel->refresh();

    if (const auto change = processor.midiLearn.getChangeCount(); change != lastLearnChange)
    {
        lastLearnChange = change;
        visualsPanel->refreshLearnState();
        matrixPanel->refreshLearnState();
        controlPanel->refreshMappings();
    }
}

void LumenEditor::togglePopOut()
{
    if (popOutWindow != nullptr)
    {
        popOutWindow.reset();
        popOutButton.setButtonText ("Pop Out");
        return;
    }

    popOutWindow = std::make_unique<PopOutWindow> (processor, [safe = juce::Component::SafePointer<LumenEditor> (this)]
    {
        // Defer: the window can't delete itself from inside its own callback.
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr && safe->popOutWindow != nullptr)
                safe->togglePopOut();
        });
    });
    popOutButton.setButtonText ("Close Window");
}
