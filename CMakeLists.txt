cmake_minimum_required(VERSION 3.25)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(YFAutoDecorator VERSION 2.0.5)

# In-game object dump + self test. Never enable this for a release build.
option(YFAD_DEVTOOLS "Build the in-game developer tools" OFF)

file(GLOB YFAD_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${YFAD_SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE src)

if (YFAD_DEVTOOLS)
    target_sources(${PROJECT_NAME} PRIVATE tools/DevTools.cpp tools/SelfTest.cpp tools/Bot.cpp tools/BuildTest.cpp tools/OnlineTest.cpp tools/DecoTest.cpp tools/EffectTest.cpp tools/BossTest.cpp tools/DailyTest.cpp tools/PlatformerTest.cpp tools/PlatformerPlay.cpp tools/UiTest.cpp tools/Record.cpp tools/ShowTest.cpp)
    target_compile_definitions(${PROJECT_NAME} PRIVATE YFAD_DEVTOOLS)
    if (WIN32)
        target_link_libraries(${PROJECT_NAME} opengl32)
    endif()
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define the GEODE_SDK environment variable")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})
