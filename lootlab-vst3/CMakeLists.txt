cmake_minimum_required(VERSION 3.22)

project(LOOT_LAB VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

# Use a local JUCE checkout if JUCE_DIR is given, otherwise download JUCE 8.0.4.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(LootLab
    COMPANY_NAME "Loot Lab Audio"
    BUNDLE_ID "com.lootlab.lootlab"
    PLUGIN_MANUFACTURER_CODE Ltlb
    PLUGIN_CODE Llb1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Loot Lab"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion Dynamics)

juce_add_binary_data(LootLabData SOURCES
    Resources/fonts/Rajdhani-Bold.ttf
    Resources/fonts/Rajdhani-SemiBold.ttf)

target_sources(LootLab PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/LabLookAndFeel.cpp
    Source/LabComponents.cpp)

target_compile_definitions(LootLab PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(LootLab
    PRIVATE
        LootLabData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
