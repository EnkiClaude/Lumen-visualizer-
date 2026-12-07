#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "MediaFrame.h"

// The logo and text drawn over the visuals at events, for an artist or a brand.
//
// This holds the content: the logo file and the words with their font, colour and
// alignment, each turned into a picture once when it changes. Whether they show, and where
// and how big, are parameters (see Params::logoShow etc.), so they can be switched from
// MIDI, OSC or DAW automation. The renderer draws both over the final picture.
class Overlays
{
public:
    struct Picture
    {
        MediaFrame frame;   // premultiplied BGRA, top row first
        float lineHeight = 0.0f;   // text: pixels per line, so the renderer can size by line height
    };

    struct Snapshot
    {
        std::shared_ptr<const Picture> logo, text, lightImage;
        juce::uint32 logoId = 0, textId = 0, lightImageId = 0;   // change whenever the picture does
        juce::Colour textColour { juce::Colours::white };   // the text is drawn white, then tinted
        int cue = 0, numCues = 0;
    };

    struct TextStyle
    {
        juce::String text, font;
        bool bold = true, shadow = true;
        juce::Colour colour { juce::Colours::white };
        int align = 0;   // -1 left, 0 centre, 1 right (follows the position's column)

        bool operator== (const TextStyle& o) const
        {
            return text == o.text && font == o.font && bold == o.bold && shadow == o.shadow
                && colour == o.colour && align == o.align;
        }
    };

    Overlays();

    // Message thread
    bool loadLogo (const juce::File&, juce::String& error);
    void clearLogo();
    juce::File getLogoFile() const               { return logoFile; }
    juce::Point<int> getLogoSize() const;

    // The Cymatics scene's Custom Image light: a picture whose brightness (and colour) is the
    // light's shape. One picture, shared by every light set to Custom Image. Until one is
    // chosen (and after Clear), a built-in Lumen wordmark stands in, so presets that use the
    // light show something anywhere.
    bool loadLightImage (const juce::File&, juce::String& error);
    void clearLightImage();
    juce::File getLightImageFile() const         { return lightImageFile; }

    void setText (const TextStyle&);
    const TextStyle& getTextStyle() const noexcept { return style; }

    // Cues: the text's blocks, split at blank lines, shown one at a time (0-based).
    static juce::Array<juce::StringArray> splitCues (const juce::String& text);
    int getNumCues() const;
    int getCue() const noexcept { return cue; }
    void setCue (int);
    void stepCue (int delta);   // wraps around

    static juce::StringArray logoExtensions();   // images, plus SVG
    static juce::String defaultFont();

    // Any thread
    Snapshot get() const;

private:
    void renderText();
    static std::shared_ptr<Picture> loadPicture (const juce::File&, juce::String& error);
    static std::shared_ptr<const Picture> builtInLightImage();

    mutable juce::SpinLock lock;
    Snapshot current;
    juce::File logoFile, lightImageFile;
    TextStyle style;
    int cue = 0;
    juce::uint32 nextId = 1;
};
