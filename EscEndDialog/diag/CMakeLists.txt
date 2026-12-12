cmake_minimum_required(VERSION 3.16...3.24)

project(EscEndDialogDiag LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Gothic 3 SDK (georgeto/gothic3sdk), by default the sibling folder G3-setup\EscEndDialog\gothic3sdk.
set(G3SDK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../gothic3sdk CACHE PATH "Path to the georgeto/gothic3sdk checkout")
add_subdirectory(${G3SDK_DIR} ${CMAKE_BINARY_DIR}/gothic3sdk)
include(${G3SDK_DIR}/cmake/Setup.cmake)

add_library(Script_EscEndDialogDiag SHARED)
target_link_libraries(Script_EscEndDialogDiag PRIVATE g3sdk::SDK)
target_gothic_script_options(Script_EscEndDialogDiag)
target_sources(Script_EscEndDialogDiag PRIVATE Script_EscEndDialogDiag.cpp)
