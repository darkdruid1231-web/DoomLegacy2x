set(SRC_FILES
n_interface.cpp
n_connection.cpp
n_netfil.cpp
n_netrepair.cpp
n_netwait.cpp
n_mserv.cpp
sv_main.cpp
sv_cmds.cpp
cl_main.cpp
EnetNetworkAdapter.cpp
)

add_library(net STATIC ${SRC_FILES})

target_include_directories(net PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
