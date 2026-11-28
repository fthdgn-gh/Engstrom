# vglcheck (vglcheck.cpp): Engstrom's shaders through vitaGL, with VitaSDK's
# own SDL3 beside it. Built by tools/vita/build_vglcheck.sh.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(engstrom_vita_vglcheck CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
find_package(SDL3 REQUIRED CONFIG)

add_executable(vglcheck vglcheck.cpp)
set_target_properties(vglcheck PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(vglcheck PRIVATE -O2 -Wall)
target_link_libraries(vglcheck PRIVATE SDL3::SDL3 vitaGL vitashark SceShaccCgExt mathneon taihen_stub
                                       SceShaccCg_stub SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceCtrl_stub
                                       SceAppMgr_stub SceAppUtil_stub SceCommonDialog_stub SceSysmodule_stub
                                       SceIofilemgr_stub SceKernelThreadMgr_stub SceLibKernel_stub
                                       SceRazorCapture_stub m)
set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")
vita_create_self(vglcheck.self vglcheck)
vita_create_vpk(vglcheck.vpk ENGS90040 vglcheck.self VERSION 01.00 NAME "Engstrom vglcheck")
