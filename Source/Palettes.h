#pragma once

#include <juce_graphics/juce_graphics.h>

// Colour schemes. Each is a looping gradient of six colours: patterns look up a
// position 0..1 and wrap around, so the Hue and Colour Cycle controls rotate through it.
// To add one, append a line here; it shows up in the Palette menu automatically.
namespace Palettes
{
    inline constexpr int numStops = 6;

    struct Palette
    {
        const char* name;
        juce::uint32 stops[numStops];
    };

    inline constexpr Palette all[]
    {
        { "Spectrum", { 0xff0040, 0xff8000, 0xffee00, 0x00e070, 0x0080ff, 0x8000ff } },
        { "Fire",     { 0x000000, 0x600000, 0xd02000, 0xff8000, 0xffd040, 0xfff8e0 } },
        { "Ocean",    { 0x001020, 0x003060, 0x0070a0, 0x00b0c0, 0x80f0e0, 0x004070 } },
        { "Neon",     { 0xff00a0, 0x200040, 0x00f0ff, 0x100020, 0xa0ff00, 0x300030 } },
        { "Toxic",    { 0x0a1a00, 0x40ff00, 0xd0ff20, 0x104000, 0x00ff90, 0x002010 } },
        { "Vapor",    { 0xff71ce, 0xb967ff, 0x01cdfe, 0x05ffa1, 0xfffb96, 0x7a3cff } },
        { "Sunset",   { 0x1a0530, 0x6a0d5f, 0xd6336c, 0xff7f3f, 0xffd166, 0x3a1050 } },
        { "Ice",      { 0x000818, 0x103060, 0x4090d0, 0xb0e0ff, 0xffffff, 0x2050a0 } },
        { "Lava",     { 0x000000, 0x400000, 0xff2000, 0x200000, 0xff6000, 0x100000 } },
        { "Gold",     { 0x100800, 0x604010, 0xd0a030, 0xfff0b0, 0x906010, 0x201000 } },
        { "Forest",   { 0x051a05, 0x1f5f1f, 0x7fbf3f, 0x2f4f1f, 0xd0e080, 0x103010 } },
        { "Acid",     { 0xff00ff, 0x00ff00, 0xffff00, 0xff0000, 0x00ffff, 0x0000ff } },
        { "Mono",     { 0x000000, 0x404040, 0xa0a0a0, 0xffffff, 0x808080, 0x202020 } },
    };

    inline constexpr int numPalettes = (int) std::size (all);

    inline juce::StringArray names()
    {
        juce::StringArray result;
        for (auto& p : all)
            result.add (p.name);
        return result;
    }

    inline juce::Colour stopColour (int palette, int stop)
    {
        return juce::Colour (0xff000000 | all[juce::jlimit (0, numPalettes - 1, palette)].stops[stop % numStops]);
    }

    // Same lookup as the shader, for drawing previews in the UI.
    inline juce::Colour colourAt (int palette, float position)
    {
        const auto scaled = (position - std::floor (position)) * (float) numStops;
        const auto index  = (int) scaled;
        return stopColour (palette, index).interpolatedWith (stopColour (palette, index + 1), scaled - (float) index);
    }
}
