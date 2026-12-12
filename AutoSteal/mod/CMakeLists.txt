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
target_sources(Script_AutoSteal PRIVATE Script_AutoSteal.cpp Version.h Script_AutoSteal.rc
               ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)
