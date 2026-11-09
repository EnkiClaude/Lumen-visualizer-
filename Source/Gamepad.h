#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Game controllers (Xbox, PlayStation and other standard gamepads) playing Lumen.
//
// A programmable mapping turns controller inputs into changes: each mapping takes one input
// (a button, a stick axis or a trigger) to one target (any setting, or an action like "next
// scene"), in a mode:
//
//   Buttons:  Hold       the setting sits at High while held, Low when let go
//             Toggle     each press flips between Low and High
//             Set        each press jumps to High
//             Step up / Step down   the next / previous choice, or a nudge by Amount
//   Axes:     Absolute   the stick or trigger position sets the value between Low and High
//             Relative   pushing the stick moves the value, at a speed set by Amount
//
// Actions fire when their button is pressed (or a stick or trigger is pushed most of the way).
// Mappings are learnable: arm one, then press or move the input to use.
//
// The sticks and triggers are also modulation sources (Stick L X etc.), for routes that
// swing a setting and spring back when you let go.
//
// The controller is read on the message thread at 60 Hz. The source values are atomics, so
// the renderer can read them too.
class Gamepad : private juce::Timer
{
public:
    enum Input
    {
        buttonA, buttonB, buttonX, buttonY, leftShoulder, rightShoulder, leftTriggerButton, rightTriggerButton,
        leftStickButton, rightStickButton, buttonMenu, buttonView, buttonHome, dpadUp, dpadDown, dpadLeft,
        dpadRight, touchpad,
        numButtons,
        leftX = numButtons, leftY, rightX, rightY, leftTrigger, rightTrigger,
        numInputs
    };
    static constexpr int numAxes = numInputs - numButtons;
    static bool isAxis (int input) noexcept   { return input >= numButtons && input < numInputs; }
    static bool isStick (int input) noexcept  { return input >= leftX && input <= rightY; }

    struct InputName { const char* xbox; const char* playStation; };
    static const InputName inputNames[numInputs];

    enum Mode { hold, toggle, set, stepUp, stepDown, absolute, relative, numModes };
    static const char* const modeNames[numModes];

    enum Family { none, xbox, playStation, other };

    // What the controller is doing right now. Sticks are -1..1 (up and right positive),
    // triggers 0..1.
    struct State
    {
        bool connected = false;
        Family family = none;
        juce::String name;
        std::array<bool, numButtons> buttons {};
        std::array<float, numAxes> axes {};
    };

    // Where the input comes from: the platform's game controller support.
    class Backend
    {
    public:
        virtual ~Backend() = default;
        virtual void poll (State&) = 0;
        static std::unique_ptr<Backend> create();   // Gamepad_mac.mm, or Gamepad_stub.cpp
    };

    struct Mapping
    {
        int input = buttonA;
        juce::String target;        // a parameter ID, or "action:" + an action name
        int mode = hold;
        float amount = 0.5f;        // Relative: speed; Step: size (0..1 of the range)
        float low = 0.0f, high = 1.0f;   // normalised range
        bool invert = false;
    };

    struct Action { const char* id; const char* name; };
    static const Action actions[];
    static constexpr const char* actionPrefix = "action:";

    using ActionHandler = std::function<void (const juce::String& action)>;

    // Message thread. Pass nullptr for the backend to use the platform's.
    Gamepad (juce::AudioProcessor&, ActionHandler, std::unique_ptr<Backend> = nullptr);
    ~Gamepad() override;

    std::atomic<bool> enabled { true };

    // Message thread
    const std::vector<Mapping>& getMappings() const noexcept { return mappings; }
    void setMapping (int index, const Mapping&);
    void addMapping();
    void removeMapping (int index);
    void resetToDefaults();      // the user's saved default, or the built-in one
    bool saveAsUserDefault (juce::String& error) const;
    void learn (int index);      // the next input pressed or moved goes into this mapping (-1: stop)
    int getLearning() const noexcept { return learning; }
    int getChangeCount() const noexcept { return changeCount; }

    State getState() const;      // for the sidebar's monitor
    juce::Array<int> getActiveInputs() const;

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);
    static inline const juce::Identifier treeType { "GameController" };

    // Any thread: a stick or trigger as a modulation source, 0..1 (sticks rest at 0.5).
    float getAxisSource (int axis) const noexcept;

    // Advances by dt seconds with this input (the timer does this; tests call it directly).
    void process (const State&, float dt);

    static std::vector<Mapping> builtInDefaults();
    static juce::File userDefaultFile();

private:
    void timerCallback() override;
    void apply (const Mapping&, size_t index, const State&, float dt);
    float shaped (int input, const State&) const;
    void setParam (juce::RangedAudioParameter&, float normalised);
    int paramIndex (const juce::String& id) const;

    juce::AudioProcessor& processor;
    std::map<juce::String, int> paramIndices;   // parameter ID -> position, looked up once
    ActionHandler onAction;
    std::unique_ptr<Backend> backend;

    std::vector<Mapping> mappings;
    State current, previous;
    std::vector<float> accumulators;   // per mapping: relative moves on stepped settings
    std::vector<bool> engaged;         // per mapping: an absolute axis has moved since it was mapped
    std::vector<float> relativeValue;  // per mapping: where a relative move has got to, exactly
    int learning = -1;
    int changeCount = 0;
    double lastTick = 0.0;

    std::array<std::atomic<float>, numAxes> axisSources;

    JUCE_DECLARE_NON_COPYABLE (Gamepad)
};
