cmake_minimum_required(VERSION 3.16...3.24)

project(QuickSleep LANGUAGES CXX)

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

add_library(Script_QuickSleep SHARED)
target_link_libraries(Script_QuickSleep PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_QuickSleep)
target_include_directories(Script_QuickSleep PRIVATE ${SCRIPTSMENU_API_DIR})
target_sources(Script_QuickSleep PRIVATE Script_QuickSleep.cpp QuickSleepLogic.h QuickSleepMenu.h Version.h
               Script_QuickSleep.rc ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)

# Offline unit test of the recognition and menu logic (no SDK, runs outside the game).
add_executable(QuickSleepLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/QuickSleepLogicTest.cpp)
target_include_directories(QuickSleepLogicTest PRIVATE ${SCRIPTSMENU_API_DIR})
set_target_properties(QuickSleepLogicTest PROPERTIES
  OUTPUT_NAME QuickSleep_UnitTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# ctest -C Release
enable_testing()
add_test(NAME QuickSleepLogic COMMAND QuickSleepLogicTest)
