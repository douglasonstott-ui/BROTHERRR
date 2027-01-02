cmake_minimum_required(VERSION 3.22)
project(Sasquash VERSION 1.1.0)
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

juce_add_plugin(Sasquash
  PRODUCT_NAME "SASQUASH"
  BUNDLE_ID com.crushaudio.sasquash
  COMPANY_NAME "Crush Audio"
  PLUGIN_MANUFACTURER_CODE Brth
  PLUGIN_CODE Sasq
  VST3_CATEGORIES Fx Dynamics
  FORMATS ${FORMATS})

file(GLOB SASQUASH_ART Assets/*.jpg Assets/*.png Assets/*.ttf)
juce_add_binary_data(SasquashAssets SOURCES ${SASQUASH_ART})
set_target_properties(SasquashAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_sources(Sasquash PRIVATE Source/SasquashPlugin.cpp)
if(MSVC)
  target_compile_options(Sasquash PRIVATE $<$<CONFIG:Release>:/Ob3>)
endif()
target_compile_definitions(Sasquash PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Sasquash PRIVATE SasquashAssets juce::juce_audio_utils juce::juce_opengl
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

add_executable(engine_test Tests/engine_test.cpp)
enable_testing()
add_test(NAME engine COMMAND engine_test)
