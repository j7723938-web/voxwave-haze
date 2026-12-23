cmake_minimum_required(VERSION 3.22)

# Both must be set before project()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(VoxWaveHaze VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "JUCE is missing. Run: git submodule update --init")
endif()

add_subdirectory(JUCE EXCLUDE_FROM_ALL)

set(VOXWAVE_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/SampleLoader.cpp
    Source/DSP/EchoGrains.cpp
    Source/DSP/GapAnalyser.cpp
    Source/DSP/HazeEngine.cpp
    Source/DSP/MaterialGenerator.cpp
    Source/DSP/SpaceProcessor.cpp
    Source/UI/GapDisplay.cpp
    Source/UI/GlassKnob.cpp)

set(VOXWAVE_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1)

set(VOXWAVE_FORMATS VST3)
if(APPLE)
    list(APPEND VOXWAVE_FORMATS AU)
endif()

juce_add_plugin(VoxWaveHaze
    PRODUCT_NAME "VoxWave Haze"
    COMPANY_NAME "VoxWave"
    BUNDLE_ID com.voxwave.haze
    DESCRIPTION "Gap-filling texture for beats"
    PLUGIN_MANUFACTURER_CODE Vxwv
    PLUGIN_CODE Vhaz
    FORMATS ${VOXWAVE_FORMATS}
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(VoxWaveHaze PRIVATE ${VOXWAVE_SOURCES})

target_compile_definitions(VoxWaveHaze PUBLIC
    ${VOXWAVE_DEFINITIONS}
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(VoxWaveHaze
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

option(VOXWAVE_BUILD_TESTS "Build the test program and the offline renderer" OFF)
option(VOXWAVE_BUILD_SNAPSHOT "Build the tool that renders the editor to PNG" OFF)

if(VOXWAVE_BUILD_TESTS OR VOXWAVE_BUILD_SNAPSHOT)
    # The console tools share one copy of JUCE and of the plugin code
    add_library(VoxWaveHazeShared STATIC ${VOXWAVE_SOURCES})

    target_compile_definitions(VoxWaveHazeShared
        PRIVATE
            ${VOXWAVE_DEFINITIONS}
            JucePlugin_Name="VoxWave Haze"
            JUCE_STANDALONE_APPLICATION=1
        INTERFACE
            $<TARGET_PROPERTY:VoxWaveHazeShared,COMPILE_DEFINITIONS>)

    target_include_directories(VoxWaveHazeShared
        INTERFACE $<TARGET_PROPERTY:VoxWaveHazeShared,INCLUDE_DIRECTORIES>)

    target_link_libraries(VoxWaveHazeShared
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    function(voxwave_add_tool target source)
        juce_add_console_app(${target} PRODUCT_NAME "${target}")
        target_sources(${target} PRIVATE ${source})
        target_link_libraries(${target} PRIVATE VoxWaveHazeShared)
    endfunction()
endif()

if(VOXWAVE_BUILD_TESTS)
    voxwave_add_tool(VoxWaveHazeTests Tests/HazeTests.cpp)
    voxwave_add_tool(VoxWaveHazeRender Tests/Render.cpp)
endif()

if(VOXWAVE_BUILD_SNAPSHOT)
    voxwave_add_tool(VoxWaveHazeSnapshot Tests/Snapshot.cpp)
endif()
