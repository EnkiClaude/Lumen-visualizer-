#include "Overlays.h"
#include "MediaSource.h"

namespace
{
    constexpr int maxLogoSize = 2048;
    constexpr float fontHeight = 140.0f;   // text is drawn this big, then scaled on screen
    constexpr int maxLines = 6;
}

juce::StringArray Overlays::logoExtensions()
{
    auto extensions = MediaSource::imageExtensions();
    extensions.add ("svg");
    return extensions;
}

juce::String Overlays::defaultFont()
{
   #if JUCE_MAC
    return "Helvetica Neue";
   #else
    return juce::Font::getDefaultSansSerifFontName();
   #endif
}

Overlays::Overlays()
{
    current.lightImage = builtInLightImage();
    current.lightImageId = nextId++;
}

// The stand-in picture: LUMEN in bold capitals between two thin rules, white on clear.
std::shared_ptr<const Overlays::Picture> Overlays::builtInLightImage()
{
    static const auto picture = []
    {
        constexpr int width = 1024, height = 384;
        juce::Image image (juce::Image::ARGB, width, height, true);
        {
            juce::Graphics g (image);
            g.setColour (juce::Colours::white);

            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (juce::FontOptions (defaultFont(), 200.0f, juce::Font::bold).withKerningFactor (0.12f),
                                  "LUMEN", 0.0f, 0.0f);
            juce::Path path;
            glyphs.createPath (path);
            const auto area = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (90.0f, 105.0f);
            path.applyTransform (path.getTransformToScaleToFit (area, true));
            g.fillPath (path);

            g.fillRect (juce::Rectangle<float> (90.0f, 52.0f, width - 180.0f, 14.0f));
            g.fillRect (juce::Rectangle<float> (90.0f, height - 66.0f, width - 180.0f, 14.0f));
        }

        auto made = std::make_shared<Picture>();
        imageToFrame (image, made->frame, width);
        return std::shared_ptr<const Picture> (std::move (made));
    }();
    return picture;
}

Overlays::Snapshot Overlays::get() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return current;
}

juce::Point<int> Overlays::getLogoSize() const
{
    const auto snapshot = get();
    return snapshot.logo != nullptr ? juce::Point<int> { snapshot.logo->frame.width, snapshot.logo->frame.height }
                                    : juce::Point<int>();
}

std::shared_ptr<Overlays::Picture> Overlays::loadPicture (const juce::File& file, juce::String& error)
{
    auto picture = std::make_shared<Picture>();

    if (file.hasFileExtension ("svg"))
    {
        // Vector logos are drawn at full quality, up to the largest texture size.
        auto drawable = juce::Drawable::createFromSVGFile (file);
        const auto bounds = drawable != nullptr ? drawable->getDrawableBounds() : juce::Rectangle<float>();

        if (bounds.isEmpty())
        {
            error = "Couldn't read " + file.getFileName();
            return {};
        }

        const auto scale = (float) maxLogoSize / juce::jmax (bounds.getWidth(), bounds.getHeight());
        juce::Image image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (bounds.getWidth() * scale)),
                           juce::jmax (1, juce::roundToInt (bounds.getHeight() * scale)), true);
        {
            juce::Graphics g (image);
            drawable->drawWithin (g, image.getBounds().toFloat(), juce::RectanglePlacement::centred, 1.0f);
        }

        if (! imageToFrame (image, picture->frame, maxLogoSize))
        {
            error = "Couldn't draw " + file.getFileName();
            return {};
        }
    }
    else
    {
        // Same decoders as media pictures: premultiplied BGRA, transparency kept.
        auto frame = MediaSource::decodeImage (file, error);
        if (frame == nullptr)
            return {};

        picture->frame = *frame;
    }

    return picture;
}

bool Overlays::loadLogo (const juce::File& file, juce::String& error)
{
    auto picture = loadPicture (file, error);
    if (picture == nullptr)
        return false;

    logoFile = file;
    const juce::SpinLock::ScopedLockType sl (lock);
    current.logo = std::move (picture);
    current.logoId = nextId++;
    return true;
}

bool Overlays::loadLightImage (const juce::File& file, juce::String& error)
{
    auto picture = loadPicture (file, error);
    if (picture == nullptr)
        return false;

    lightImageFile = file;
    const juce::SpinLock::ScopedLockType sl (lock);
    current.lightImage = std::move (picture);
    current.lightImageId = nextId++;
    return true;
}

void Overlays::clearLightImage()
{
    lightImageFile = juce::File();
    const juce::SpinLock::ScopedLockType sl (lock);
    current.lightImage = builtInLightImage();
    current.lightImageId = nextId++;
}

void Overlays::clearLogo()
{
    logoFile = juce::File();
    const juce::SpinLock::ScopedLockType sl (lock);
    current.logo.reset();
    current.logoId = nextId++;
}

void Overlays::setText (const TextStyle& newStyle)
{
    if (newStyle == style && (current.text != nullptr || style.text.trim().isEmpty()))
        return;

    style = newStyle;
    renderText();
}

juce::Array<juce::StringArray> Overlays::splitCues (const juce::String& text)
{
    juce::StringArray lines;
    lines.addLines (text);

    juce::Array<juce::StringArray> cues;
    juce::StringArray block;
    for (auto& line : lines)
    {
        if (line.trim().isEmpty())
        {
            if (! block.isEmpty())
                cues.add (block);
            block.clear();
        }
        else if (block.size() < maxLines)
        {
            block.add (line);
        }
    }
    if (! block.isEmpty())
        cues.add (block);
    return cues;
}

int Overlays::getNumCues() const
{
    return splitCues (style.text).size();
}

void Overlays::setCue (int newCue)
{
    const auto count = getNumCues();
    newCue = count > 0 ? juce::jlimit (0, count - 1, newCue) : 0;
    if (newCue == cue)
        return;

    cue = newCue;
    renderText();
}

void Overlays::stepCue (int delta)
{
    const auto count = getNumCues();
    if (count > 1)
        setCue (((cue + delta) % count + count) % count);
}

void Overlays::renderText()
{
    const auto cues = splitCues (style.text);
    cue = juce::jlimit (0, juce::jmax (0, cues.size() - 1), cue);
    const auto lines = cues.isEmpty() ? juce::StringArray() : cues[cue];

    std::shared_ptr<Picture> picture;

    if (! lines.isEmpty())
    {
        const juce::Font font (juce::FontOptions (style.font.isNotEmpty() ? style.font : defaultFont(), fontHeight,
                                                  style.bold ? juce::Font::bold : juce::Font::plain));
        const auto lineHeight = fontHeight * 1.2f;
        const auto pad = 48.0f;   // room for the shadow

        float widest = 1.0f;
        for (auto& line : lines)
            widest = juce::jmax (widest, juce::GlyphArrangement::getStringWidth (font, line));
        // A little slack: measured to the pixel, a line can come out a hair wider when laid
        // out, and would wrap onto a line the picture has no room for.
        widest = juce::jmin (std::ceil (widest) + 12.0f, 7800.0f);

        const auto justification = style.align < 0 ? juce::Justification::left
                                 : style.align > 0 ? juce::Justification::right : juce::Justification::horizontallyCentred;

        juce::Path path;
        for (int i = 0; i < lines.size(); ++i)
        {
            juce::GlyphArrangement glyphs;
            glyphs.addJustifiedText (font, lines[i], pad, pad + font.getAscent() + (float) i * lineHeight, widest, justification);
            glyphs.createPath (path);
        }

        juce::Image image (juce::Image::ARGB, juce::roundToInt (widest + pad * 2.0f),
                           juce::roundToInt ((float) lines.size() * lineHeight + pad * 2.0f), true);
        {
            juce::Graphics g (image);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            if (style.shadow)   // keeps light text readable over bright visuals
                juce::DropShadow (juce::Colours::black.withAlpha (0.8f), 28, { 0, 6 }).drawForPath (g, path);

            g.setColour (juce::Colours::white);   // tinted when drawn (its own colour, or the palette's)
            g.fillPath (path);
        }

        picture = std::make_shared<Picture>();
        picture->lineHeight = lineHeight;
        if (! imageToFrame (image, picture->frame, 8192))
            picture.reset();
    }

    const juce::SpinLock::ScopedLockType sl (lock);
    current.text = std::move (picture);
    current.textId = nextId++;
    current.textColour = style.colour;
    current.cue = cue;
    current.numCues = cues.size();
}
