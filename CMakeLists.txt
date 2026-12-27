cmake_minimum_required(VERSION 3.22)

project(VTTComp VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus /MP)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(VTT_BUILD_PLUGIN "Build JUCE VST3 and Standalone plugin" ON)
option(VTT_BUILD_TESTS "Build automated DSP and UI test executables" ON)

# ==============================================================================
# Pure C++20 DSP Core Library (no JUCE dependency; Clean v1 isolated for VOX)
# ==============================================================================
add_library(vtt_comp_dsp STATIC
    src/dsp/CleanV1.cpp
    src/dsp/CleanV1.h
    src/dsp/ColorStage.cpp
    src/dsp/ColorStage.h
    src/dsp/DetectorFilters.h
    src/dsp/FetCompressor.cpp
    src/dsp/FetCompressor.h
    src/dsp/OptoCompressor.cpp
    src/dsp/OptoCompressor.h
    src/dsp/VttCompEngine.cpp
    src/dsp/VttCompEngine.h
)

target_include_directories(vtt_comp_dsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ==============================================================================
# JUCE 8.0.8 (pinned version via FetchContent)
# ==============================================================================
if(VTT_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.8
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(VTTComp
        COMPANY_NAME "VTT Audio"
        COMPANY_COPYRIGHT "Copyright (c) 2026 VTT Audio"
        BUNDLE_ID "com.vttaudio.vttcomp"
        PLUGIN_MANUFACTURER_CODE Vtta
        PLUGIN_CODE Vcmp
        FORMATS VST3 Standalone
        PRODUCT_NAME "VTT COMP"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES "Fx" "Dynamics"
    )

    target_sources(VTTComp PRIVATE
        src/plugin/Parameters.h
        src/plugin/Presets.h
        src/plugin/Telemetry.h
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginProcessor.h
        src/plugin/PluginEditor.cpp
        src/plugin/PluginEditor.h
        src/ui/VttLookAndFeel.h
        src/ui/TransferCurveComponent.cpp
        src/ui/TransferCurveComponent.h
        src/ui/HistoryGraphComponent.cpp
        src/ui/HistoryGraphComponent.h
        src/ui/MetersComponent.h
        src/ui/RotaryKnob.h
    )

    target_compile_definitions(VTTComp PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
    )

    target_link_libraries(VTTComp PRIVATE
        vtt_comp_dsp
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    )
endif()

# ==============================================================================
# Automated Tests & Measurement Bench
# ==============================================================================
if(VTT_BUILD_TESTS)
    enable_testing()

    add_executable(vtt_dsp_tests
        tests/CleanV1Tests.cpp
        tests/EngineValidationTests.cpp
        tests/MeasurementBench.cpp
        tests/TestMain.cpp
    )
    target_link_libraries(vtt_dsp_tests PRIVATE vtt_comp_dsp)
    add_test(NAME vtt_dsp_tests COMMAND vtt_dsp_tests --output-dir ${CMAKE_CURRENT_SOURCE_DIR}/measurements)

    if(VTT_BUILD_PLUGIN)
        juce_add_console_app(vtt_plugin_tests
            PRODUCT_NAME "VTTCompPluginTests"
        )
        target_sources(vtt_plugin_tests PRIVATE
            tests/PluginAndUiTests.cpp
            src/plugin/Parameters.h
            src/plugin/Presets.h
            src/plugin/Telemetry.h
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginProcessor.h
            src/plugin/PluginEditor.cpp
            src/plugin/PluginEditor.h
            src/ui/VttLookAndFeel.h
            src/ui/TransferCurveComponent.cpp
            src/ui/TransferCurveComponent.h
            src/ui/HistoryGraphComponent.cpp
            src/ui/HistoryGraphComponent.h
            src/ui/MetersComponent.h
            src/ui/RotaryKnob.h
        )
        target_compile_definitions(vtt_plugin_tests PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JucePlugin_Name="VTT COMP"
            JucePlugin_Manufacturer="VTT Audio"
            JucePlugin_ManufacturerCode=0x56747461
            JucePlugin_PluginCode=0x56636d70
            JucePlugin_IsSynth=0
            JucePlugin_WantsMidiInput=0
            JucePlugin_ProducesMidiOutput=0
            JucePlugin_IsMidiEffect=0
            JucePlugin_EditorRequiresKeyboardFocus=1
            JucePlugin_VersionString="1.0.0"
        )
        target_link_libraries(vtt_plugin_tests PRIVATE
            vtt_comp_dsp
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_gui_extra
        )
        add_test(NAME vtt_plugin_tests COMMAND vtt_plugin_tests --screenshots-dir ${CMAKE_CURRENT_SOURCE_DIR}/screenshots --output-dir ${CMAKE_CURRENT_SOURCE_DIR}/measurements)
    endif()
endif()
