cmake_minimum_required(VERSION 3.22)
project(Mugre VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.12
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Mugre
  PRODUCT_NAME "Mugre"
  COMPANY_NAME "Maxi Villarreal"
  PLUGIN_MANUFACTURER_CODE Mxvl
  PLUGIN_CODE Mugr
  FORMATS VST3)
target_sources(Mugre PRIVATE Mugre.cpp)
target_compile_definitions(Mugre PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Mugre
  PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags)
