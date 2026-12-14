cmake_minimum_required(VERSION 3.16...3.24)

project(QuestMarkersDiag LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_QuestMarkersDiag SHARED)
target_link_libraries(Script_QuestMarkersDiag PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_QuestMarkersDiag)
target_sources(Script_QuestMarkersDiag PRIVATE Script_QuestMarkersDiag.cpp QuestMarkersDiagLogic.h)

# Offline unit test of QuestMarkersDiagLogic.h (no SDK, runs outside the game): ctest -C Release
enable_testing()
add_executable(QuestMarkersDiagLogicTest tests/QuestMarkersDiagLogicTest.cpp)
target_include_directories(QuestMarkersDiagLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(QuestMarkersDiagLogicTest PRIVATE /EHsc /W4)
set_target_properties(QuestMarkersDiagLogicTest PROPERTIES
  OUTPUT_NAME QuestMarkersDiag_LogicTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
add_test(NAME QuestMarkersDiagLogic COMMAND QuestMarkersDiagLogicTest)
