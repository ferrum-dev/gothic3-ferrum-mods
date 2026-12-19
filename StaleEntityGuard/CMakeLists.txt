cmake_minimum_required(VERSION 3.16...3.24)

project(StaleEntityGuard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_StaleEntityGuard SHARED)
target_link_libraries(Script_StaleEntityGuard PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_StaleEntityGuard)
target_sources(Script_StaleEntityGuard PRIVATE Script_StaleEntityGuard.cpp)
target_sources(Script_StaleEntityGuard PRIVATE StaleEntityGuardLogic.h StaleEntityGuardProxyStub.h)

# Offline unit test of the logic (no SDK, runs outside the game); also checks the installed Script.dll.
enable_testing()
add_executable(StaleEntityGuardLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/tests/StaleEntityGuardLogicTest.cpp)
target_compile_options(StaleEntityGuardLogicTest PRIVATE /EHsc)
set_target_properties(StaleEntityGuardLogicTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
# With a Gothic 3 folder (default: two levels up, or -DG3_GAME_DIR=...) the test also checks the bytes of the game's
# Script.dll, Game.dll and Engine.dll that the guards patch. Without it only the logic is tested.
set(G3_GAME_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../.. CACHE PATH "Gothic 3 folder (for the game DLL checks of the test)")
if(EXISTS ${G3_GAME_DIR}/Script.dll AND EXISTS ${G3_GAME_DIR}/Game.dll AND EXISTS ${G3_GAME_DIR}/Engine.dll)
  add_test(NAME StaleEntityGuardLogic COMMAND StaleEntityGuardLogicTest ${G3_GAME_DIR}/Script.dll ${G3_GAME_DIR}/Game.dll ${G3_GAME_DIR}/Engine.dll)
else()
  message(STATUS "G3_GAME_DIR has no Script.dll/Game.dll/Engine.dll: the test checks the logic only")
  add_test(NAME StaleEntityGuardLogic COMMAND StaleEntityGuardLogicTest)
endif()
