# BA-55 - the plugin (VST3; AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DBA_JUCE_DIR=/path/to/JUCE).
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS VERSION BA_VERSION LIMIT_COUNT 1)
string(STRIP "${BA_VERSION}" BA_VERSION)
project(BA55 VERSION ${BA_VERSION} LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(BA_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
set(BA_FORMATS "" CACHE STRING "the formats (empty: VST3 and Standalone; AU on the Mac, LV2 on Linux)")
option(BA_TOOLS "the panel's picture and the tests (tools/)" OFF)
if(BA_JUCE_DIR)
    add_subdirectory(${BA_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(BA_FORMATS)
    set(FORMATS ${BA_FORMATS})
else()
    set(FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND FORMATS AU)
    elseif(UNIX)
        list(APPEND FORMATS LV2)
    endif()
endif()

juce_add_plugin(BA55
    PRODUCT_NAME "BA-55"
    COMPANY_NAME "swtdr34mz"
    BUNDLE_ID "com.swtdr34mz.ba55"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE Ba55
    FORMATS ${FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    LV2URI "https://github.com/swtdr34mz-afk/BA-55-VST"
    MICROPHONE_PERMISSION_ENABLED FALSE)

set(BA_DATA fonts/Michroma-Regular.ttf fonts/FiraSans-SemiBold.ttf res/swtdr34mz-tag.png)
juce_add_binary_data(BAData SOURCES ${BA_DATA})
set(BA_SOURCES src/PluginProcessor.cpp src/PluginEditor.cpp src/Params.cpp src/Art.cpp src/Toggle.cpp dsp/ba55_core.c)

target_sources(BA55 PRIVATE ${BA_SOURCES})
target_include_directories(BA55 PRIVATE dsp src)
target_compile_definitions(BA55 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)
target_link_libraries(BA55
    PRIVATE
        BAData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# the panel as a picture and the plugin's tests, without a DAW (no ALSA, no JACK: a bare build machine)
if(BA_TOOLS)
    set(BA_TOOL_DEFS
        JucePlugin_Name="BA-55" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0
        JUCE_MODAL_LOOPS_PERMITTED=0)
    juce_add_binary_data(BAToolData SOURCES ${BA_DATA})
    foreach(t ba_render ba_ui_test)
        juce_add_console_app(${t} PRODUCT_NAME "${t}")
        target_sources(${t} PRIVATE tools/${t}.cpp ${BA_SOURCES})
        target_include_directories(${t} PRIVATE dsp src)
        target_compile_definitions(${t} PRIVATE ${BA_TOOL_DEFS})
        target_link_libraries(${t} PRIVATE BAToolData juce::juce_audio_utils juce::juce_recommended_config_flags)
    endforeach()
endif()
