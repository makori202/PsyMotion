cmake_minimum_required(VERSION 3.22)
project(PsyMotion VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local copy if JUCE_DIR is given, otherwise download it (GitHub Actions does this).
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.12
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(PM_FX_FORMATS VST3 AU)
else()
    set(PM_FX_FORMATS VST3)
endif()
if(DEFINED PM_FORMATS_OVERRIDE)
    set(PM_FX_FORMATS ${PM_FORMATS_OVERRIDE})
endif()

function(psymotion_target TARGET NAME CODE IS_MIDI FORMATS)
    if(IS_MIDI)
        set(SYNTH TRUE)
        set(MIDI_IN TRUE)
        set(MIDI_OUT TRUE)
        set(CATS "Instrument")
    else()
        set(SYNTH FALSE)
        set(MIDI_IN FALSE)
        set(MIDI_OUT FALSE)
        set(CATS "Fx")
    endif()
    juce_add_plugin(${TARGET}
        COMPANY_NAME "SHAMAN APE"
        BUNDLE_ID "com.shamanape.${TARGET}"
        PLUGIN_MANUFACTURER_CODE Shap
        PLUGIN_CODE ${CODE}
        FORMATS ${FORMATS}
        PRODUCT_NAME "${NAME}"
        IS_SYNTH ${SYNTH}
        NEEDS_MIDI_INPUT ${MIDI_IN}
        NEEDS_MIDI_OUTPUT ${MIDI_OUT}
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES ${CATS})
    target_sources(${TARGET} PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_include_directories(${TARGET} PRIVATE core Source)
    target_compile_definitions(${TARGET} PUBLIC
        PSYMOTION_MIDI=$<IF:$<BOOL:${IS_MIDI}>,1,0>
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    if(PM_LOCAL_LINUX)
        # local compile check on a headless Linux box without ALSA/X extension headers
        target_compile_definitions(${TARGET} PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
            JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0)
    endif()
    target_link_libraries(${TARGET}
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endfunction()

psymotion_target(PsyMotion "PsyMotion" Psmo FALSE "${PM_FX_FORMATS}")
psymotion_target(PsyMotionMidi "PsyMotion MIDI" Psmm TRUE "VST3")

# Optional: unit tests for the core (no JUCE needed)
option(PM_BUILD_TESTS "Build core unit tests" OFF)
if(PM_BUILD_TESTS)
    add_executable(pm_tests tests/test_core.cpp)
    target_include_directories(pm_tests PRIVATE core)
endif()

# Optional: integration harness (runs the real processor + editor headless). Local checks only.
option(PM_BUILD_HARNESS "Build the headless plugin harness" OFF)
if(PM_BUILD_HARNESS)
    foreach(T PsyMotion PsyMotionMidi)
        add_executable(${T}_harness tests/harness.cpp)
        target_include_directories(${T}_harness PRIVATE core Source $<TARGET_PROPERTY:${T},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${T}_harness PRIVATE $<TARGET_PROPERTY:${T},COMPILE_DEFINITIONS>)
        target_link_libraries(${T}_harness PRIVATE ${T})
    endforeach()
endif()
