cmake_minimum_required (VERSION 3.22)
project (NostalgicN10 VERSION 1.0.0 LANGUAGES C CXX)
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if (DEFINED JUCE_DIR)
    add_subdirectory (${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable (JUCE)
endif()

set (N10_FORMATS VST3 CACHE STRING "Formatos")
juce_add_plugin (NostalgicN10
    PRODUCT_NAME "NostalgicN10" COMPANY_NAME "Nostalgic Plugins" BUNDLE_ID com.nostalgicplugins.nostalgicn10
    PLUGIN_MANUFACTURER_CODE Nstg PLUGIN_CODE Nn10 FORMATS ${N10_FORMATS}
    VST3_CATEGORIES Fx Mastering Tools IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data (N10Assets SOURCES
    Assets/w00.jpg Assets/w01.jpg Assets/w02.jpg Assets/w10.jpg Assets/w11.jpg Assets/w12.jpg
    Assets/GeistRegular.ttf Assets/GeistMedium.ttf Assets/GeistSemiBold.ttf Assets/Michroma-Regular.ttf)
target_sources (NostalgicN10 PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions (NostalgicN10 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if (MSVC)
    target_compile_options (NostalgicN10 PRIVATE /utf-8)
endif()
target_link_libraries (NostalgicN10 PRIVATE N10Assets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Aplicacion independiente
option (N10_APP "Compilar la aplicacion" ON)
macro (n10_setup target)
    target_sources (${target} PRIVATE App/Main.cpp App/AppEngine.cpp App/AudioPage.cpp App/Loopback.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions (${target} PRIVATE JucePlugin_Name="NostalgicN10" JucePlugin_VersionString="${PROJECT_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_ASIO=1 JUCE_WASAPI=1 JUCE_DIRECTSOUND=0)
    target_link_libraries (${target} PRIVATE N10Assets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if (MSVC)
        target_compile_options (${target} PRIVATE /utf-8)
    endif()
    if (WIN32)
        target_link_libraries (${target} PRIVATE ole32 uuid avrt winmm)
    endif()
endmacro()
if (N10_APP)
    juce_add_gui_app (N10App PRODUCT_NAME "NostalgicN10" COMPANY_NAME "Nostalgic Plugins" VERSION ${PROJECT_VERSION} ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icono.png")
    n10_setup (N10App)
endif()

option (N10_TESTS "Compilar las pruebas" OFF)
if (N10_TESTS)
    target_compile_definitions (NostalgicN10 PUBLIC JUCE_MODAL_LOOPS_PERMITTED=1)
    juce_add_console_app (N10Tests PRODUCT_NAME "N10Tests")
    target_sources (N10Tests PRIVATE Tests/Tests.cpp)
    target_include_directories (N10Tests PRIVATE Source $<TARGET_PROPERTY:NostalgicN10,INCLUDE_DIRECTORIES>)
    target_link_libraries (N10Tests PRIVATE NostalgicN10)
    juce_add_console_app (N10AppTests PRODUCT_NAME "N10AppTests")
    n10_setup (N10AppTests)
    target_compile_definitions (N10AppTests PRIVATE N10_APP_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
