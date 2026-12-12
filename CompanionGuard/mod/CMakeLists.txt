cmake_minimum_required(VERSION 3.16...3.24)

project(CompanionGuard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ScriptsMenuApi.h)
  set(SCRIPTSMENU_API_DIR ${CMAKE_CURRENT_SOURCE_DIR})
else()
  set(SCRIPTSMENU_API_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/mod)
endif()

add_library(Script_CompanionGuard SHARED)
target_link_libraries(Script_CompanionGuard PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_CompanionGuard)
target_include_directories(Script_CompanionGuard PRIVATE ${SCRIPTSMENU_API_DIR})
target_sources(Script_CompanionGuard PRIVATE Script_CompanionGuard.cpp CompanionGuardLogic.h Version.h Script_CompanionGuard.rc
               ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)

# Offline unit test of CompanionGuardLogic.h (no SDK, runs outside the game): ctest -C Release
enable_testing()
add_executable(CompanionGuardLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/CompanionGuardLogicTest.cpp)
target_include_directories(CompanionGuardLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(CompanionGuardLogicTest PRIVATE /EHsc /W4)
set_target_properties(CompanionGuardLogicTest PROPERTIES
  OUTPUT_NAME CompanionGuard_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
add_test(NAME CompanionGuardLogic COMMAND CompanionGuardLogicTest)
