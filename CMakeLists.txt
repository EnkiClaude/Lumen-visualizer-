cmake_minimum_required(VERSION 3.22)

# macOS: build universal binaries (Apple Silicon + Intel) for macOS 11 and later.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")

project(Lumen VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if present (./JUCE), otherwise download it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Lumen
    PRODUCT_NAME "Lumen"
    COMPANY_NAME "Lumen Audio"
    BUNDLE_ID "com.lumenaudio.lumen"
    PLUGIN_MANUFACTURER_CODE Lmna
    PLUGIN_CODE Lumn
    FORMATS VST3 AU Standalone          # AU is skipped automatically on non-Apple platforms
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE               # for MIDI CC control
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    NEEDS_WEB_BROWSER TRUE              # the controls are a web page (JUCE 8 WebBrowserComponent)
    COPY_PLUGIN_AFTER_BUILD TRUE        # installs to ~/Library/Audio/Plug-Ins on macOS
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Lumen listens to audio input to drive its visuals."
    CAMERA_PERMISSION_ENABLED TRUE
    CAMERA_PERMISSION_TEXT "Lumen can show your camera in its visuals."
    HARDENED_RUNTIME_ENABLED TRUE
    HARDENED_RUNTIME_OPTIONS com.apple.security.device.audio-input com.apple.security.device.camera)

target_sources(Lumen PRIVATE
    Source/AudioAnalyzer.cpp
    Source/MidiLearn.cpp
    Source/OscController.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/VisualizerComponent.cpp
    Source/MediaSource.cpp
    Source/ModelLoader.cpp
    Source/MediaCache.cpp
    Source/PresetManager.cpp
    Source/Crossfader.cpp
    Source/Launcher.cpp
    Source/Macros.cpp
    Source/IsfShader.cpp
    Source/CustomShaders.cpp
    Source/ShaderRenderer.cpp
    Source/Gamepad.cpp
    Source/ProjectionMap.cpp
    Source/CueSender.cpp
    Source/VideoRecorder.cpp
    Source/Overlays.cpp
    Source/Modulators.cpp
    Source/ParticleSystem.cpp
    Source/Cymatics.cpp
    Source/CymaticsRenderer.cpp
    Source/CellCulture.cpp)

# Video and image decoding: AVFoundation/ImageIO on macOS, JUCE's image loader elsewhere.
# FilePromises_mac.mm receives originals dragged from apps like Photos.
# 3D models: OBJ/STL/glTF everywhere (ModelLoader.cpp, cgltf), USD/USDZ via ModelIO on macOS.
# Recording: AVAssetWriter on macOS (VideoRecorder_mac.mm); unavailable elsewhere.
if(APPLE)
    set(LUMEN_MAC_SOURCES Source/MediaDecoders_mac.mm Source/FilePromises_mac.mm Source/ModelLoader_mac.mm
                          Source/VideoRecorder_mac.mm Source/Gamepad_mac.mm Source/Camera_mac.mm)
    target_sources(Lumen PRIVATE ${LUMEN_MAC_SOURCES})
    set_source_files_properties(${LUMEN_MAC_SOURCES} PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(Lumen PRIVATE
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo"
        "-framework ImageIO" "-framework ModelIO" "-framework GameController")
else()
    target_sources(Lumen PRIVATE Source/MediaDecoders_stub.cpp Source/VideoRecorder_stub.cpp Source/Gamepad_stub.cpp
                                 Source/Camera_stub.cpp)

    # For checking the recording pipeline off macOS: saves the audio and some frames instead.
    option(LUMEN_TEST_RECORDER "Use the test recorder (WAV + PNG frames) on non-Apple platforms" OFF)
    if(LUMEN_TEST_RECORDER)
        set_source_files_properties(Source/VideoRecorder_stub.cpp PROPERTIES COMPILE_DEFINITIONS LUMEN_TEST_RECORDER=1)
    endif()
endif()

# Syphon video output (macOS): Syphon's source is downloaded and compiled into the plugin.
# Its Objective-C classes are renamed (Lumen...) so they can't clash with another copy of
# Syphon in the same app. build-mac.command retries with -DLUMEN_SYPHON=OFF if this fails.
option(LUMEN_SYPHON "Publish the visuals over Syphon (macOS)" ON)

if(APPLE AND LUMEN_SYPHON)
    enable_language(OBJC)
    include(FetchContent)
    FetchContent_Declare(syphon
        GIT_REPOSITORY https://github.com/Syphon/Syphon-Framework.git
        GIT_TAG f4761677a45b8034a3c2069ec0f3d2553da81fba)
    FetchContent_MakeAvailable(syphon)

    # Syphon's headers include each other as <Syphon/...>.
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/syphon-include")
    file(CREATE_LINK "${syphon_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/syphon-include/Syphon" SYMBOLIC)

    file(GLOB LUMEN_SYPHON_SOURCES "${syphon_SOURCE_DIR}/*.m" "${syphon_SOURCE_DIR}/*.c")
    add_library(LumenSyphon STATIC ${LUMEN_SYPHON_SOURCES})
    target_include_directories(LumenSyphon PUBLIC "${CMAKE_BINARY_DIR}/syphon-include" "${syphon_SOURCE_DIR}")
    target_compile_options(LumenSyphon PRIVATE
        -w
        "$<$<COMPILE_LANGUAGE:OBJC>:-fobjc-arc>"
        -include "${syphon_SOURCE_DIR}/Syphon_Prefix.pch")
    target_compile_definitions(LumenSyphon PUBLIC
        SYPHON_CORE_SHARE
        GL_SILENCE_DEPRECATION
        SyphonCFMessageReceiver=LumenSyphonCFMessageReceiver
        SyphonCFMessageSender=LumenSyphonCFMessageSender
        SyphonClient=LumenSyphonClient
        SyphonClientBase=LumenSyphonClientBase
        SyphonClientConnectionManager=LumenSyphonClientConnectionManager
        SyphonGLShader=LumenSyphonGLShader
        SyphonGLVertices=LumenSyphonGLVertices
        SyphonIOSurfaceImageCore=LumenSyphonIOSurfaceImageCore
        SyphonIOSurfaceImageLegacy=LumenSyphonIOSurfaceImageLegacy
        SyphonImage=LumenSyphonImage
        SyphonImageBase=LumenSyphonImageBase
        SyphonMessageQueue=LumenSyphonMessageQueue
        SyphonMessageReceiver=LumenSyphonMessageReceiver
        SyphonMessageSender=LumenSyphonMessageSender
        SyphonMetalClient=LumenSyphonMetalClient
        SyphonMetalServer=LumenSyphonMetalServer
        SyphonOpenGLClient=LumenSyphonOpenGLClient
        SyphonOpenGLImage=LumenSyphonOpenGLImage
        SyphonOpenGLServer=LumenSyphonOpenGLServer
        SyphonServer=LumenSyphonServer
        SyphonServerBase=LumenSyphonServerBase
        SyphonServerConnectionManager=LumenSyphonServerConnectionManager
        SyphonServerDirectory=LumenSyphonServerDirectory
        SyphonServerGLShader=LumenSyphonServerGLShader
        SyphonServerGLVertices=LumenSyphonServerGLVertices
        SyphonServerRendererCoreGL=LumenSyphonServerRendererCoreGL
        SyphonServerRendererGL=LumenSyphonServerRendererGL
        SyphonServerRendererLegacyGL=LumenSyphonServerRendererLegacyGL
        SyphonServerRendererMetal=LumenSyphonServerRendererMetal
        SyphonFrameReceiving=LumenSyphonFrameReceiving
        SyphonInfoReceiving=LumenSyphonInfoReceiving)
    target_link_libraries(LumenSyphon PUBLIC
        "-framework Cocoa" "-framework OpenGL" "-framework IOSurface" "-framework Metal" "-framework QuartzCore")

    target_sources(Lumen PRIVATE Source/SyphonOutput_mac.mm)
    set_source_files_properties(Source/SyphonOutput_mac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(Lumen PRIVATE LumenSyphon)
    target_compile_definitions(Lumen PRIVATE LUMEN_SYPHON=1)
endif()

# The web interface (Source/WebUI) plus JUCE's JavaScript bridge, embedded into the plugin.
juce_add_binary_data(LumenWebUI SOURCES
    Source/WebUI/index.html
    Source/WebUI/style.css
    Source/WebUI/app.js
    Source/WebUI/scene-0.jpg            # scene previews for the card deck
    Source/WebUI/scene-1.jpg
    Source/WebUI/scene-2.jpg
    Source/WebUI/scene-3.jpg
    Source/WebUI/scene-4.jpg
    Source/WebUI/scene-5.jpg
    Source/WebUI/scene-6.jpg
    Source/WebUI/scene-7.jpg
    Source/WebUI/scene-8.jpg
    Source/WebUI/scene-9.jpg
    Source/WebUI/scene-10.jpg
    Source/WebUI/scene-11.jpg
    Source/WebUI/scene-12.jpg
    Source/WebUI/scene-13.jpg
    Source/WebUI/scene-14.jpg
    Source/WebUI/scene-15.jpg
    ${JUCE_MODULES_DIR}/juce_gui_extra/native/javascript/index.js
    ${JUCE_MODULES_DIR}/juce_gui_extra/native/javascript/check_native_interop.js)

# The built-in custom shaders (ISF), listed first in the Shaders card.
juce_add_binary_data(LumenShaders HEADER_NAME LumenShaders.h NAMESPACE LumenShaders SOURCES
    "Source/Shaders/Chroma Bloom.fs"
    "Source/Shaders/Crystal Caverns.fs"
    "Source/Shaders/Echo Feedback.fs"
    "Source/Shaders/Liquid Glass.fs"
    "Source/Shaders/Pixel Drift.fs"
    "Source/Shaders/Spectrum Halo.fs"
    "Source/Shaders/Voronoi Pulse.fs")

target_compile_definitions(Lumen PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Lumen
    PRIVATE
        LumenWebUI
        LumenShaders
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
        juce::juce_osc
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
