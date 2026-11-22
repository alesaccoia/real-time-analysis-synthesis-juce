include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

set(GOLDEN_DIR ${CMAKE_BINARY_DIR}/golden)

add_executable(smscore_tests
    unit/test_windows.cpp
    unit/test_dft_stft.cpp
    unit/test_sine_spr.cpp
    unit/test_params.cpp
    unit/test_models.cpp
    unit/test_harmonic_stochastic.cpp
    unit/test_midi.cpp)
target_link_libraries(smscore_tests PRIVATE smscore Catch2::Catch2WithMain)
target_include_directories(smscore_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(smscore_tests PRIVATE GOLDEN_DIR="${GOLDEN_DIR}")

# Golden data is generated from the Python sms-tools reference (not committed).
set(SMS_PYTHON "" CACHE FILEPATH "Python interpreter with sms-tools 1.2")
if(NOT SMS_PYTHON)
    if(EXISTS ${CMAKE_SOURCE_DIR}/../sms-tools-materials/.venv/bin/python)
        set(SMS_PYTHON ${CMAKE_SOURCE_DIR}/../sms-tools-materials/.venv/bin/python)
    elseif(EXISTS ${CMAKE_SOURCE_DIR}/tools/.venv/bin/python)
        set(SMS_PYTHON ${CMAKE_SOURCE_DIR}/tools/.venv/bin/python)
    endif()
endif()

add_test(NAME gen_golden
    COMMAND ${SMS_PYTHON} ${CMAKE_SOURCE_DIR}/tools/gen_golden.py ${CMAKE_SOURCE_DIR}/resources/sounds ${GOLDEN_DIR})
set_tests_properties(gen_golden PROPERTIES FIXTURES_SETUP golden)

add_test(NAME smscore_tests COMMAND smscore_tests)
set_tests_properties(smscore_tests PROPERTIES FIXTURES_REQUIRED golden)

# Real-time safety / mix tests for the JUCE-side Player (allocation guard)
juce_add_console_app(rt_tests PRODUCT_NAME "rt_tests")
target_sources(rt_tests PRIVATE rt/rt_tests.cpp ${CMAKE_SOURCE_DIR}/Source/Player.cpp)
target_include_directories(rt_tests PRIVATE ${CMAKE_SOURCE_DIR}/Source)
target_compile_definitions(rt_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(rt_tests PRIVATE smscore juce::juce_audio_basics juce::juce_recommended_config_flags)
add_test(NAME rt_tests COMMAND rt_tests)

if(RTAS_WITH_ESSENTIA)
    add_executable(essentia_tests unit/test_essentia.cpp)
    target_link_libraries(essentia_tests PRIVATE smsessentia Catch2::Catch2WithMain)
    target_include_directories(essentia_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(essentia_tests PRIVATE GOLDEN_DIR="${GOLDEN_DIR}")
    add_test(NAME essentia_tests COMMAND essentia_tests)
    set_tests_properties(essentia_tests PROPERTIES FIXTURES_REQUIRED golden)
endif()
