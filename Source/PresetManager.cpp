#include "PresetManager.h"
#include "Parameters.h"

namespace
{
    const juce::String fileExtension { ".lumenpreset" };

    // Built-in looks: only the values that differ from the defaults (real values; choices
    // are indices). Scenes: 0 Kaleido Rings, 1 Tunnel, 2 Plasma, 3 Starburst, 4 Wave Ring,
    // 5 Scope, 6 Julia, then 3D: 7 Orb Field, 8 Metaballs, 9 Synth Terrain, 10 Gyroid Cave,
    // 11 Fractal Sponge, 12 Equalizer City, 13 Particle Fluid. Palettes follow Palettes.h. New presets go on
    // the end, so MIDI Program Change numbers stay the same.
    struct FactoryPreset
    {
        const char* name;
        std::initializer_list<std::pair<const char*, float>> values;
        std::initializer_list<const char*> shaders = {};   // built-in custom shaders, slot 1 first
    };

    const FactoryPreset factoryPresets[]
    {
        { "Default", {} },
        { "Neon Kaleidoscope", { { "scene", 0 }, { "palette", 3 }, { "kaleido", 0.55f }, { "trails", 0.8f },
                                 { "echoZoom", 0.7f }, { "colourCycle", 0.25f } } },
        { "Fire Tunnel",       { { "scene", 1 }, { "palette", 1 }, { "kaleido", 0.0f }, { "speed", 0.5f },
                                 { "trails", 0.7f }, { "warp", 0.35f } } },
        { "Liquid Plasma",     { { "scene", 2 }, { "palette", 5 }, { "kaleido", 0.0f }, { "warp", 0.5f },
                                 { "trails", 0.85f }, { "echoTwist", 0.6f } } },
        { "Strobe Burst",      { { "scene", 3 }, { "palette", 11 }, { "kaleido", 0.4f }, { "mod2Amt", 0.9f },
                                 { "speed", 0.45f } } },
        { "Oscilloscope",      { { "scene", 5 }, { "palette", 4 }, { "kaleido", 0.0f }, { "trails", 0.9f },
                                 { "echoZoom", 0.8f }, { "wave", 0.0f } } },
        { "Ice Fractal",       { { "scene", 6 }, { "palette", 7 }, { "kaleido", 0.3f }, { "complexity", 0.7f } } },
        { "Wave Mandala",      { { "scene", 4 }, { "palette", 6 }, { "kaleido", 0.6f }, { "trails", 0.85f },
                                 { "echoTwist", 0.65f } } },
        { "VHS Tape",          { { "mediaMode", 1 }, { "fx1Type", 21 }, { "fx1Amt", 0.7f }, { "fx2Type", 20 },
                                 { "fx2Amt", 0.4f }, { "fx2Src", 0 }, { "fx3Type", 19 }, { "fx3Amt", 0.5f } } },
        { "Model Glow",        { { "mediaMode", 2 }, { "modelStyle", 3 }, { "scene", 4 }, { "fx1Type", 17 },
                                 { "fx1Amt", 0.5f }, { "fx2Type", 0 }, { "trails", 0.8f } } },
        { "Orb Flight",        { { "scene", 7 }, { "palette", 0 }, { "kaleido", 0.0f }, { "trails", 0.45f }, { "wave", 0.0f } } },
        { "Liquid Chrome",     { { "scene", 8 }, { "palette", 5 }, { "kaleido", 0.0f }, { "trails", 0.3f },
                                 { "complexity", 0.7f }, { "wave", 0.0f } } },
        { "Outrun",            { { "scene", 9 }, { "palette", 6 }, { "kaleido", 0.0f }, { "trails", 0.35f },
                                 { "speed", 0.45f }, { "wave", 0.0f } } },
        { "Gyroid Dive",       { { "scene", 10 }, { "palette", 4 }, { "kaleido", 0.0f }, { "trails", 0.6f },
                                 { "echoZoom", 0.7f }, { "wave", 0.0f } } },
        { "Menger Kaleido",    { { "scene", 11 }, { "palette", 3 }, { "kaleido", 0.45f }, { "trails", 0.5f }, { "wave", 0.0f } } },
        { "Bass City",         { { "scene", 12 }, { "palette", 3 }, { "kaleido", 0.0f }, { "trails", 0.3f },
                                 { "speed", 0.4f }, { "wave", 0.0f } } },
        { "Liquid Swarm",      { { "scene", 13 }, { "palette", 3 }, { "kaleido", 0.0f }, { "trails", 0.45f }, { "wave", 0.0f },
                                 { "particleGravity", 0.75f }, { "particleViscosity", 0.6f } } },
        { "Particle Web",      { { "scene", 13 }, { "palette", 7 }, { "kaleido", 0.0f }, { "trails", 0.3f }, { "wave", 0.0f },
                                 { "particleGravity", 0.15f }, { "particleFlow", 0.6f }, { "particleSize", 0.25f } } },
        { "Particle Mandala",  { { "scene", 13 }, { "palette", 5 }, { "kaleido", 0.5f }, { "trails", 0.6f }, { "wave", 0.0f },
                                 { "particleGravity", 0.62f }, { "particleFlow", 0.7f }, { "particleSize", 0.5f } } },
        { "Milk Flow",         { { "scene", 3 }, { "palette", 4 }, { "kaleido", 0.25f }, { "trails", 0.95f }, { "echoZoom", 0.75f },
                                 { "echoWarp", 0.7f }, { "echoCurve", 0.75f }, { "darkenCentre", 1 }, { "cornerTint", 0.8f },
                                 { "wave", 0.6f }, { "waveShape", 3 }, { "transitionStyle", 4 } } },
        { "Mirror Burst",      { { "scene", 3 }, { "palette", 3 }, { "kaleido", 0.0f }, { "trails", 0.7f }, { "echoWarp", 0.25f },
                                 { "brightness", 0.8f }, { "complexity", 0.7f }, { "videoEcho", 0.5f }, { "videoEchoOrient", 1 },
                                 { "videoEchoZoom", 0.3f }, { "cornerTint", 0.4f }, { "transitionStyle", 1 } } },
        { "Solar Plasma",      { { "scene", 2 }, { "palette", 9 }, { "kaleido", 0.0f }, { "trails", 0.9f }, { "echoWarp", 0.9f },
                                 { "echoWarpSize", 0.3f }, { "echoDriftY", 0.6f }, { "filterSolarize", 1 }, { "transitionStyle", 3 } } },

        // Starters: looks built on the custom shaders (Shaders tab). Shader blend: 0 Screen, 2 Normal.
        { "Glass Tunnel",      { { "scene", 1 }, { "palette", 3 }, { "kaleido", 0.0f }, { "trails", 0.6f }, { "speed", 0.4f } },
                               { "Liquid Glass" } },
        { "Spectrum Halo",     { { "scene", 0 }, { "palette", 7 }, { "kaleido", 0.45f }, { "trails", 0.75f }, { "brightness", 0.45f } },
                               { "Spectrum Halo", "Chroma Bloom" } },
        { "Crystal Flight",    { { "scene", 2 }, { "palette", 6 }, { "kaleido", 0.0f }, { "trails", 0.4f }, { "shader1Blend", 2 } },
                               { "Crystal Caverns", "Chroma Bloom" } },
        { "Echo Bloom",        { { "scene", 3 }, { "palette", 9 }, { "kaleido", 0.3f }, { "trails", 0.5f } },
                               { "Echo Feedback", "Chroma Bloom" } },
        { "Cell Glitch",       { { "scene", 4 }, { "palette", 11 }, { "kaleido", 0.0f }, { "trails", 0.5f }, { "shader1Mix", 0.8f } },
                               { "Voronoi Pulse", "Pixel Drift" } },

        // Cymatics: a liquid or soap film in a dish, seen by its reflections. No echo, waveform
        // or bass zoom (routes 1 and 2 off): a real dish doesn't do those. Silence leaves it flat.
        { "Faraday Dark Dish + Window Grid",
                               { { "scene", 14 }, { "trails", 0.0f }, { "wave", 0.0f }, { "mod1Amt", 0.0f }, { "mod2Amt", 0.0f },
                                 { "cymMode", 1 }, { "cymSymmetry", 1 }, { "cymComplexity", 0.55f }, { "cymHeight", 0.5f },
                                 { "cymReflect", 0.55f }, { "cymRefraction", 0.25f }, { "cymLiquidTone", 0.1f },
                                 { "cymShimmer", 0.35f }, { "cymGrain", 0.2f } } },
        { "Soap Film Iridescent + Ring Light",
                               { { "scene", 14 }, { "trails", 0.0f }, { "wave", 0.0f }, { "mod1Amt", 0.0f }, { "mod2Amt", 0.0f },
                                 { "cymMode", 0 }, { "cymComplexity", 0.6f }, { "cymHeight", 0.6f }, { "cymIridescence", 0.85f },
                                 { "cymReflect", 0.7f }, { "cymRefraction", 0.1f }, { "cymLiquidTone", 0.05f }, { "cymShimmer", 0.5f },
                                 { "cymL1Shape", 1 }, { "cymL1X", 0.5f }, { "cymL1Y", 0.5f }, { "cymL1Size", 0.55f },
                                 { "cymL1Intensity", 0.5f }, { "cymL1Detail", 0.15f }, { "cymL1Kelvin", 6500.0f }, { "cymL1Hue", 0.0f } } },
        { "Chladni Nodal Lines",
                               { { "scene", 14 }, { "trails", 0.0f }, { "wave", 0.0f }, { "mod1Amt", 0.0f }, { "mod2Amt", 0.0f },
                                 { "cymMode", 0 }, { "cymComplexity", 0.7f }, { "cymHeight", 0.3f }, { "cymNodal", 1.0f },
                                 { "cymReflect", 0.3f }, { "cymLiquidTone", 0.06f }, { "cymLiquidHue", 0.08f }, { "cymShimmer", 0.15f },
                                 { "cymDecay", 1200.0f },
                                 { "cymL1Shape", 2 }, { "cymL1X", 0.5f }, { "cymL1Y", 0.55f }, { "cymL1Size", 0.6f },
                                 { "cymL1Intensity", 0.25f }, { "cymL1Detail", 0.3f }, { "cymL1Softness", 0.4f },
                                 { "cymL1Aspect", 1.4f }, { "cymL1Kelvin", 4500.0f } } },
        // A Custom Image light (the built-in LUMEN wordmark until you choose a picture): crisp
        // on a still surface, broken into ripples by the music, inside a dim warm ring.
        { "Logo in the Ripples",
                               { { "scene", 14 }, { "trails", 0.0f }, { "wave", 0.0f }, { "mod1Amt", 0.0f }, { "mod2Amt", 0.0f },
                                 { "cymMode", 1 }, { "cymSymmetry", 1 }, { "cymComplexity", 0.45f }, { "cymHeight", 0.4f },
                                 { "cymReflect", 0.6f }, { "cymRefraction", 0.2f }, { "cymLiquidTone", 0.06f }, { "cymLiquidHue", 0.62f },
                                 { "cymShimmer", 0.3f }, { "cymDecay", 600.0f }, { "cymGrain", 0.15f }, { "cymHarmonics", 0.4f },
                                 { "cymL1On", 1 }, { "cymL1Shape", 7 }, { "cymL1X", 0.5f }, { "cymL1Y", 0.5f }, { "cymL1Size", 0.62f },
                                 { "cymL1Intensity", 0.55f }, { "cymL1Softness", 0.05f }, { "cymL1Height", 1.2f },
                                 { "cymL1Kelvin", 6500.0f }, { "cymL1Sat", 0.0f },
                                 { "cymL2On", 1 }, { "cymL2Shape", 1 }, { "cymL2X", 0.5f }, { "cymL2Y", 0.5f }, { "cymL2Size", 0.95f },
                                 { "cymL2Intensity", 0.35f }, { "cymL2Detail", 0.15f }, { "cymL2Softness", 0.3f },
                                 { "cymL2Height", 1.6f }, { "cymL2Kelvin", 3200.0f }, { "cymL2Sat", 0.0f },
                                 { "cymL3On", 0 }, { "cymL4On", 0 } } },

        // Cell Culture: a living dish down a microscope.
        { "Living Cells",      { { "scene", 15 }, { "palette", 4 }, { "kaleido", 0.0f }, { "wave", 0.0f }, { "trails", 0.25f },
                                 { "cellBehaviour", 0 }, { "cellStain", 0 }, { "cellGrowth", 0.6f }, { "cellDrift", 0.35f } } },
        { "Stained Slide",     { { "scene", 15 }, { "kaleido", 0.0f }, { "wave", 0.0f }, { "trails", 0.0f },
                                 { "mod1Amt", 0.0f }, { "mod2Amt", 0.0f }, { "mod5Amt", 0.0f },
                                 { "cellBehaviour", 3 }, { "cellStain", 2 }, { "cellEyepiece", 1 }, { "cellSize", 0.65f },
                                 { "cellDrift", 0.2f } } },
        { "Coral Mandala",     { { "scene", 15 }, { "palette", 2 }, { "kaleido", 0.45f }, { "wave", 0.0f }, { "trails", 0.4f },
                                 { "cellBehaviour", 1 }, { "cellStain", 3 }, { "cellSize", 0.35f }, { "cellDrift", 0.5f },
                                 { "colourCycle", 0.3f } } },
        { "Neon Worms",        { { "scene", 15 }, { "palette", 3 }, { "kaleido", 0.0f }, { "wave", 0.0f }, { "trails", 0.3f },
                                 { "cellBehaviour", 2 }, { "cellStain", 0 }, { "cellSize", 0.45f }, { "cellGrowth", 0.65f },
                                 { "cellDrift", 0.55f }, { "cellGlow", 0.65f }, { "colourCycle", 0.2f } } },
    };

    juce::String cleanName (const juce::String& name)
    {
        return juce::File::createLegalFileName (name.trim()).substring (0, 64);
    }
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s) : state (s)
{
    currentName = factoryPresets[0].name;
    currentValues = capture();
    rescan();
}

bool PresetManager::isLookParameter (const juce::String& id)
{
    using namespace Params;
    return id != inputGain && id != attack && id != release && id != sensitivity
        && id != fallbackBpm && id != analyseBus && id != clipCycle && id != clipOrder
        && ! id.startsWith ("logo") && ! id.startsWith ("text")   // overlays belong to the event
        && ! Params::isPerformParameter (id);                     // and pads, blackout and the crossfader to the moment
}

juce::File PresetManager::getFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
        .getChildFile ("Application Support")
       #endif
        .getChildFile ("Lumen/Presets");
}

juce::File PresetManager::fileFor (const juce::String& name) const
{
    return getFolder().getChildFile (cleanName (name) + fileExtension);
}

void PresetManager::rescan()
{
    entries.clear();

    for (auto& preset : factoryPresets)
        entries.push_back ({ preset.name, true });

    auto files = getFolder().findChildFiles (juce::File::findFiles, false, "*" + fileExtension);
    files.sort();
    for (auto& file : files)
        entries.push_back ({ file.getFileNameWithoutExtension(), false });
}

PresetManager::Values PresetManager::capture() const
{
    Values values;

    for (auto* param : state.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (isLookParameter (ranged->getParameterID()))
                values[ranged->getParameterID()] = ranged->convertFrom0to1 (ranged->getValue());

    return values;
}

void PresetManager::apply (const Values& values)
{
    for (auto* param : state.processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
        if (ranged == nullptr || ! isLookParameter (ranged->getParameterID()))
            continue;

        // Anything the preset doesn't mention goes back to its default, so a look always
        // comes out the same whatever was set before.
        const auto it = values.find (ranged->getParameterID());
        const auto normalised = it != values.end() ? ranged->convertTo0to1 (it->second) : ranged->getDefaultValue();

        if (std::abs (ranged->getValue() - normalised) > 1.0e-6f)
        {
            ranged->beginChangeGesture();
            ranged->setValueNotifyingHost (normalised);
            ranged->endChangeGesture();
        }
    }
}

namespace
{
    // Presets saved before each route had its own "both ways" switch take it from their LFOs.
    std::map<juce::String, float> withBothWays (std::map<juce::String, float> values)   // PresetManager::Values
    {
        if (values.count (Params::slotBothWays (0)) > 0)
            return values;

        const auto bothWays = Params::legacyBothWays ([&values] (const juce::String& id, float fallback)
        {
            const auto it = values.find (id);
            return it != values.end() ? it->second : fallback;
        });

        for (int s = 0; s < Params::numModSlots; ++s)
            values[Params::slotBothWays (s)] = bothWays[(size_t) s] ? 1.0f : 0.0f;

        return values;
    }
}

std::optional<PresetManager::Values> PresetManager::valuesFor (const juce::String& name) const
{
    for (auto& preset : factoryPresets)
    {
        if (name == preset.name)
        {
            Values values;
            for (auto& [id, value] : preset.values)
                values[id] = value;
            return withBothWays (std::move (values));
        }
    }

    const auto xml = juce::XmlDocument::parse (fileFor (name));
    if (xml == nullptr || ! xml->hasTagName ("LumenPreset"))
        return std::nullopt;

    Values values;
    for (auto* param : xml->getChildWithTagNameIterator ("Param"))
        values[param->getStringAttribute ("id")] = (float) param->getDoubleAttribute ("value");
    return withBothWays (std::move (values));
}

static_assert (std::tuple_size<PresetManager::ShaderIds>::value == (size_t) Params::numShaderSlots);

std::optional<PresetManager::ShaderIds> PresetManager::shadersFor (const juce::String& name) const
{
    for (auto& preset : factoryPresets)
    {
        if (name == preset.name)
        {
            ShaderIds ids;   // a built-in look without shaders clears the slots
            size_t slot = 0;
            for (auto* shader : preset.shaders)
                if (slot < ids.size())
                    ids[slot++] = juce::String ("builtin:") + shader;
            return ids;
        }
    }

    const auto xml = juce::XmlDocument::parse (fileFor (name));
    const auto* shaders = xml != nullptr ? xml->getChildByName ("Shaders") : nullptr;
    if (shaders == nullptr)
        return std::nullopt;

    ShaderIds ids;
    for (size_t slot = 0; slot < ids.size(); ++slot)
        ids[slot] = shaders->getStringAttribute ("slot" + juce::String ((int) slot + 1));
    return ids;
}

bool PresetManager::load (const juce::String& name)
{
    auto values = valuesFor (name);
    if (! values.has_value())
        return false;

    // Shaders first: loading one sets its slot's A to D and blend to the shader's own, which
    // the preset's values then override where it has them.
    if (const auto ids = shadersFor (name); ids.has_value() && setShaders != nullptr)
    {
        setShaders (*ids);

        for (int slot = 0; slot < (int) ids->size(); ++slot)
        {
            if ((*ids)[(size_t) slot].isEmpty())
                continue;

            juce::StringArray keep { Params::shaderBlend (slot) };
            for (int k = 0; k < 4; ++k)
                keep.add (Params::visualIds[Params::shaderInput (slot, k)]);

            for (auto& id : keep)
                if (values->count (id) == 0)
                    if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (id)))
                        (*values)[id] = param->convertFrom0to1 (param->getValue());
        }
    }

    apply (*values);
    currentName = name;
    currentValues = capture();   // includes the defaults filled in by apply()
    return true;
}

bool PresetManager::loadIndex (int index)
{
    return juce::isPositiveAndBelow (index, (int) entries.size()) && load (entries[(size_t) index].name);
}

void PresetManager::step (int delta)
{
    const auto count = (int) entries.size();
    auto index = 0;

    for (int i = 0; i < count; ++i)
        if (entries[(size_t) i].name == currentName)
            index = i;

    loadIndex (((index + delta) % count + count) % count);
}

bool PresetManager::save (const juce::String& name, juce::String& error)
{
    const auto clean = cleanName (name);

    if (clean.isEmpty())
    {
        error = "Give the preset a name";
        return false;
    }

    for (auto& preset : factoryPresets)
    {
        if (clean.equalsIgnoreCase (preset.name))
        {
            error = "That's a built-in preset's name; choose another";
            return false;
        }
    }

    juce::XmlElement xml ("LumenPreset");
    xml.setAttribute ("name", clean);
    xml.setAttribute ("version", 1);

    for (auto& [id, value] : capture())
    {
        auto* param = xml.createNewChildElement ("Param");
        param->setAttribute ("id", id);
        param->setAttribute ("value", value);
    }

    if (getShaders != nullptr)
    {
        auto* shaders = xml.createNewChildElement ("Shaders");
        const auto ids = getShaders();
        for (size_t slot = 0; slot < ids.size(); ++slot)
            shaders->setAttribute ("slot" + juce::String ((int) slot + 1), ids[slot]);
    }

    if (! getFolder().createDirectory() || ! xml.writeTo (fileFor (clean)))
    {
        error = "Couldn't write to " + getFolder().getFullPathName();
        return false;
    }

    currentName = clean;
    currentValues = capture();
    rescan();
    return true;
}

bool PresetManager::remove (const juce::String& name)
{
    const auto file = fileFor (name);
    if (! file.existsAsFile() || ! file.deleteFile())
        return false;

    if (name == currentName)
        currentValues.clear();   // shows as modified: the look on screen no longer has a file

    rescan();
    return true;
}

bool PresetManager::isModified() const
{
    const auto now = capture();

    if (now.size() != currentValues.size())
        return true;

    for (auto& [id, value] : now)
    {
        const auto it = currentValues.find (id);
        if (it == currentValues.end() || std::abs (it->second - value) > 1.0e-3f)
            return true;
    }

    return false;
}

void PresetManager::restoreCurrent (const juce::String& name)
{
    // The parameters themselves come back with the project; only re-read the preset's
    // values so "modified" is right.
    if (auto values = valuesFor (name))
    {
        currentName = name;
        const auto now = capture();
        currentValues = now;

        for (auto& [id, value] : now)
        {
            const auto it = values->find (id);
            if (it != values->end())
                currentValues[id] = it->second;
            else if (auto* param = state.getParameter (id))
                currentValues[id] = param->convertFrom0to1 (param->getDefaultValue());
        }
    }
}
