# smscore: pure C++17 port of sms-tools (no JUCE)
add_library(smscore STATIC
    dsp/Fft.cpp
    dsp/Windows.cpp
    dsp/Resample.cpp
    sms/Dft.cpp
    sms/UtilFunctions.cpp
    sms/SineModel.cpp
    sms/SprModel.cpp
    sms/HarmonicModel.cpp
    sms/StochasticModel.cpp
    params/ParamSpec.cpp
    params/MidiMap.cpp
    models/ModelCommon.cpp
    models/StftModelImpl.cpp
    models/SinusoidalModels.cpp
    models/StochasticModelImpl.cpp)
target_include_directories(smscore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(smscore PUBLIC cxx_std_17)
set_target_properties(smscore PROPERTIES POSITION_INDEPENDENT_CODE ON)
