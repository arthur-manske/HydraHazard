cmake_minimum_required(VERSION 3.16)
project(hydrahazard C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(_POSIX_C_SOURCE=200809L)
include_directories(libhydrahazardfmt/include)

add_library(hydrahazardfmt STATIC
    libhydrahazardfmt/src/compression/lzx.c
    libhydrahazardfmt/src/compression/lfs.c
    libhydrahazardfmt/src/archive/pack.c
    libhydrahazardfmt/src/archive/udas.c
    libhydrahazardfmt/src/compression/yz2.c
    libhydrahazardfmt/src/compression/yz2_decoder.c
)

target_include_directories(hydrahazardfmt PRIVATE refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2)

add_executable(lfsx tools/lfs/lfsx.c)
target_link_libraries(lfsx hydrahazardfmt)

add_executable(yz2cli tools/yz2/yz2cli.c)
target_link_libraries(yz2cli hydrahazardfmt)

add_executable(packcli tools/pack/packcli.c)
target_link_libraries(packcli hydrahazardfmt)

add_executable(udascli tools/udas/udascli.c)
target_link_libraries(udascli hydrahazardfmt)

install(TARGETS lfsx yz2cli packcli udascli DESTINATION bin)
