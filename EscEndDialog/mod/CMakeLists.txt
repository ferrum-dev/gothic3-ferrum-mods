cmake_minimum_required(VERSION 3.16...3.24)

project(EscEndDialog LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK (georgeto/gothic3sdk), by default the sibling folder G3-setup\EscEndDialog\gothic3sdk.
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_EscEndDialog SHARED)
target_link_libraries(Script_EscEndDialog PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_EscEndDialog)
target_sources(Script_EscEndDialog PRIVATE Script_EscEndDialog.cpp SelfCheck.h EscEndDialogLogic.h
                                           EscEndDialogLocate.h ScriptsMenuApi.h Version.h
                                           Script_EscEndDialog.rc)

# Offline unit tests (no SDK, run outside the game).
add_executable(SelfCheckTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/SelfCheckTest.cpp)
set_target_properties(SelfCheckTest PROPERTIES
  OUTPUT_NAME EscEndDialog_UnitTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

add_executable(LogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/EscEndDialogLogicTest.cpp)
set_target_properties(LogicTest PROPERTIES
  OUTPUT_NAME EscEndDialog_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

add_executable(LocateTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/LocateTest.cpp)
set_target_properties(LocateTest PROPERTIES
  OUTPUT_NAME EscEndDialog_LocateTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
target_compile_options(LocateTest PRIVATE /EHsc)

# ctest -C Release
enable_testing()
add_test(NAME EscEndDialogSelfCheck COMMAND SelfCheckTest ${CMAKE_BINARY_DIR}/tests)
add_test(NAME EscEndDialogLogic COMMAND LogicTest)
# the address search needs the game's own Game.dll: skipped outside the game folder
set(G3_GAME_DIR "$ENV{G3_GAME_DIR}" CACHE PATH "Gothic 3 folder (-DG3_GAME_DIR=... or the G3_GAME_DIR environment variable)")
if(EXISTS "${G3_GAME_DIR}/Game.dll")
  add_test(NAME EscEndDialogLocate COMMAND LocateTest "${G3_GAME_DIR}/Game.dll")
endif()
