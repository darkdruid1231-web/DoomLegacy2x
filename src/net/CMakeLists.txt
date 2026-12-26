set(SRC_FILES
n_interface.cpp
n_connection.cpp
n_netfil.cpp
n_netrepair.cpp
n_netwait.cpp
n_migrate.cpp
n_probe.cpp
n_mserv.cpp
sv_main.cpp
sv_cmds.cpp
cl_main.cpp
EnetNetworkAdapter.cpp
)

add_library(net STATIC ${SRC_FILES})
# Winsock (sockets, getaddrinfo, htons) is a separate library on Windows.
if(WIN32)
  target_link_libraries(net PUBLIC ws2_32)
endif()

target_include_directories(net PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
