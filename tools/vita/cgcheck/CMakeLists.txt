# cgcheck (cgcheck.c): which Cg shaders the Vita's compiler takes. Built by
# tools/vita/build_cgcheck.sh with the compiler wrapper (vitaShaRK) from
# VitaSDK.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(engstrom_vita_cgcheck C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

add_executable(cgcheck cgcheck.c)
target_compile_options(cgcheck PRIVATE -O2 -Wall)
target_link_libraries(cgcheck PRIVATE vitashark SceShaccCgExt taihen_stub SceShaccCg_stub SceSysmem_stub
                                      SceIofilemgr_stub SceKernelThreadMgr_stub SceLibKernel_stub m)
set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")
vita_create_self(cgcheck.self cgcheck)
vita_create_vpk(cgcheck.vpk ENGS90020 cgcheck.self VERSION 01.00 NAME "Engstrom cgcheck")
