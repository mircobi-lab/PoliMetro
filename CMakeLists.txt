cmake_minimum_required(VERSION 3.22)

# MBStudio91 PoliMetro - batteria e basso techno con il basso su un loop di lunghezza libera, suonabile dal Push 2.
project(PoliMetro VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "" FORCE)
    endif()
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
    endif()
endif()

# Motore senza JUCE: lo usano il plugin e le prove
add_library(pm_engine STATIC Source/engine/Engine.cpp)
target_include_directories(pm_engine PUBLIC Source/engine)
if(MSVC)
    target_compile_definitions(pm_engine PUBLIC _USE_MATH_DEFINES NOMINMAX)
endif()

add_executable(engine_test tools/engine_test.cpp)
target_link_libraries(engine_test PRIVATE pm_engine)

option(PM_ENGINE_ONLY "Compila solo il motore e le prove (senza JUCE)" OFF)
if(PM_ENGINE_ONLY)
    return()
endif()

include(FetchContent)

# libusb (LGPL 2.1): solo per il display del Push 2, statica dentro il plugin (come in Sample Forge)
set(LIBUSB_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(LIBUSB_INSTALL_TARGETS OFF CACHE BOOL "" FORCE)
set(LIBUSB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LIBUSB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(LIBUSB_ENABLE_UDEV OFF CACHE BOOL "" FORCE)
set(LIBUSB_DIR "" CACHE PATH "Percorso di una copia locale di libusb-cmake")
if(LIBUSB_DIR AND EXISTS "${LIBUSB_DIR}/CMakeLists.txt")
    add_subdirectory("${LIBUSB_DIR}" libusb EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(libusb
        GIT_REPOSITORY https://github.com/libusb/libusb-cmake.git
        GIT_TAG        v1.0.30-0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(libusb)
endif()
set_target_properties(usb-1.0 PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(JUCE_DIR "" CACHE PATH "Percorso di una copia locale di JUCE")
if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.5
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PM_FORMATS AU)
endif()

juce_add_plugin(PoliMetro
    COMPANY_NAME "MBStudio91"
    COMPANY_WEBSITE "https://mbstudio91.fun"
    BUNDLE_ID "fun.mbstudio91.polimetro"
    PRODUCT_NAME "PoliMetro"
    VERSION ${PROJECT_VERSION}
    PLUGIN_MANUFACTURER_CODE Mbst
    PLUGIN_CODE Mbpm
    FORMATS ${PM_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Drum
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    HARDENED_RUNTIME_ENABLED TRUE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/brand/icon.png")

include(MBStudioUI/MBStudioUI.cmake)
mbstudio_ui_add(PoliMetro)

set(PM_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ControlSurface.cpp
               Source/push2/Push2Display.cpp Source/push2/Push2Protocol.cpp)
target_sources(PoliMetro PRIVATE ${PM_SOURCES})
target_include_directories(PoliMetro PRIVATE Source)

set(PM_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_JACK=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_compile_definitions(PoliMetro PUBLIC ${PM_DEFS})

target_link_libraries(PoliMetro
    PRIVATE
        pm_engine
        usb-1.0
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Foto del pannello e del display del Push senza DAW, e prove del Push finto (solo per lo sviluppo)
option(PM_SNAPSHOT "Compila lo strumento delle foto e delle prove del Push" OFF)
if(PM_SNAPSHOT)
    juce_add_gui_app(PmSnapshot PRODUCT_NAME "PmSnapshot")
    mbstudio_ui_add(PmSnapshot)
    target_sources(PmSnapshot PRIVATE tools/snapshot.cpp ${PM_SOURCES})
    target_include_directories(PmSnapshot PRIVATE Source)
    target_compile_definitions(PmSnapshot PRIVATE ${PM_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="PoliMetro" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
    target_link_libraries(PmSnapshot PRIVATE pm_engine usb-1.0 juce::juce_audio_utils)
endif()
