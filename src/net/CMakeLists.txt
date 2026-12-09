# Net: getting mods from the internet (docs/port/modding.md, "Getting mods"):
# HTTPS over the target's sockets with Mbed TLS, the catalogs, the installer.

add_library(engstrom_net STATIC
    catalog.cpp
    https.cpp
    mod_installer.cpp
    network.cpp
    sha256.cpp
)
target_include_directories(engstrom_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_net PUBLIC engstrom_core PRIVATE mbedtls mbedx509 mbedcrypto)
if(WIN32)
    target_link_libraries(engstrom_net PRIVATE ws2_32)
endif()
target_compile_options(engstrom_net PRIVATE ${ENGSTROM_WARNINGS})
