cmake_minimum_required(VERSION 3.16...3.24)

project(AutoLoad LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_AutoLoad SHARED)
target_link_libraries(Script_AutoLoad PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_AutoLoad)
target_sources(Script_AutoLoad PRIVATE AutoLoadLogic.h Script_AutoLoad.cpp Version.h Script_AutoLoad.rc)

# Offline unit test of AutoLoadLogic.h (no SDK, runs outside the game): ctest -C Release
enable_testing()
add_executable(AutoLoadLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/AutoLoadLogicTest.cpp)
target_include_directories(AutoLoadLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(AutoLoadLogicTest PRIVATE /EHsc /W4)
set_target_properties(AutoLoadLogicTest PROPERTIES
  OUTPUT_NAME AutoLoad_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
# Gothic 3 folder (-DG3_GAME_DIR=... or the G3_GAME_DIR environment variable): with Game.dll the test also checks the real game.
set(G3_GAME_DIR "$ENV{G3_GAME_DIR}" CACHE PATH "Gothic 3 folder (empty: the test checks the logic only)")
if(EXISTS "${G3_GAME_DIR}/Game.dll")
  add_test(NAME AutoLoadLogic COMMAND AutoLoadLogicTest "${G3_GAME_DIR}")
else()
  message(STATUS "G3_GAME_DIR has no Game.dll: the test checks the logic only")
  add_test(NAME AutoLoadLogic COMMAND AutoLoadLogicTest)
endif()
