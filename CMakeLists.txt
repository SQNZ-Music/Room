cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Aelteste unterstuetzte macOS-Version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Apple Silicon und Intel")

project(SteckiRoom VERSION 2.0.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(STECKI_INSTALL "Plugin nach dem Bauen in den Plugin-Ordner des Benutzers kopieren" OFF)

include(FetchContent)
# Lokale JUCE-Kopie nutzen: -DFETCHCONTENT_SOURCE_DIR_JUCE=/pfad/zu/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SteckiRoom
    PRODUCT_NAME "Stecki Room"
    COMPANY_NAME "Stecki"
    BUNDLE_ID com.stecki.room
    PLUGIN_MANUFACTURER_CODE Stck
    PLUGIN_CODE Strm
    FORMATS VST3 AU Standalone
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD ${STECKI_INSTALL})

target_sources(SteckiRoom PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(SteckiRoom PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SteckiRoom
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

add_executable(EngineTest Tests/EngineTest.cpp)
if(MSVC)
    target_compile_options(SteckiRoom PRIVATE /utf-8)
    target_compile_options(EngineTest PRIVATE /utf-8 /O2)
endif()
enable_testing()
add_test(NAME EngineTest COMMAND EngineTest)
