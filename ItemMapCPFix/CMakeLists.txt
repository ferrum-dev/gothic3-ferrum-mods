cmake_minimum_required(VERSION 3.16...3.24)

project(ItemMapCPFix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_ItemMapCPFix SHARED)
target_link_libraries(Script_ItemMapCPFix PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_ItemMapCPFix)
target_sources(Script_ItemMapCPFix PRIVATE ItemMapCPFixLogic.h Script_ItemMapCPFix.cpp)

# Offline unit test of ItemMapCPFixLogic.h (no SDK, runs outside the game): ctest -C Release
enable_testing()
add_executable(ItemMapCPFixLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/tests/ItemMapCPFixLogicTest.cpp)
target_include_directories(ItemMapCPFixLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(ItemMapCPFixLogicTest PRIVATE /EHsc /W4)
set_target_properties(ItemMapCPFixLogicTest PROPERTIES
  OUTPUT_NAME ItemMapCPFix_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
add_test(NAME ItemMapCPFixLogic COMMAND ItemMapCPFixLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../..)
