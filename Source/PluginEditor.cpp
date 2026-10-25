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
// Lays out labelled knobs in a grid, a row at a time.
static void layoutKnobs (std::vector<LabelledSlider>& controls, size_t first, size_t last,
                         juce::Rectangle<int>& area, int columns, int cellHeight)
{
    const auto cellWidth = area.getWidth() / columns;
    juce::Rectangle<int> row;

    for (size_t i = first; i < last; ++i)
    {
        if ((i - first) % (size_t) columns == 0)
            row = area.removeFromTop (cellHeight);

        auto cell = row.removeFromLeft (cellWidth);
        controls[i].label->setBounds (cell.removeFromTop (16));
        controls[i].slider->setBounds (cell);
    }
}

static void styleHeader (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (juce::FontOptions (14.0f, juce::Font::bold));
}

//==============================================================================
class VisualsPanel : public juce::Component
{
public:
    VisualsPanel (LumenEditor& editor, LumenProcessor& p)
    {
        for (int i = 0; i < Params::numVisuals; ++i)
            controls.push_back (makeSlider (*this, editor, p, Params::visualIds[i], Params::visualNames[i]));

        styleHeader (cycleHeader, "Auto Cycle");
        addAndMakeVisible (cycleHeader);

        modeBox.addItemList (Params::cycleModeNames, 1);
        lengthBox.addItemList (Params::cycleLengthNames, 1);
        modeAttachment   = std::make_unique<ComboAttachment> (p.state, Params::cycleMode, modeBox);
        lengthAttachment = std::make_unique<ComboAttachment> (p.state, Params::cycleLength, lengthBox);
        modeBox.setTooltip ("Change scene and/or palette automatically, in time with the music");
        lengthBox.setTooltip ("How often auto cycle changes the look");
        addAndMakeVisible (modeBox);
        addAndMakeVisible (lengthBox);

        controls.push_back (makeSlider (*this, editor, p, Params::transition, "Transition"));
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6);
        layoutKnobs (controls, 0, (size_t) Params::numVisuals, area, 5, 90);

        area.removeFromTop (10);
        cycleHeader.setBounds (area.removeFromTop (22));

        auto row = area.removeFromTop (90);
        auto transitionCell = row.removeFromRight (90);
        controls.back().label->setBounds (transitionCell.removeFromTop (16));
        controls.back().slider->setBounds (transitionCell);

        auto boxes = row.withTrimmedRight (10).reduced (0, 16);
        modeBox.setBounds (boxes.removeFromTop (26).reduced (0, 1));
        boxes.removeFromTop (6);
        lengthBox.setBounds (boxes.removeFromTop (26).reduced (0, 1));
    }

    void refreshLearnState()
    {
        for (auto& c : controls)
            c.slider->refreshLearnState();
    }

private:
    std::vector<LabelledSlider> controls;
    juce::Label cycleHeader;
    juce::ComboBox modeBox, lengthBox;
    std::unique_ptr<ComboAttachment> modeAttachment, lengthAttachment;
};

//==============================================================================
class AnalysisPanel : public juce::Component
{
public:
    AnalysisPanel (LumenEditor& editor, LumenProcessor& p)
    {
        controls.push_back (makeSlider (*this, editor, p, Params::inputGain,   "Input Gain"));
        controls.push_back (makeSlider (*this, editor, p, Params::attack,      "Attack"));
        controls.push_back (makeSlider (*this, editor, p, Params::release,     "Release"));
        controls.push_back (makeSlider (*this, editor, p, Params::sensitivity, "Onset Sens"));
        controls.push_back (makeSlider (*this, editor, p, Params::fallbackBpm, "Free BPM"));

        styleHeader (busLabel, "Analyse");
        addAndMakeVisible (busLabel);
        busBox.addItemList (p.state.getParameter (Params::analyseBus)->getAllValueStrings(), 1);
        busAttachment = std::make_unique<ComboAttachment> (p.state, Params::analyseBus, busBox);
        addAndMakeVisible (busBox);

        hint.setText ("Attack/Release smooth the Level, band and Brightness cues. Free BPM drives the beat "
                      "ramps and auto cycle when the host isn't playing (or in the standalone app).",
                      juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, juce::Colours::grey);
        addAndMakeVisible (hint);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6);
        auto busRow = area.removeFromTop (28);
        busLabel.setBounds (busRow.removeFromLeft (70));
        busBox.setBounds (busRow.removeFromLeft (150).reduced (0, 1));
        area.removeFromTop (8);
        layoutKnobs (controls, 0, controls.size(), area, 4, 98);
        hint.setBounds (area.removeFromTop (60));
    }

    void refreshLearnState()
    {
        for (auto& c : controls)
            c.slider->refreshLearnState();
    }

private:
    std::vector<LabelledSlider> controls;
    juce::Label busLabel, hint;
    juce::ComboBox busBox;
    std::unique_ptr<ComboAttachment> busAttachment;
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
// Preview of the current palette's gradient. Click to step to the next palette.
class PaletteSwatch : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit PaletteSwatch (LumenProcessor& p) : processor (p)
    {
        setTooltip ("Current colour palette. Click for the next one.");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        const auto palette = (int) processor.state.getRawParameterValue (Params::palette)->load();
        auto area = getLocalBounds().toFloat().reduced (1.0f);

        juce::ColourGradient gradient;
        gradient.point1 = area.getTopLeft();
        gradient.point2 = area.getTopRight();
        for (int i = 0; i <= 12; ++i)
            gradient.addColour (i / 12.0, Palettes::colourAt (palette, (float) i / 12.0f));

        g.setGradientFill (gradient);
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.drawRoundedRectangle (area, 4.0f, 1.0f);
    }

    void mouseUp (const juce::MouseEvent&) override { processor.stepChoice (Params::palette, 1); }

private:
    LumenProcessor& processor;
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
        view->onDoubleClick = view->onToggleFullScreen = [this] { setFullScreen (! isFullScreen()); };
        setContentOwned (view, false);

        setResizable (true, false);
        centreWithSize (1280, 720);
        setVisible (true);
        view->grabKeyboardFocus();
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

    auto setUpChoice = [this] (juce::ComboBox& box, const juce::StringArray& names, const juce::String& id,
                               std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& attachment,
                               juce::TextButton& prev, juce::TextButton& next)
    {
        box.addItemList (names, 1);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.state, id, box);
        prev.onClick = [this, id] { processor.stepChoice (id, -1); };
        next.onClick = [this, id] { processor.stepChoice (id, 1); };

        for (auto* c : { (juce::Component*) &prev, (juce::Component*) &box, (juce::Component*) &next })
            addAndMakeVisible (c);
    };

    setUpChoice (sceneBox,   Params::sceneNames, Params::scene,   sceneAttachment,   scenePrev,   sceneNext);
    setUpChoice (paletteBox, Palettes::names(),  Params::palette, paletteAttachment, palettePrev, paletteNext);
    sceneBox.setTooltip ("Scene: the base pattern (keys: Space / Left / Right)");
    paletteBox.setTooltip ("Colour palette (keys: Up / Down)");

    paletteSwatch = std::make_unique<PaletteSwatch> (p);
    addAndMakeVisible (*paletteSwatch);

    randomButton.setTooltip ("MilkDrop-style random preset: new scene, palette and shape settings (key: R)");
    randomButton.onClick = [this] { processor.randomiseLook(); };
    addAndMakeVisible (randomButton);

    popOutButton.setTooltip ("Open the visuals in their own window. Double-click it to go full screen.");
    popOutButton.onClick = [this] { togglePopOut(); };
    addAndMakeVisible (popOutButton);

    visualizer = std::make_unique<VisualizerComponent> (p);
    visualizer->onDoubleClick = [this] { togglePopOut(); };
    addAndMakeVisible (*visualizer);

    meters = std::make_unique<MeterStrip> (p.analyzer);
    addAndMakeVisible (*meters);

    visualsPanel  = new VisualsPanel (*this, p);
    matrixPanel   = new ModMatrixPanel (*this, p);
    analysisPanel = new AnalysisPanel (*this, p);
    controlPanel  = new ControlPanel (p);
    tabs.addTab ("Visuals",    panelColour, visualsPanel,  true);
    tabs.addTab ("Mod Matrix", panelColour, matrixPanel,   true);
    tabs.addTab ("Analysis",   panelColour, analysisPanel, true);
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
    setResizeLimits (1000, 640, 3000, 2000);
    setSize (1180, 720);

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
    title.setBounds (header.removeFromLeft (84));

    popOutButton.setBounds (header.removeFromRight (100));
    header.removeFromRight (8);
    learnButton.setBounds (header.removeFromRight (100));

    scenePrev.setBounds (header.removeFromLeft (26));
    sceneBox.setBounds (header.removeFromLeft (150).reduced (2, 0));
    sceneNext.setBounds (header.removeFromLeft (26));
    header.removeFromLeft (14);
    palettePrev.setBounds (header.removeFromLeft (26));
    paletteBox.setBounds (header.removeFromLeft (120).reduced (2, 0));
    paletteNext.setBounds (header.removeFromLeft (26));
    header.removeFromLeft (6);
    paletteSwatch->setBounds (header.removeFromLeft (90).reduced (0, 2));
    header.removeFromLeft (14);
    randomButton.setBounds (header.removeFromLeft (80));

    meters->setBounds (area.removeFromBottom (78));
    tabs.setBounds (area.removeFromRight (400));
    visualizer->setBounds (area.reduced (6));
}

void LumenEditor::timerCallback()
{
    meters->repaint();
    paletteSwatch->repaint();
    controlPanel->refresh();

    if (const auto change = processor.midiLearn.getChangeCount(); change != lastLearnChange)
    {
        lastLearnChange = change;
        visualsPanel->refreshLearnState();
        matrixPanel->refreshLearnState();
        analysisPanel->refreshLearnState();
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
