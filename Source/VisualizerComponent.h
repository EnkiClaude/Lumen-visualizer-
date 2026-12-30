#pragma once

#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"
#include "ShaderRenderer.h"
#include "ProjectionMap.h"
#include "ParticleSystem.h"
#include "CymaticsRenderer.h"
#include "CellCulture.h"
#include "SyphonOutput.h"
#include "FlashSafety.h"

// GLSL renderer driven by the processor's modulated visual parameters.
//
// Each frame is drawn in two passes, MilkDrop-style:
//   1. Scene pass, into an offscreen buffer: draw the current scene, then blend in the
//      previous frame, slightly zoomed/rotated and faded ("echo" trails).
//   2. Present pass: draw that buffer to the screen with vignette and flash.
// Scene and palette changes crossfade over the Transition time. A loaded 3D model is drawn
// first, into its own buffer, and then treated like any other media picture.
//
// Several can exist at once (e.g. the editor view and a pop-out window).
class VisualizerComponent : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::OpenGLRenderer,
                            private juce::Timer
{
public:
    // A stage view (the pop-out window) shows only the visuals: no names, messages, hints
    // or recording badge, and the mouse pointer hides when it stops moving. It also takes
    // over Syphon and recording from the editor's view while it's open.
    VisualizerComponent (LumenProcessor&, bool stageView = false);
    ~VisualizerComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    // Drop an image or video onto the visuals to load it.
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

    std::function<void()> onDoubleClick;
    std::function<void()> onToggleFullScreen;
    std::function<void()> onExitFullScreen;   // Esc

private:
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void timerCallback() override;

    void updateTransitions (float dt);
    struct Target { juce::uint32 framebuffer = 0, texture = 0; };
    void ensureTargets (int width, int height);
    void resizeTarget (Target&, int width, int height, int oldWidth, int oldHeight, float clearAlpha);
    void ensureMediaTargets (int width, int height);
    void ensureTarget (Target&, juce::Point<int>& size, int width, int height);
    void releaseTarget (Target&, juce::Point<int>& size);
    void releaseMediaTargets();
    void releaseTargets();
    void drawQuad();
    void updateMediaTexture();
    void uploadModel (const ModelMesh&);
    void releaseModelTextures();
    void ensureModelTarget (int width, int height);
    void releaseModelTarget();
    void renderModel (int width, int height, const std::array<float, Params::numVisuals>& visuals, float dt);
    std::array<float, Palettes::numStops * 3> paletteStopsFlat() const;
    void showMessage (const juce::String&);
    void setShaderError (const juce::String&);   // any thread
    bool claimOutput();
    void ensureOutputTarget (int width, int height);
    void releaseOutputTarget();
    void captureFrame (int width, int height);
    void drawOverlays (int width, int height, float dt);
    void updateBarDetection (const MediaFrame&, juce::uint32 loadCount);
    void releaseReadback();

    // The stage's picture in the preview (see StageMirror)
    void sendToMirror (int width, int height);   // stage
    bool showMirror();                           // preview: false if the stage isn't sending
    void releaseMirror();
    Target mirrorTarget;
    juce::Point<int> mirrorSize;
    std::array<juce::uint32, 3> mirrorBuffers {};
    std::array<bool, 3> mirrorPending {};
    int mirrorIndex = 0;
    juce::uint32 mirrorSeen = 0;

    LumenProcessor& processor;
    juce::OpenGLContext context;

    std::unique_ptr<juce::OpenGLShaderProgram> sceneShader, presentShader, modelShader, overlayShader, mapShader, handleShader;
    std::unique_ptr<juce::OpenGLShaderProgram> mediaShader, compositeShader;   // the media channel
    std::unique_ptr<juce::OpenGLShaderProgram> layerMixShader;                 // layer B into A
    std::unique_ptr<juce::OpenGLShaderProgram> transitionShader;               // launch transitions
    ShaderRenderer shaderRenderer;                                             // custom shaders (ISF)

    ParticleSystem particles;   // the Particle Fluid scene (render thread)
    CymaticsRenderer cymaticsRenderer;   // the Cymatics scene (render thread)
    CellCulture cellCulture;             // the Cell Culture scene (render thread)
    int cellResets = 0;                  // New Culture presses seen
    bool cellNewCultureHeld = false;
    double cellLastOnset = 0.0;
    juce::uint32 renderCymatics (int width, int height, const std::array<float, Params::numVisuals>& visuals);

    juce::CriticalSection shaderErrorLock;
    juce::String shaderError;   // compile errors, shown over the visuals

    // Logo and text overlays (render thread)
    juce::uint32 logoTexture = 0, textTexture = 0, logoTextureId = 0, textTextureId = 0;
    juce::uint32 cymImageTexture = 0, cymImageTextureId = 0;   // the Cymatics Custom Image light
    float cymImageAspect = 1.0f;
    float logoFade = 0.0f, textFade = 0.0f;
    juce::uint32 previousTextTexture = 0;   // the cue before, fading out
    std::shared_ptr<const Overlays::Picture> shownTextPicture, previousTextPicture;
    int shownTextCue = -1;
    float cueFade = 1.0f, glitchSeed = 0.0f;
    juce::Random overlayRandom;
    juce::uint32 vao = 0, vbo = 0;

    // Ping-pong offscreen buffers for the feedback trails
    std::array<Target, 2> targets;
    int targetWidth = 0, targetHeight = 0, currentTarget = 0;

    // The media channel: its own ping-pong buffers (for its trails), and the two channels combined
    std::array<Target, 2> mediaTargets;
    Target compositeTarget;
    int mediaTargetWidth = 0, mediaTargetHeight = 0, currentMediaTarget = 0;

    // Media texture (render thread)
    juce::uint32 mediaTexture = 0;
    juce::uint64 mediaFrameId = 0;
    int mediaWidth = 0, mediaHeight = 0, mediaFileTurns = 0;

    // Layer B (render thread): its texture, and A and B mixed together
    juce::uint32 layerBTexture = 0;
    juce::uint64 layerBFrameId = 0;
    int layerBWidth = 0, layerBHeight = 0, layerBTurns = 0;
    juce::uint32 layerMixFramebuffer = 0, layerMixTexture = 0;
    int layerMixWidth = 0, layerMixHeight = 0;
    void updateLayerBTexture();

    // Black bars baked into the media: the picture's area, in 0..1 of the frame (render thread)
    juce::Rectangle<float> mediaContent { 0.0f, 0.0f, 1.0f, 1.0f };
    juce::Rectangle<int> contentPixels;
    juce::Point<int> barsFrameSize;
    juce::uint32 barsLoadCount = 0;
    int framesUntilBarCheck = 0;

    // 3D model: mesh buffers and a colour + depth target it's drawn into (render thread)
    juce::uint32 modelVao = 0, modelVbo = 0, modelIbo = 0, modelDepth = 0;
    juce::int32 modelIndexCount = 0;
    std::vector<juce::uint32> modelTextures;
    std::vector<ModelMesh::Part> modelParts;
    Target modelTarget;
    int modelTargetWidth = 0, modelTargetHeight = 0;
    float modelAngle = 0.0f;

    // Syphon and recording: the final picture, drawn into a texture while an app is
    // receiving or a recording is running
    SyphonOutput syphon;
    Target outputTarget;
    int outputWidth = 0, outputHeight = 0;
    // Perform pads and blackout (see renderOpenGL)
    FlashLimiter flashLimiter;           // Limit flashing
    float punchLevel = 0.0f, flashLevel = 0.0f, blackoutLevel = 0.0f, strobeDark = 0.0f;
    juce::uint32 lastFinalTexture = 0;   // the last finished picture, held by Freeze
    juce::uint32 lastFinalFramebuffer = 0;
    juce::Point<int> lastFinalSize;

    // Launch transitions (see Launcher): the picture shown last, kept as the launch goes, and
    // the mix of it and the new look
    juce::uint32 shownFramebuffer = 0;
    juce::Point<int> shownSize;
    Target snapshotTarget, transitionTarget;
    juce::Point<int> snapshotSize, transitionTargetSize;
    int seenLaunchId = 0, launchStyle = 1;
    bool launchRunning = false;
    double launchStart = 0.0;
    float launchSeconds = 0.5f;
    juce::Point<float> launchSeed;
    // Auto resolution (see beginGpuTiming)
    void beginGpuTiming();
    void endGpuTiming (double targetFps, double now);
    std::array<juce::uint32, 3> gpuQueries {};
    std::array<bool, 3> gpuQueryPending {};
    int gpuQueryIndex = 0;
    bool gpuQueryActive = false, gpuTimingWorks = true;
    float gpuMs = 0.0f, autoScale = 0.75f;
    float autoDetail = 1.0f;             // how much of a simulation Auto runs (Cell Culture, Particle Fluid)
    bool showsCells = false, showsParticles = false;
    double lastAutoAdjust = 0.0;
    double nextFrameDue = 0.0;           // under a frame rate limit
    bool lastFrameKept = false;          // the last frame is in outputTarget (see showLastFrame)
    juce::Point<int> lastViewSize;
    void blitOutputToScreen (int viewWidth, int viewHeight, juce::uint32 screenFramebuffer);
    void blitToScreen (juce::uint32 source, int width, int height, int viewWidth, int viewHeight, juce::uint32 screenFramebuffer);
    void presentOutput (int viewWidth, int viewHeight, juce::uint32 screenFramebuffer);

    // Projection mapping on the stage (corners live in the processor)
    bool isEditingMap() const;
    void moveMapHandle (int surface, int handle, juce::Point<float> position);   // in this component's coordinates
    juce::Point<float> dragOffset, lastDragPosition;
    int dragHandle = -1, dragSurface = -1;   // a handle, or -1 with a surface: the whole surface

    // The mapped shape's mesh (stage window, GL thread)
    juce::uint32 meshVao = 0, meshVbo = 0, meshIbo = 0;
    int meshIndexCount = 0, meshVersion = -1;
    juce::Point<int> meshSize;
    std::vector<float> meshHandles, meshHandleStyles;   // screen pixels (x y pairs), and how each is drawn
    struct MeshPart
    {
        int first = 0, count = 0;
        bool visible = true, mask = false;
        std::array<float, 4> soft {};   // left, right, bottom, top
        float softCurve = 1.0f;
    };
    std::vector<MeshPart> meshParts;   // each surface's stretch of indices
    int meshSelected = 0;
    bool showLastFrame();
    const bool stageView;
    double lastMouseMove = 0.0;
    bool cursorHidden = false;

    // Frame rate readout (render thread)
    int framesCounted = 0;
    double fpsWindowStart = 0.0;

    // Recording reads frames back through a ring of pixel buffers, so the GPU never has
    // to stop and wait: each frame is collected two frames after it was asked for.
    static constexpr int numReadbacks = 3;
    std::array<juce::uint32, numReadbacks> readbackBuffers {};
    std::array<double, numReadbacks> readbackTimes {};
    std::array<bool, numReadbacks> readbackPending {};
    int readbackIndex = 0, readbackWidth = 0, readbackHeight = 0;

    std::atomic<int> logicalWidth { 1 }, logicalHeight { 1 };

    // Render-thread state
    double lastFrameTime = 0.0;
    float time = 0.0f, angle = 0.0f, hueDrift = 0.0f, mediaAngle = 0.0f;

    // MilkDrop-style motion and finishing (render thread)
    float warpTime = 0.0f;
    double realTime = 0.0;
    int transitionStyle = 0;
    juce::Point<float> transitionSeed;
    int sharedTransitionStyle = 0;           // from the shared clock: this scene change's pattern
    juce::Point<float> sharedTransitionSeed;
    std::array<float, 4> hueOffsets { 3.1f, 1.7f, 4.3f, 2.9f };
    int sceneFrom = -1, sceneTo = -1, paletteTo = -1;
    float sceneMix = 1.0f, paletteMix = 1.0f;
    std::array<juce::Vector3D<float>, 6> paletteFromStops, paletteShown;

    // Name overlay, shown briefly when the scene or palette changes (message thread)
    int shownScene = -1, shownPalette = -1;
    juce::String overlayText;
    double overlayStart = 0.0;
    bool draggingFile = false;
    int shownRecordSeconds = -1;
    bool showingPaused = false, shownStageOpen = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualizerComponent)
};
