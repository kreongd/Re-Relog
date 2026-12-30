cmake_minimum_required(VERSION 3.21)
project(kreongd.re-relog VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 23)

if ("${CMAKE_SYSTEM_NAME}" STREQUAL "ios" OR IOS)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable To Find Geode SDK! Please Define GEODE_SDK Enviornment Variable To Point To Geode")
endif()

set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
target_include_directories(${PROJECT_NAME} PRIVATE src)

setup_geode_mod(${PROJECT_NAME})