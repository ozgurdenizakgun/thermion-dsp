cmake_minimum_required(VERSION 3.22)

# Must be set before project(); both are ignored on other platforms. For a universal binary:
#   -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target architectures")

# Windows: link the C++ runtime statically, so that users need no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(thermion-dsp VERSION 0.1.0 LANGUAGES C CXX)

option(THERMION_BUILD_PLUGIN "Build the VST3 / AU / Standalone targets (downloads JUCE on first configure)" ON)
option(THERMION_BUILD_TESTS  "Build the offline DSP tests (no external dependencies)" ON)
option(THERMION_INSTALL_PLUGIN "Copy the plug-ins to the user's plug-in folders after building" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

get_property(thermion_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

if(NOT thermion_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- DSP core: header-only, standard library only -------------------------------------------------
# Do not add -ffast-math: the NaN / Inf guards rely on IEEE semantics.
add_library(thermion_dsp INTERFACE)
target_include_directories(thermion_dsp INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(thermion_dsp INTERFACE cxx_std_17)

# ---- Plug-in --------------------------------------------------------------------------------------
if(THERMION_BUILD_PLUGIN)
    include(FetchContent)

    # Newest JUCE 8 release at the time of writing. A local checkout can be used without any
    # download via -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.18-security
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE)
    FetchContent_MakeAvailable(JUCE)

    set(thermion_formats VST3 Standalone)

    if(APPLE)
        list(APPEND thermion_formats AU)
    endif()

    juce_add_plugin(Thermion
        PRODUCT_NAME                "Thermion"
        COMPANY_NAME                "Ozgurdenizakgun"
        BUNDLE_ID                   com.ozgurdenizakgun.thermion
        PLUGIN_MANUFACTURER_CODE    Ozda
        PLUGIN_CODE                 Thrm
        FORMATS                     ${thermion_formats}
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES             Fx Distortion
        AU_MAIN_TYPE                kAudioUnitType_Effect
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT  "The standalone version processes live audio input."
        COPY_PLUGIN_AFTER_BUILD     ${THERMION_INSTALL_PLUGIN})

    target_sources(Thermion PRIVATE
        src/PluginProcessor.cpp
        src/PluginProcessor.h
        src/PluginEditor.cpp
        src/PluginEditor.h
        src/Parameters.h
        src/Presets.h
        src/gui/AnalogLookAndFeel.cpp
        src/gui/AnalogLookAndFeel.h
        src/gui/ResponseDisplay.cpp
        src/gui/ResponseDisplay.h)

    target_compile_definitions(Thermion PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(Thermion
        PRIVATE
            thermion_dsp
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()

# ---- Offline tests --------------------------------------------------------------------------------
if(THERMION_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
