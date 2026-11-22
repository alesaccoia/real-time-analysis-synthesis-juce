cmake_minimum_required(VERSION 3.22)
project(RTAnalSynth VERSION 0.0.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

add_subdirectory(libs/JUCE)

enable_testing()
add_subdirectory(core)

# --- Essentia (static, lightweight build: libs/essentia/install) ---
set(ESSENTIA_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/libs/essentia/install)
find_package(PkgConfig REQUIRED)
pkg_check_modules(EIGEN3 REQUIRED IMPORTED_TARGET eigen3)

add_library(essentia STATIC IMPORTED)
set_target_properties(essentia PROPERTIES
    IMPORTED_LOCATION ${ESSENTIA_ROOT}/lib/libessentia.a
    INTERFACE_INCLUDE_DIRECTORIES "${ESSENTIA_ROOT}/include;${ESSENTIA_ROOT}/include/essentia")
target_link_libraries(essentia INTERFACE PkgConfig::EIGEN3 "-framework Accelerate")

add_executable(smsrender tools/smsrender.cpp)
target_link_libraries(smsrender PRIVATE smscore)
target_include_directories(smsrender PRIVATE tools)

add_executable(essentia_audit tools/essentia_audit.cpp)
target_link_libraries(essentia_audit PRIVATE essentia)

juce_add_plugin(RTAnalSynth
    COMPANY_NAME "DSPforSMC"
    PLUGIN_MANUFACTURER_CODE Dsms
    PLUGIN_CODE Rtas
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "RTAnalSynth"
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(RTAnalSynth PRIVATE
    Source/PluginEditor.cpp
    Source/PluginProcessor.cpp)

target_compile_definitions(RTAnalSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(RTAnalSynth
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        essentia
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

add_subdirectory(tests)
