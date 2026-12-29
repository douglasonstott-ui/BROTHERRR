cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(Brother VERSION 0.2.0)
set(CMAKE_CXX_STANDARD 17)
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

juce_add_plugin(Brother
  PRODUCT_NAME "Crush"
  BUNDLE_ID com.crushaudio.crush
  COMPANY_NAME "Crush Audio"
  PLUGIN_MANUFACTURER_CODE Brth
  PLUGIN_CODE Crs1
  VST3_CATEGORIES Fx Mastering
  FORMATS ${FORMATS})

juce_add_binary_data(BrotherAssets SOURCES Assets/Audiowide-Regular.ttf Assets/logo.png
  Assets/bg_red.jpg Assets/bg_dark.jpg)
set_target_properties(BrotherAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_sources(Brother PRIVATE Source/Plugin.cpp)
if(MSVC)
  # Let the Windows compiler inline more freely. No AVX2 switch: older AMD processors would crash on it.
  target_compile_options(Brother PRIVATE $<$<CONFIG:Release>:/Ob3>)
endif()
target_compile_definitions(Brother PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Brother PRIVATE BrotherAssets juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

add_executable(engine_test Tests/engine_test.cpp)
enable_testing()
add_test(NAME no_clip COMMAND engine_test)
