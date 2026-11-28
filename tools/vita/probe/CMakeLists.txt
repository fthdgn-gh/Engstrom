# The Vita probe (probe.cpp): two VPKs, the default memory budget and the
# extended one (ATTRIBUTE2=12). Build with tools/vita/build_probe.sh.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(NOT DEFINED ENV{VITASDK})
        message(FATAL_ERROR "VITASDK is not set (the VitaSDK install folder)")
    endif()
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()

project(engstrom_vita_probe CXX C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL3 REQUIRED CONFIG)

# name: the target; title: the LiveArea title ID; extended: the bigger budget.
function(probe name title label extended)
    add_executable(${name} probe.cpp)
    target_compile_options(${name} PRIVATE -O2 -Wall)
    # pthread whole: libstdc++ turns threads on only when pthread_key_create
    # is linked in (__gthread_active_p); a plain -lpthread leaves it out.
    target_link_libraries(${name} PRIVATE SDL3::SDL3-static -Wl,--whole-archive pthread -Wl,--no-whole-archive
                                          ScePower_stub SceKernelDmacMgr_stub)
    # vita_create_vpk reads VITA_MKSFOEX_FLAGS; set here, it holds for this probe only.
    set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1")
    if(extended)
        target_compile_definitions(${name} PRIVATE PROBE_EXTENDED_MEMORY=1)
        set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
    endif()
    vita_create_self(${name}.self ${name})
    vita_create_vpk(${name}.vpk ${title} ${name}.self VERSION 01.00 NAME "${label}")
endfunction()

probe(engstrom-probe ENGS90001 "Engstrom probe" OFF)
probe(engstrom-probe-ext ENGS90002 "Engstrom probe (ext mem)" ON)
