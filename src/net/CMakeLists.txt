# Net: getting mods from the internet (docs/port/modding.md, "Getting mods"):
# HTTPS over the target's sockets with Mbed TLS, the catalogs, the installer.
# The LAN game's UDP datagrams (docs/formats/network.md).

add_library(engstrom_net STATIC
    catalog.cpp
    https.cpp
    lan/lan_packets.cpp
    lan/lan_session.cpp
    lan/lan_session_race.cpp
    lan/lan_transport.cpp
    lan/remote_car.cpp
    lan/session_messages.cpp
    mod_installer.cpp
    network.cpp
    online/accounts.cpp
    online/availability.cpp
    online/friends.cpp
    online/gamespy.cpp
    online/hosting_reports.cpp
    online/http_get.cpp
    online/matchmaking.cpp
    online/nat_negotiation.cpp
    online/online_login.cpp
    online/online_network.cpp
    online/online_play.cpp
    online/online_stats.cpp
    online/server_list.cpp
    online/stats_report.cpp
    online/stats_connection.cpp
    online/game_search.cpp
    sha256.cpp
    tcp_stream.cpp
    udp_socket.cpp
)
target_include_directories(engstrom_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_net PUBLIC engstrom_core PRIVATE mbedtls mbedx509 mbedcrypto)
if(WIN32)
    target_link_libraries(engstrom_net PRIVATE ws2_32)
endif()
target_compile_options(engstrom_net PRIVATE ${ENGSTROM_WARNINGS})
