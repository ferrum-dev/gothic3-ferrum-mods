cmake_minimum_required(VERSION 3.16...3.24)

project(QuestMarkers LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_QuestMarkers SHARED)
target_link_libraries(Script_QuestMarkers PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_QuestMarkers)
target_sources(Script_QuestMarkers PRIVATE Script_QuestMarkers.cpp)
target_compile_options(Script_QuestMarkers PRIVATE /utf-8)
target_link_libraries(Script_QuestMarkers PRIVATE windowscodecs ole32 oleaut32)

# --- hot reload (development only) -----------------------------------------------------------------------------------
# QuestMarkers.core.dll: the same source without hooks (QM_CORE); after each build it is copied to
# <game>\scripts\QuestMarkersDev\, where the dev loader picks it up within a second.
# Script_QuestMarkers.dll in build\dev: the loader, installed instead of the single DLL while developing.
# These targets are made only when G3_GAME_DIR is a Gothic 3 folder (Gothic3.exe in it), so a build of a plain
# source checkout never writes outside its build folder.
set(G3_GAME_DIR "$ENV{G3_GAME_DIR}" CACHE PATH "Gothic 3 folder (-DG3_GAME_DIR=... or the G3_GAME_DIR environment variable)")
if(NOT EXISTS ${G3_GAME_DIR}/Gothic3.exe)
  message(STATUS "G3_GAME_DIR has no Gothic3.exe: hot reload targets skipped (release DLL and tests only)")
else()

add_library(QuestMarkersCore SHARED)
target_link_libraries(QuestMarkersCore PRIVATE g3sdk::SDK)
target_gothic_script_options(QuestMarkersCore)
target_sources(QuestMarkersCore PRIVATE Script_QuestMarkers.cpp)
target_compile_definitions(QuestMarkersCore PRIVATE QM_CORE)
target_compile_options(QuestMarkersCore PRIVATE /utf-8)
target_link_libraries(QuestMarkersCore PRIVATE windowscodecs ole32 oleaut32)
set_target_properties(QuestMarkersCore PROPERTIES OUTPUT_NAME QuestMarkers.core
                      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dev)
# 1.13.54: the core goes into the running game right away, so its null checks are tested first; a FAIL stops the copy
add_custom_command(TARGET QuestMarkersCore POST_BUILD
                   COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/Test-KeyboardNullCheck.ps1
                           -Dll $<TARGET_FILE:QuestMarkersCore>
                   COMMAND ${CMAKE_COMMAND} -E make_directory ${G3_GAME_DIR}/scripts/QuestMarkersDev
                   COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:QuestMarkersCore>
                           ${G3_GAME_DIR}/scripts/QuestMarkersDev/QuestMarkers.core.dll)

add_library(QuestMarkersLoader SHARED)
target_link_libraries(QuestMarkersLoader PRIVATE g3sdk::SDK)
target_gothic_script_options(QuestMarkersLoader)
target_sources(QuestMarkersLoader PRIVATE QuestMarkersLoader.cpp)
target_compile_options(QuestMarkersLoader PRIVATE /utf-8)
set_target_properties(QuestMarkersLoader PROPERTIES OUTPUT_NAME Script_QuestMarkers
                      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/dev)
endif()

# --- offline unit test of QuestMarkersLogic.h (no SDK) ---------------------------------------------------------------
enable_testing()
add_executable(QuestMarkersLogicTest tests/QuestMarkersLogicTest.cpp)
set_target_properties(QuestMarkersLogicTest PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
target_compile_options(QuestMarkersLogicTest PRIVATE /utf-8)
add_test(NAME QuestMarkersLogic COMMAND QuestMarkersLogicTest)

# 1.13.53: the release DLL checks every GetKeyboard result for null (the engine keyboard is gone while the game
# closes). Build Script_QuestMarkers before ctest; it is not copied into the game (QuestMarkersCore is).
add_test(NAME QuestMarkersKeyboardNullCheck
         COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/Test-KeyboardNullCheck.ps1
                 -Dll $<TARGET_FILE:Script_QuestMarkers>)
