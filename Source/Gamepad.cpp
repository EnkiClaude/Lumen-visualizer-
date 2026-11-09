#include "Gamepad.h"

const Gamepad::InputName Gamepad::inputNames[numInputs] {
    { "A", "Cross" }, { "B", "Circle" }, { "X", "Square" }, { "Y", "Triangle" },
    { "LB", "L1" }, { "RB", "R1" }, { "LT (press)", "L2 (press)" }, { "RT (press)", "R2 (press)" },
    { "Left stick click", "L3" }, { "Right stick click", "R3" }, { "Menu", "Options" }, { "View", "Share / Create" },
    { "Xbox button", "PS button" }, { "D-pad up", "D-pad up" }, { "D-pad down", "D-pad down" },
    { "D-pad left", "D-pad left" }, { "D-pad right", "D-pad right" }, { "Touchpad click", "Touchpad click" },
    { "Left stick X", "Left stick X" }, { "Left stick Y", "Left stick Y" },
    { "Right stick X", "Right stick X" }, { "Right stick Y", "Right stick Y" },
    { "LT", "L2" }, { "RT", "R2" },
};

const char* const Gamepad::modeNames[numModes] { "Hold", "Toggle", "Set", "Step up", "Step down", "Absolute", "Relative" };

const Gamepad::Action Gamepad::actions[] {
    { "nextScene", "Next scene" },     { "prevScene", "Previous scene" },
    { "nextPalette", "Next palette" }, { "prevPalette", "Previous palette" },
    { "randomise", "Randomise" },      { "mutate", "Mutate" },
    { "nextPreset", "Next preset" },   { "prevPreset", "Previous preset" },
    { "blackout", "Blackout on/off" }, { "crossfadeA", "Crossfader: go A" }, { "crossfadeB", "Crossfader: go B" },
    { "nextClip", "Next clip" },       { "prevClip", "Previous clip" },
    { "recenterMedia", "Recenter picture" }, { "recordToggle", "Record on/off" },
    { nullptr, nullptr }
};

namespace
{
    constexpr float stickDeadZone = 0.15f, triggerDeadZone = 0.05f;
    constexpr float pressThreshold = 0.6f;   // a stick or trigger pushed this far counts as pressed

    Gamepad::Mapping make (int input, const juce::String& target, int mode)
    {
        Gamepad::Mapping m;
        m.input = input;
        m.target = target;
        m.mode = mode;
        return m;
    }
}

std::vector<Gamepad::Mapping> Gamepad::builtInDefaults()
{
    const juce::String a (actionPrefix);
    return {
        make (dpadRight, a + "nextScene", hold),     make (dpadLeft, a + "prevScene", hold),
        make (dpadUp, a + "nextPalette", hold),      make (dpadDown, a + "prevPalette", hold),
        make (buttonA, "perfFlash", hold),           make (buttonX, "perfStrobe", hold),
        make (buttonB, a + "blackout", hold),        make (buttonY, a + "mutate", hold),
        make (leftShoulder, a + "prevPreset", hold), make (rightShoulder, a + "nextPreset", hold),
        make (leftTriggerButton, "perfFreeze", hold), make (rightTrigger, "crossfade", absolute),
        make (rightStickButton, "perfPunch", hold),  make (buttonView, "perfInvert", hold),
        make (buttonMenu, a + "randomise", hold),
        make (leftX, "hue", relative),               make (leftY, "zoom", relative),
        make (rightX, "warp", relative),             make (rightY, "kaleido", relative),
    };
}

juce::File Gamepad::userDefaultFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
        .getChildFile ("Application Support")
       #endif
        .getChildFile ("Lumen/Controller.xml");
}

Gamepad::Gamepad (juce::AudioProcessor& p, ActionHandler handler, std::unique_ptr<Backend> b)
    : processor (p), onAction (std::move (handler)), backend (b != nullptr ? std::move (b) : Backend::create())
{
    for (auto a = 0; a < numAxes; ++a)
        axisSources[(size_t) a].store (isStick (numButtons + a) ? 0.5f : 0.0f);

    const auto& params = processor.getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (params[i]))
            paramIndices[ranged->getParameterID()] = i;

    resetToDefaults();
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

Gamepad::~Gamepad()
{
    stopTimer();
}

//==============================================================================
void Gamepad::setMapping (int index, const Mapping& mapping)
{
    if (! juce::isPositiveAndBelow (index, (int) mappings.size()))
        return;

    mappings[(size_t) index] = mapping;
    engaged[(size_t) index] = false;
    accumulators[(size_t) index] = 0.0f;
    relativeValue[(size_t) index] = -1.0f;
    ++changeCount;
}

void Gamepad::addMapping()
{
    mappings.push_back ({});
    mappings.back().target = {};   // a new row starts unassigned
    accumulators.push_back (0.0f);
    engaged.push_back (false);
    relativeValue.push_back (-1.0f);
    ++changeCount;
}

void Gamepad::removeMapping (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) mappings.size()))
        return;

    mappings.erase (mappings.begin() + index);
    accumulators.erase (accumulators.begin() + index);
    engaged.erase (engaged.begin() + index);
    relativeValue.erase (relativeValue.begin() + index);
    learning = -1;
    ++changeCount;
}

void Gamepad::resetToDefaults()
{
    mappings = builtInDefaults();

    if (auto xml = juce::XmlDocument::parse (userDefaultFile()))
        fromValueTree (juce::ValueTree::fromXml (*xml));   // the user's own default, if saved

    accumulators.assign (mappings.size(), 0.0f);
    engaged.assign (mappings.size(), false);
    relativeValue.assign (mappings.size(), -1.0f);
    learning = -1;
    ++changeCount;
}

bool Gamepad::saveAsUserDefault (juce::String& error) const
{
    const auto file = userDefaultFile();
    file.getParentDirectory().createDirectory();

    if (auto xml = toValueTree().createXml(); xml != nullptr && xml->writeTo (file))
        return true;

    error = "Couldn't save to " + file.getFullPathName();
    return false;
}

void Gamepad::learn (int index)
{
    learning = juce::isPositiveAndBelow (index, (int) mappings.size()) ? index : -1;
    ++changeCount;
}

juce::ValueTree Gamepad::toValueTree() const
{
    juce::ValueTree tree (treeType);
    tree.setProperty ("enabled", enabled.load(), nullptr);

    for (const auto& m : mappings)
    {
        juce::ValueTree map ("Map");
        map.setProperty ("input", m.input, nullptr);
        map.setProperty ("target", m.target, nullptr);
        map.setProperty ("mode", m.mode, nullptr);
        map.setProperty ("amount", m.amount, nullptr);
        map.setProperty ("low", m.low, nullptr);
        map.setProperty ("high", m.high, nullptr);
        map.setProperty ("invert", m.invert, nullptr);
        tree.appendChild (map, nullptr);
    }

    return tree;
}

void Gamepad::fromValueTree (const juce::ValueTree& tree)
{
    if (! tree.hasType (treeType))
        return;

    enabled.store ((bool) tree.getProperty ("enabled", true));
    mappings.clear();

    for (const auto& map : tree)
    {
        Mapping m;
        m.input  = juce::jlimit (0, numInputs - 1, (int) map.getProperty ("input", 0));
        m.target = map.getProperty ("target").toString();
        m.mode   = juce::jlimit (0, numModes - 1, (int) map.getProperty ("mode", 0));
        m.amount = juce::jlimit (0.0f, 1.0f, (float) map.getProperty ("amount", 0.5f));
        m.low    = juce::jlimit (0.0f, 1.0f, (float) map.getProperty ("low", 0.0f));
        m.high   = juce::jlimit (0.0f, 1.0f, (float) map.getProperty ("high", 1.0f));
        m.invert = (bool) map.getProperty ("invert", false);
        mappings.push_back (m);
    }

    accumulators.assign (mappings.size(), 0.0f);
    engaged.assign (mappings.size(), false);
    relativeValue.assign (mappings.size(), -1.0f);
    learning = -1;
    ++changeCount;
}

//==============================================================================
Gamepad::State Gamepad::getState() const
{
    return current;
}

juce::Array<int> Gamepad::getActiveInputs() const
{
    juce::Array<int> active;
    for (int i = 0; i < numInputs; ++i)
        if (std::abs (shaped (i, current)) > 0.3f)
            active.add (i);
    return active;
}

float Gamepad::getAxisSource (int axis) const noexcept
{
    return juce::isPositiveAndBelow (axis, numAxes) ? axisSources[(size_t) axis].load (std::memory_order_relaxed) : 0.0f;
}

// An input's value with the dead zones taken out: buttons 0 or 1, sticks -1..1, triggers 0..1.
float Gamepad::shaped (int input, const State& state) const
{
    if (! isAxis (input))
        return juce::isPositiveAndBelow (input, (int) numButtons) && state.buttons[(size_t) input] ? 1.0f : 0.0f;

    const auto raw = state.axes[(size_t) (input - numButtons)];
    const auto zone = isStick (input) ? stickDeadZone : triggerDeadZone;
    const auto size = std::abs (raw);
    return size <= zone ? 0.0f : std::copysign ((size - zone) / (1.0f - zone), raw);
}

int Gamepad::paramIndex (const juce::String& id) const
{
    const auto it = paramIndices.find (id);
    return it != paramIndices.end() ? it->second : -1;
}

void Gamepad::setParam (juce::RangedAudioParameter& param, float normalised)
{
    param.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
}

void Gamepad::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto dt = (float) juce::jlimit (0.0, 0.1, (now - lastTick) * 0.001);
    lastTick = now;

    State state;
    backend->poll (state);
    process (state, dt);
}

void Gamepad::process (const State& state, float dt)
{
    // With the controller off or unplugged, everything is let go (held settings are released).
    State idle;
    const auto& input = enabled.load() && state.connected ? state : idle;
    current = state;

    for (int a = 0; a < numAxes; ++a)
    {
        const auto value = shaped (numButtons + a, input);
        axisSources[(size_t) a].store (isStick (numButtons + a) ? 0.5f + 0.5f * value : value, std::memory_order_relaxed);
    }

    if (learning >= 0 && input.connected)
    {
        // The first button pressed, or stick or trigger pushed well over, becomes the input.
        for (int i = 0; i < numInputs; ++i)
        {
            const auto now = std::abs (shaped (i, input)) > pressThreshold;
            const auto before = std::abs (shaped (i, previous)) > pressThreshold;
            if (! now || before)
                continue;

            auto& m = mappings[(size_t) learning];
            m.input = i;
            if (isAxis (i) && m.mode < absolute)   m.mode = isStick (i) ? relative : absolute;
            if (! isAxis (i) && m.mode >= absolute) m.mode = hold;
            engaged[(size_t) learning] = false;
            learning = -1;
            ++changeCount;
            previous = input;
            return;   // this press only picked the input
        }

        previous = input;
        return;
    }

    for (size_t i = 0; i < mappings.size(); ++i)
        apply (mappings[i], i, input, dt);

    previous = input;
}

void Gamepad::apply (const Mapping& m, size_t index, const State& state, float dt)
{
    if (m.target.isEmpty())
        return;

    const auto value  = shaped (m.input, state);
    const auto down   = std::abs (value) > (isAxis (m.input) ? pressThreshold : 0.5f);
    const auto before = std::abs (shaped (m.input, previous)) > (isAxis (m.input) ? pressThreshold : 0.5f);

    if (m.target.startsWith (actionPrefix))
    {
        if (down && ! before && onAction != nullptr)
            onAction (m.target.fromFirstOccurrenceOf (actionPrefix, false, false));
        return;
    }

    auto* param = dynamic_cast<juce::RangedAudioParameter*> (processor.getParameters()[paramIndex (m.target)]);
    if (param == nullptr)
        return;

    const auto steps = param->getNumSteps();
    const auto stepped = steps > 1 && steps <= 128;   // choices, switches and whole numbers

    if (! isAxis (m.input) || m.mode < absolute)   // button modes (a stick or trigger can act as a button)
    {
        const auto pressed = down && ! before;

        switch (m.mode)
        {
            case hold:     if (down != before) setParam (*param, down ? m.high : m.low); break;
            case toggle:   if (pressed) setParam (*param, param->getValue() > (m.low + m.high) * 0.5f ? m.low : m.high); break;
            case set:      if (pressed) setParam (*param, m.high); break;
            case stepUp:
            case stepDown:
            {
                if (! pressed)
                    break;

                const auto direction = m.mode == stepUp ? 1 : -1;
                if (stepped)
                {
                    const auto choice = juce::roundToInt (param->getValue() * (float) (steps - 1));
                    setParam (*param, (float) (((choice + direction) % steps + steps) % steps) / (float) (steps - 1));   // wraps round
                }
                else
                {
                    setParam (*param, param->getValue() + (float) direction * juce::jmax (0.01f, m.amount * 0.25f));
                }
                break;
            }
            default: break;
        }
        return;
    }

    if (! state.connected)
        return;   // unplugged: absolute and relative mappings leave things where they are

    if (m.mode == absolute)
    {
        // Only once the input has moved: a resting stick or trigger shouldn't take over a setting.
        if (! engaged[index])
        {
            if (std::abs (value) < 1.0e-6f)   // still at rest
                return;
            engaged[index] = true;
        }

        auto position = isStick (m.input) ? 0.5f + 0.5f * value : value;
        if (m.invert)
            position = 1.0f - position;

        const auto target = m.low + (m.high - m.low) * position;
        if (std::abs (target - param->getValue()) > 0.002f)
            setParam (*param, target);
        return;
    }

    // Relative: the further the push, the faster the setting moves.
    const auto push = m.invert ? -value : value;
    if (std::abs (push) < 1.0e-6f)
    {
        accumulators[index] = 0.0f;
        return;
    }

    if (stepped)
    {
        auto& acc = accumulators[index];
        acc += push * dt * (1.0f + m.amount * 9.0f);   // 1 to 10 steps a second, flat out
        if (std::abs (acc) >= 1.0f)
        {
            const auto direction = acc > 0.0f ? 1 : -1;
            acc -= (float) direction;
            const auto stepIndex = juce::roundToInt (param->getValue() * (float) (steps - 1));
            setParam (*param, (float) juce::jlimit (0, steps - 1, stepIndex + direction) / (float) (steps - 1));
        }
        return;
    }

    // Kept here rather than read back each time, so small moves add up even on a setting that
    // rounds to steps; picked up afresh if something else has moved the setting meanwhile.
    auto& exact = relativeValue[index];
    if (exact < 0.0f || std::abs (exact - param->getValue()) > 0.02f)
        exact = param->getValue();

    exact = juce::jlimit (0.0f, 1.0f, exact + push * dt * (0.1f + m.amount * 1.9f));   // 0.1 to 2 ranges a second
    setParam (*param, exact);
}
