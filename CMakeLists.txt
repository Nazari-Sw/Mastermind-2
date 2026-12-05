cmake_minimum_required(VERSION 3.22)
project(Mastermind2 VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# JUCE: usa una copia local si se indica, si no descarga JUCE 8.0.4.
# Para compilar con MinGW desde Linux usa JUCE 7 con -DMASTERMIND_JUCE_DIR=... (JUCE 8 necesita Direct2D).
set(MASTERMIND_JUCE_DIR "" CACHE PATH "Ruta a una copia local de JUCE (opcional)")
option(MASTERMIND_BUILD_TESTS "Compila el programa de pruebas offline" OFF)

if(MASTERMIND_JUCE_DIR)
    add_subdirectory(${MASTERMIND_JUCE_DIR} JUCE)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt)
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

# Con MinGW no se puede ejecutar la herramienta que genera moduleinfo.json (es opcional en VST3)
if(MINGW)
    set(MASTERMIND_VST3_MANIFEST FALSE)
else()
    set(MASTERMIND_VST3_MANIFEST TRUE)
endif()

juce_add_plugin(Mastermind2
    COMPANY_NAME               "Nazari Software"
    BUNDLE_ID                  com.nazarisoftware.mastermind2
    PLUGIN_MANUFACTURER_CODE   Nzri
    PLUGIN_CODE                Mmd2
    FORMATS                    VST3
    PRODUCT_NAME               "Mastermind 2"
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD    FALSE
    VST3_CATEGORIES            Fx Mastering Dynamics
    VST3_AUTO_MANIFEST         ${MASTERMIND_VST3_MANIFEST})

juce_add_binary_data(Mastermind2Data SOURCES
    Resources/title_mastermind.png
    Resources/title_nazari.png
    Resources/title_two.png
    Resources/fonts/Inter-Regular.ttf
    Resources/fonts/Inter-SemiBold.ttf
    Resources/fonts/JetBrainsMono-SemiBold.ttf)

set(MASTERMIND_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Presets.cpp)

target_sources(Mastermind2 PRIVATE ${MASTERMIND_SOURCES})
target_include_directories(Mastermind2 PRIVATE Source)

target_compile_definitions(Mastermind2 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Mastermind2
    PRIVATE
        Mastermind2Data
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(Mastermind2 PRIVATE /utf-8)
endif()

if(MINGW)
    target_compile_options(Mastermind2 PRIVATE -include cstring)
    target_link_options(Mastermind2_VST3 PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Programa de pruebas offline (no hace falta para compilar el plugin)
if(MASTERMIND_BUILD_TESTS)
    juce_add_console_app(Mastermind2Test PRODUCT_NAME "Mastermind2Test")
    target_sources(Mastermind2Test PRIVATE Tests/MastermindTest.cpp ${MASTERMIND_SOURCES})
    target_include_directories(Mastermind2Test PRIVATE Source)
    target_compile_definitions(Mastermind2Test PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Mastermind 2" MASTERMIND_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(Mastermind2Test PRIVATE
        Mastermind2Data juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()

if(MASTERMIND_BUILD_TESTS)
    juce_add_console_app(Mastermind2Bench PRODUCT_NAME "Mastermind2Bench")
    target_sources(Mastermind2Bench PRIVATE Tests/Bench.cpp ${MASTERMIND_SOURCES})
    target_include_directories(Mastermind2Bench PRIVATE Source)
    target_compile_definitions(Mastermind2Bench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 MASTERMIND_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(Mastermind2Bench PRIVATE Mastermind2Data juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()

if(MASTERMIND_BUILD_TESTS)
    juce_add_console_app(Mastermind2ModeLab PRODUCT_NAME "Mastermind2ModeLab")
    target_sources(Mastermind2ModeLab PRIVATE Tests/ModeLab.cpp ${MASTERMIND_SOURCES})
    target_include_directories(Mastermind2ModeLab PRIVATE Source)
    target_compile_definitions(Mastermind2ModeLab PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 MASTERMIND_TEST=1)
    target_link_libraries(Mastermind2ModeLab PRIVATE Mastermind2Data juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
