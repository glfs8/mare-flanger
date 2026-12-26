cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(MareFlanger VERSION 0.7.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(COPIAR_PLUGIN "Copia o plugin para ~/Library/Audio/Plug-Ins depois de compilar" OFF)
option(COMPILAR_TESTES "Compila os testes de audio" OFF)

# Para usar uma copia local do JUCE: -DFETCHCONTENT_SOURCE_DIR_JUCE=/caminho/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(FORMATOS VST3)
if(APPLE)
    list(APPEND FORMATOS AU)
endif()

juce_add_binary_data(MareArte SOURCES Arte/fundo_mint.jpg Arte/fundo_mustard.jpg Arte/fundo_peach.jpg
    Arte/fundo_sky.jpg Arte/fundo_white.jpg Arte/massinha.bin Arte/Margarine-Regular.ttf)

# PRODUCT_NAME, BUNDLE_ID e PLUGIN_CODE ficam iguais: assim a versao nova substitui a antiga
# e os projetos ja salvos continuam abrindo. O host mostra PLUGIN_NAME.
juce_add_plugin(MareFlanger
    PRODUCT_NAME "Mare Flanger"
    PLUGIN_NAME "Mare"
    COMPANY_NAME "George Faria"
    BUNDLE_ID com.georgefaria.mareflanger
    PLUGIN_MANUFACTURER_CODE Gfar
    PLUGIN_CODE Mflg
    FORMATS ${FORMATOS}
    VST3_CATEGORIES Fx Modulation
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${COPIAR_PLUGIN})

target_sources(MareFlanger PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Look.cpp Source/Presets.cpp)
target_compile_definitions(MareFlanger PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MareFlanger
    PRIVATE juce::juce_audio_utils MareArte
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

if(COMPILAR_TESTES)
    juce_add_console_app(MareTestes PRODUCT_NAME "MareTestes")
    target_sources(MareTestes PRIVATE Tests/Testes.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Look.cpp Source/Presets.cpp)
    target_include_directories(MareTestes PRIVATE Source)
    target_compile_definitions(MareTestes PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="Mare")
    target_link_libraries(MareTestes PRIVATE juce::juce_audio_utils MareArte juce::juce_recommended_config_flags)
endif()
