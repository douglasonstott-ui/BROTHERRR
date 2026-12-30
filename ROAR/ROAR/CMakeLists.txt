cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(Roar VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()

juce_add_plugin(Roar
  PRODUCT_NAME "ROAR"
  BUNDLE_ID com.crushaudio.roar
  COMPANY_NAME "Crush Audio"
  PLUGIN_MANUFACTURER_CODE Brth
  PLUGIN_CODE Roar
  VST3_CATEGORIES Fx Dynamics
  MICROPHONE_PERMISSION_ENABLED TRUE
  FORMATS ${FORMATS})

file(GLOB ROAR_ART Assets/*.jpg Assets/*.png Assets/*.ttf)
juce_add_binary_data(RoarAssets SOURCES ${ROAR_ART})
set_target_properties(RoarAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_sources(Roar PRIVATE Source/RoarPlugin.cpp)
if(MSVC)
  target_compile_options(Roar PRIVATE $<$<CONFIG:Release>:/Ob3>)
endif()
target_compile_definitions(Roar PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Roar PRIVATE RoarAssets juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

add_executable(engine_test Tests/engine_test.cpp)
enable_testing()
add_test(NAME engine COMMAND engine_test)
