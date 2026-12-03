cmake_minimum_required(VERSION 3.22)
project(DVIANCE_EQ VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(DEQ_JUCE_TAG "8.0.4" CACHE STRING "JUCE version")
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${DEQ_JUCE_TAG}
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(DvianceEQ
    COMPANY_NAME "DVIANCE"
    PRODUCT_NAME "DVIANCE EQ"
    PLUGIN_MANUFACTURER_CODE Dvnc
    PLUGIN_CODE Deq5
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx|EQ|Mastering")

juce_add_binary_data(DvianceEQFonts SOURCES
    Resources/fonts/Inter-Light.otf
    Resources/fonts/Inter-Regular.otf
    Resources/fonts/Inter-Medium.otf
    Resources/fonts/Inter-SemiBold.otf)

target_sources(DvianceEQ PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(DvianceEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(DvianceEQ PRIVATE /utf-8)
endif()

find_package(Threads REQUIRED)
target_link_libraries(DvianceEQ
    PRIVATE DvianceEQFonts juce::juce_audio_processors juce::juce_dsp Threads::Threads
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(DEQ_TESTS "Build offline test tools" OFF)
if(DEQ_TESTS)
    juce_add_console_app(DvianceEQSnapshot PRODUCT_NAME "DvianceEQSnapshot")
    target_sources(DvianceEQSnapshot PRIVATE tests/snapshot.cpp)
    target_compile_definitions(DvianceEQSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(DvianceEQSnapshot PRIVATE DvianceEQ DvianceEQFonts juce::juce_audio_processors juce::juce_dsp)
endif()
