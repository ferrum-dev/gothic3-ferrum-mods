cmake_minimum_required(VERSION 3.16...3.24)

project(QuickSleepDiag LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK, shared with EscEndDialog (G3-setup\EscEndDialog\gothic3sdk).
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../EscEndDialog/gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_QuickSleepDiag SHARED)
target_link_libraries(Script_QuickSleepDiag PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_QuickSleepDiag)
target_sources(Script_QuickSleepDiag PRIVATE Script_QuickSleepDiag.cpp)
