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
    HARDENED_RUNTIME_ENABLED TRUE
    HARDENED_RUNTIME_OPTIONS com.apple.security.device.audio-input)

target_sources(Lumen PRIVATE
    Source/AudioAnalyzer.cpp
    Source/MidiLearn.cpp
    Source/OscController.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/VisualizerComponent.cpp
    Source/MediaSource.cpp
    Source/ModelLoader.cpp)

# Video and image decoding: AVFoundation/ImageIO on macOS, JUCE's image loader elsewhere.
# FilePromises_mac.mm receives originals dragged from apps like Photos.
# 3D models: OBJ/STL/glTF everywhere (ModelLoader.cpp, cgltf), USD/USDZ via ModelIO on macOS.
if(APPLE)
    target_sources(Lumen PRIVATE Source/MediaDecoders_mac.mm Source/FilePromises_mac.mm Source/ModelLoader_mac.mm)
    set_source_files_properties(Source/MediaDecoders_mac.mm Source/FilePromises_mac.mm Source/ModelLoader_mac.mm
                                PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(Lumen PRIVATE
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo"
        "-framework ImageIO" "-framework ModelIO")
else()
    target_sources(Lumen PRIVATE Source/MediaDecoders_stub.cpp)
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
    ${JUCE_MODULES_DIR}/juce_gui_extra/native/javascript/index.js
    ${JUCE_MODULES_DIR}/juce_gui_extra/native/javascript/check_native_interop.js)

target_compile_definitions(Lumen PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Lumen
    PRIVATE
        LumenWebUI
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
        juce::juce_osc
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
