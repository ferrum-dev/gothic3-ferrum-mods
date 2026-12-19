cmake_minimum_required(VERSION 3.16...3.24)

project(AlwaysSteal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_AlwaysSteal SHARED)
target_link_libraries(Script_AlwaysSteal PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_AlwaysSteal)
target_sources(Script_AlwaysSteal PRIVATE Script_AlwaysSteal.cpp AlwaysStealLogic.h)

# Offline unit test of the logic (no SDK, runs outside the game); also checks the game's Script_Game.dll.
enable_testing()
add_executable(AlwaysStealLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/tests/AlwaysStealLogicTest.cpp)
target_include_directories(AlwaysStealLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(AlwaysStealLogicTest PRIVATE /EHsc /W4)
set_target_properties(AlwaysStealLogicTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
set(G3_GAME_DIR "$ENV{G3_GAME_DIR}" CACHE PATH "Gothic 3 folder (for the Script_Game.dll check of the test)")
if(EXISTS ${G3_GAME_DIR}/scripts/Script_Game.dll)
  add_test(NAME AlwaysStealLogic COMMAND AlwaysStealLogicTest ${G3_GAME_DIR}/scripts/Script_Game.dll)
else()
  message(STATUS "G3_GAME_DIR has no scripts/Script_Game.dll: the test checks the logic only")
  add_test(NAME AlwaysStealLogic COMMAND AlwaysStealLogicTest)
endif()
