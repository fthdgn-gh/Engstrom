# glbench (glbench.c): what a draw costs through vitaGL. Built by
# tools/vita/build_glbench.sh with vitaGL from VitaSDK.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(engstrom_vita_glbench C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

add_executable(glbench glbench.c)
target_compile_options(glbench PRIVATE -O2 -Wall)
target_link_libraries(glbench PRIVATE vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub
                                      SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceCtrl_stub SceAppMgr_stub
                                      SceAppUtil_stub SceCommonDialog_stub SceSysmodule_stub SceIofilemgr_stub
                                      SceKernelThreadMgr_stub SceLibKernel_stub SceRazorCapture_stub stdc++ m)
set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")
vita_create_self(glbench.self glbench)
vita_create_vpk(glbench.vpk ENGS90030 glbench.self VERSION 01.00 NAME "Engstrom glbench")
