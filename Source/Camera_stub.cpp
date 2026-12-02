// Non-Apple platforms: no camera capture. For testing the camera path, a moving test pattern
// stands in for one.

#include "MediaSource.h"

namespace
{
    class TestPatternCamera final : public VideoDecoder
    {
    public:
        bool readNewFrame (MediaFrame& frame) override
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (now - lastFrame < 33.0)
                return false;
            lastFrame = now;

            constexpr int width = 640, height = 360;
            frame.width = width;
            frame.height = height;
            frame.quarterTurns = 0;
            frame.pixels.resize ((size_t) (width * height * 4));

            const auto t = (float) (now * 0.001);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    auto* p = frame.pixels.data() + (size_t) ((y * width + x) * 4);
                    const auto bar = ((x + (int) (t * 120.0f)) / 80) % 2;
                    const auto circle = juce::square ((float) x - 320.0f - 150.0f * std::sin (t)) + juce::square ((float) y - 180.0f) < 3600.0f;
                    p[0] = (juce::uint8) (circle ? 40 : bar ? 220 : 60);
                    p[1] = (juce::uint8) (circle ? 220 : (y * 255) / height);
                    p[2] = (juce::uint8) (circle ? 250 : bar ? 40 : 160);
                    p[3] = 255;
                }
            return true;
        }

        void setRate (float) override {}

    private:
        double lastFrame = 0.0;
    };
}

std::vector<CameraInfo> listCameras()
{
    return { { "test", "Test pattern (no cameras on this system)" } };
}

std::unique_ptr<VideoDecoder> openCamera (const juce::String& id, juce::String& error)
{
    if (id != "test")
    {
        error = "That camera isn't connected";
        return nullptr;
    }
    return std::make_unique<TestPatternCamera>();
}
