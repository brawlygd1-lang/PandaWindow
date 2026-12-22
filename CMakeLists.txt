cmake_minimum_required(VERSION 3.25)
project(FrameWindowShowcase VERSION 1.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

if(NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Set GEODE_SDK to the Geode 6.1.0 SDK directory, or use GitHub Actions.")
endif()

add_subdirectory("$ENV{GEODE_SDK}" "${CMAKE_CURRENT_BINARY_DIR}/geode-sdk")
add_library(${PROJECT_NAME} SHARED src/Mod.cpp)
if(ANDROID)
    target_link_libraries(${PROJECT_NAME} mediandk OpenSLES)
endif()
setup_geode_mod(${PROJECT_NAME})
