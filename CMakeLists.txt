cmake_minimum_required(VERSION 3.25)

# Release targets: universal macOS binaries (Apple Silicon + Intel) for 10.15+.
# These must be set before project(). Pass -DCMAKE_OSX_ARCHITECTURES=arm64 for a
# faster single-arch local build.
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures to build" FORCE)
endif()
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)
endif()

# Link the MSVC runtime statically so the plugin doesn't need the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ParticleDelay VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#==============================================================================
# JUCE 8.0.13. By default it is fetched (shallow clone of the pinned tag) into the
# build tree. To use a local checkout instead, configure with
#   -DJUCE_PATH=/path/to/JUCE
set(PARTICLEDELAY_JUCE_TAG "8.0.13")
set(JUCE_PATH "" CACHE PATH "Local JUCE ${PARTICLEDELAY_JUCE_TAG} checkout (leave empty to fetch it)")

if(JUCE_PATH)
    if(NOT EXISTS "${JUCE_PATH}/CMakeLists.txt")
        message(FATAL_ERROR "JUCE_PATH='${JUCE_PATH}' is not a JUCE checkout. "
                            "Point it at JUCE ${PARTICLEDELAY_JUCE_TAG} or clear it to fetch JUCE.")
    endif()
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${PARTICLEDELAY_JUCE_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# Copy the built plugins into the user's plug-in folders after each build. Handy
# locally; CI turns it off (-DPARTICLEDELAY_COPY_AFTER_BUILD=OFF).
option(PARTICLEDELAY_COPY_AFTER_BUILD "Install plugins into the system plug-in folders after building" ON)

juce_add_binary_data(ParticleDelayAssets
    SOURCES
        Assets/Fonts/GeistMono-Regular.ttf
        Assets/Fonts/BarlowCondensed-Regular.ttf
        Assets/Fonts/BarlowCondensed-SemiBold.ttf
        # Pre-rendered knob frames; regenerate with Tools/render_knob_filmstrip.cpp.
        Assets/Knobs/KnobFilmstrip.png
        # Lab notebook editor page (WebEditor), served from BinaryData by filename.
        Assets/Web/ui/index.html
        Assets/Web/ui/app.css
        Assets/Web/ui/app.js
        Assets/Web/ui/bridge.js
        Assets/Web/ui/field.js
        Assets/Web/ui/controls.js)

juce_add_plugin(ParticleDelay
    COMPANY_NAME            "Chieng"
    PRODUCT_NAME            "Particle Delay"
    BUNDLE_ID               com.chieng.particledelay
    PLUGIN_MANUFACTURER_CODE Chng     # 4 chars, >=1 uppercase
    PLUGIN_CODE             Ptd1       # 4 chars, >=1 uppercase
    FORMATS                 AU VST3 Standalone  # AU for Logic; VST3 for Cubase/Reaper/Windows; Standalone for quick testing
    VST3_CATEGORIES         "Fx" "Delay"
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        FALSE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    NEEDS_WEBVIEW2          TRUE        # Windows: the editor is a WebView2 page
    COPY_PLUGIN_AFTER_BUILD ${PARTICLEDELAY_COPY_AFTER_BUILD})  # see option above

juce_generate_juce_header(ParticleDelay)

target_sources(ParticleDelay PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ParticleLookAndFeel.cpp
    Source/PresetManager.cpp
    Source/WebEditor.cpp
    Source/DSP/CapturedHit.cpp
    Source/DSP/TransientDetector.cpp
    Source/DSP/ParticleSystem.cpp
    Source/DSP/WetFinisher.cpp)

target_include_directories(ParticleDelay PRIVATE Source)

target_compile_definitions(ParticleDelay PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # NEEDS_WEBVIEW2 only links the loader; this macro switches JUCE to WebView2
    # (resource provider, native functions). Without it Windows gets the legacy IE
    # backend and the web editor does not compile. Any definition enables it, so
    # it is set on Windows only.
    $<$<PLATFORM_ID:Windows>:JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1>)

target_link_libraries(ParticleDelay
    PRIVATE
        ParticleDelayAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

#==============================================================================
# Optional offline DSP test harness (no DAW needed):
#   cmake -B build -G Xcode -DPARTICLEDELAY_BUILD_TESTS=ON
#   cmake --build build --config Release --target ParticleDelayTests
#   ./build/ParticleDelayTests_artefacts/Release/ParticleDelayTests
option(PARTICLEDELAY_BUILD_TESTS "Build the offline DSP test harness" OFF)

if(PARTICLEDELAY_BUILD_TESTS)
    juce_add_console_app(ParticleDelayTests PRODUCT_NAME "ParticleDelayTests")
    juce_generate_juce_header(ParticleDelayTests)

    target_sources(ParticleDelayTests PRIVATE
        Tests/DspTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ParticleLookAndFeel.cpp
        Source/PresetManager.cpp
        Source/DSP/CapturedHit.cpp
        Source/DSP/TransientDetector.cpp
        Source/DSP/ParticleSystem.cpp
        Source/DSP/WetFinisher.cpp)

    target_compile_definitions(ParticleDelayTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        PARTICLEDELAY_ENABLE_TEST_HOOKS=1
        JucePlugin_Name="Particle Delay")

    target_link_libraries(ParticleDelayTests
        PRIVATE
            ParticleDelayAssets
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
