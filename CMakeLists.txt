# T0X1C - the plugin (VST3, AU on the Mac, LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DTX_JUCE_DIR=/path/to/JUCE). The version is the number in VERSION.
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
# Windows: build the MSVC runtime into the plugin (no MSVCP140.dll needed). Must be set before project(),
# and MSVC is not known yet there, so check WIN32. Otherwise hosts with an older runtime DLL fail to scan it.
if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" TX_VERSION LIMIT_COUNT 1)
string(STRIP "${TX_VERSION}" TX_VERSION)
project(T0X1C VERSION ${TX_VERSION} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(TX_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(TX_JUCE_DIR)
    add_subdirectory(${TX_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# (TX_LOCAL_TEST: a machine without the audio and X11 extension headers - the VST3 alone, for checks)
set(TX_FORMATS VST3 Standalone)
if(TX_LOCAL_TEST)
    set(TX_FORMATS VST3)
endif()
if(APPLE)
    list(APPEND TX_FORMATS AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT TX_LOCAL_TEST)
    list(APPEND TX_FORMATS LV2)
endif()

juce_add_plugin(T0x1c
    PRODUCT_NAME "T0X1C"
    COMPANY_NAME "SWTD AUDIO"
    BUNDLE_ID "com.swtdaudio.t0x1c"
    LV2URI "https://github.com/swtdr34mz-afk/T0X1C"
    PLUGIN_MANUFACTURER_CODE Swtd
    PLUGIN_CODE Tx1c
    FORMATS ${TX_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Generator
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE)

juce_add_binary_data(T0x1cData SOURCES
    fonts/BarlowCondensed-Medium.ttf
    fonts/BarlowCondensed-SemiBold.ttf
    fonts/BarlowCondensed-Bold.ttf
    fonts/BarlowCondensed-Light.ttf)

set(TX_CORE core/Model.cpp core/Engine.cpp core/Gen.cpp core/Text.cpp core/Factory.cpp)
target_sources(T0x1c PRIVATE swtd-remote/SwtdRemote.cpp src/PluginProcessor.cpp src/PluginEditor.cpp ${TX_CORE})
target_include_directories(T0x1c PRIVATE core src swtd-remote)

# (the editor is GUI code: GCC 11 needs ages to optimise its many small functions at -O3; -O1 is plenty for it)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_source_files_properties(src/PluginEditor.cpp PROPERTIES COMPILE_OPTIONS "-O1")
endif()

set(TX_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(TX_LOCAL_TEST)
    list(APPEND TX_DEFS JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()
target_compile_definitions(T0x1c PUBLIC ${TX_DEFS})

target_link_libraries(T0x1c PRIVATE
    T0x1cData
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
# link-time optimisation on Windows and the Mac (GCC's LTO on Linux: very slow and memory-hungry, for little gain here)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(T0x1c PUBLIC juce::juce_recommended_lto_flags)
endif()

# a picture of the editor, without a window (tools/snapshot.cpp): -DTX_SNAPSHOT=ON
option(TX_SNAPSHOT "build T0x1cShot, the editor's picture" OFF)
if(TX_SNAPSHOT)
    juce_add_console_app(T0x1cShot PRODUCT_NAME "T0x1cShot")
    target_sources(T0x1cShot PRIVATE tools/snapshot.cpp swtd-remote/SwtdRemote.cpp src/PluginProcessor.cpp src/PluginEditor.cpp ${TX_CORE})
    target_include_directories(T0x1cShot PRIVATE core src swtd-remote)
    target_compile_definitions(T0x1cShot PRIVATE ${TX_DEFS} JUCE_STANDALONE_APPLICATION=1 JucePlugin_Build_Standalone=0
        JucePlugin_VersionString="${TX_VERSION}" JucePlugin_Name="T0X1C")
    target_link_libraries(T0x1cShot PRIVATE T0x1cData juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
