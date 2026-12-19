cmake_minimum_required(VERSION 3.16...3.24)

project(AutoSteal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

# ScriptsMenuApi.h (interface of Script_ScriptsMenu.dll, F10 menu): one shared copy in EscEndDialog\mod.
# The release Source ships its own copy next to this file, which is then used instead.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ScriptsMenuApi.h)
  set(SCRIPTSMENU_API_DIR ${CMAKE_CURRENT_SOURCE_DIR})
else()
  set(SCRIPTSMENU_API_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/mod)
endif()
if(NOT EXISTS ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)
  message(FATAL_ERROR "ScriptsMenuApi.h not found in ${SCRIPTSMENU_API_DIR}")
endif()

add_library(Script_AutoSteal SHARED)
target_link_libraries(Script_AutoSteal PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_AutoSteal)
target_include_directories(Script_AutoSteal PRIVATE ${SCRIPTSMENU_API_DIR})
target_sources(Script_AutoSteal PRIVATE AutoStealLogic.h Script_AutoSteal.cpp Version.h Script_AutoSteal.rc
               ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)

# Offline unit test of AutoStealLogic.h (no SDK, runs outside the game): ctest -C Release
enable_testing()
add_executable(AutoStealLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/AutoStealLogicTest.cpp)
target_include_directories(AutoStealLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(AutoStealLogicTest PRIVATE /EHsc /W4)
target_compile_definitions(AutoStealLogicTest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(AutoStealLogicTest PROPERTIES
  OUTPUT_NAME AutoSteal_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
# Gothic 3 folder (-DG3_GAME_DIR=... or the G3_GAME_DIR environment variable): with scripts\ the test also checks the real DLLs.
set(G3_GAME_DIR "$ENV{G3_GAME_DIR}" CACHE PATH "Gothic 3 folder (empty: the test checks the logic only)")
if(IS_DIRECTORY "${G3_GAME_DIR}/scripts")
  add_test(NAME AutoStealLogic COMMAND AutoStealLogicTest "${G3_GAME_DIR}")
else()
  message(STATUS "G3_GAME_DIR has no scripts folder: the test checks the logic only")
  add_test(NAME AutoStealLogic COMMAND AutoStealLogicTest)
endif()
