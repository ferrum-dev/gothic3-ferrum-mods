cmake_minimum_required(VERSION 3.16...3.24)

project(ResistanceHUD LANGUAGES CXX)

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

add_library(Script_ResistanceHUD SHARED)
target_link_libraries(Script_ResistanceHUD PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_ResistanceHUD)
target_include_directories(Script_ResistanceHUD PRIVATE ${SCRIPTSMENU_API_DIR})
target_sources(Script_ResistanceHUD PRIVATE Script_ResistanceHUD.cpp ResistanceHudLogic.h ResistanceHudMenu.h Version.h
               Script_ResistanceHUD.rc ${SCRIPTSMENU_API_DIR}/ScriptsMenuApi.h)

# Offline unit test of the logic (no SDK, runs outside the game).
add_executable(ResistanceHudLogicTest ${CMAKE_CURRENT_SOURCE_DIR}/../tests/ResistanceHudLogicTest.cpp)
target_include_directories(ResistanceHudLogicTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${SCRIPTSMENU_API_DIR})
target_compile_options(ResistanceHudLogicTest PRIVATE /EHsc)
set_target_properties(ResistanceHudLogicTest PROPERTIES
  OUTPUT_NAME ResistanceHUD_UnitTest
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

# ctest -C Release
enable_testing()
add_test(NAME ResistanceHudLogic COMMAND ResistanceHudLogicTest)

# 1.2.0: both NewBalance builds are checked in the game folder's Union+ mods (signature found exactly once)
set(RH_TR_DLL "$ENV{G3_GAME_DIR}/Union+ v1.8.2/Mods/Y_05_TotalRebalance/ScriptFiles/scripts/Script_NewBalance.dll")
set(RH_Y01_DLL "$ENV{G3_GAME_DIR}/Union+ v1.8.2/Mods/Y_01_NewBalance/ScriptFiles/scripts/Script_NewBalance.dll")
if(EXISTS "${RH_TR_DLL}" AND EXISTS "${RH_Y01_DLL}")
  add_test(NAME ResistanceHudRealDlls COMMAND ResistanceHudLogicTest "${RH_TR_DLL}" "${RH_Y01_DLL}")
endif()

# 1.1.1: the built DLL checks every GetKeyboard result for null (the engine keyboard is gone while the game closes)
add_test(NAME ResistanceHudDllCheck
         COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/../tests/Test-ResistanceHUD.ps1
                 -Dll $<TARGET_FILE:Script_ResistanceHUD>)
