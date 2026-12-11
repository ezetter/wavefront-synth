cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")

project(Wavefronts VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/9.0.2.tar.gz
    URL_HASH SHA256=16d01c27e8327f3644306cc5c223aa6e21af1cc1ec62faa709fc0dced57d208a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(JUCE)

# One codebase, two products: a standalone app and a VST3 instrument.
juce_add_plugin(Wavefronts
    PRODUCT_NAME "Wavefronts"
    COMPANY_NAME "EZ Synth"
    BUNDLE_ID "com.ez-synth.wavefronts"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon.png"   # made by WavefrontsIcon, below
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    PLUGIN_MANUFACTURER_CODE Ezsy
    PLUGIN_CODE Wvft
    FORMATS Standalone VST3
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD TRUE)

# Our own standalone app: JUCE's, but it plays from every MIDI device as soon as it's plugged in.
target_sources(Wavefronts_Standalone PRIVATE Source/StandaloneApp.cpp)
target_compile_definitions(Wavefronts_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

target_sources(Wavefronts
    PRIVATE
        Source/Wavetables.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/WaveViewport.cpp
        Source/OscillatorsPage.cpp
        Source/EffectsPage.cpp
        Source/Controls.cpp
        Source/Chorus.cpp
        Source/Delay.cpp
        Source/FilterStage.cpp
        Source/FiltersPage.cpp
        Source/FactoryPresets.cpp
        Source/SampleAnalysis.cpp
        Source/Resynthesis.cpp
        Source/Replay.cpp
        Source/Replaying.cpp
        Source/SampleLoader.cpp
        Source/WavetableFile.cpp
        Source/Favorites.cpp
        Source/PresetBar.cpp
        Source/PresetSearch.cpp
        Source/Reverb.cpp
        Source/Modulation.cpp
        Source/Tuning.cpp
        Source/ModulationEditor.cpp
        Source/ModulationPage.cpp
        Source/TableDrawer.cpp)

target_compile_definitions(Wavefronts
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Wavefronts
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# The linker signs only the app's executable. Sign the whole bundle so macOS sees it intact.
add_custom_command(TARGET Wavefronts_Standalone POST_BUILD
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:Wavefronts_Standalone>"
    VERBATIM)

# Checks the wavetables and the synth's output. Like JUCE's own plugin wrappers, it borrows the shared code's include
# paths rather than linking JUCE a second time.
add_executable(WavefrontsTests Tests/Tests.cpp)
target_include_directories(WavefrontsTests PRIVATE $<TARGET_PROPERTY:Wavefronts,INCLUDE_DIRECTORIES>)
target_link_libraries(WavefrontsTests PRIVATE Wavefronts)

# Resynthesises a stretch of a sound file and says how close the table's replay comes to it, for working on
# Resynthesis. Run build/WavefrontsResynth with no arguments to see how.
add_executable(WavefrontsResynth Tools/Resynth.cpp)
target_include_directories(WavefrontsResynth PRIVATE $<TARGET_PROPERTY:Wavefronts,INCLUDE_DIRECTORIES>)
target_link_libraries(WavefrontsResynth PRIVATE Wavefronts)

# Makes Resources/Icon.png from the Play screen's wavefronts. Run build/WavefrontsIcon from the project's folder.
add_executable(WavefrontsIcon Tools/MakeIcon.cpp)
target_include_directories(WavefrontsIcon PRIVATE $<TARGET_PROPERTY:Wavefronts,INCLUDE_DIRECTORIES>)
target_link_libraries(WavefrontsIcon PRIVATE Wavefronts)
