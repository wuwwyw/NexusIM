cmake_minimum_required(VERSION 3.16)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE BOOL "Export compiler commands for clangd")
project(NexusIM LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

find_package(spdlog CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(cpr CONFIG REQUIRED)
find_package(Threads REQUIRED)
find_package(Protobuf REQUIRED)
find_package(etcd-cpp-api CONFIG REQUIRED)
find_package(gflags CONFIG REQUIRED)

include(cmake/NexusJson.cmake)

add_subdirectory(Chat_sys/Code/Server/common)
add_subdirectory(Chat_sys/Code/Server/proto)
add_subdirectory(Chat_sys/Code/Server/speech)
add_subdirectory(Chat_sys/Code/Server/user)
add_subdirectory(Chat_sys/Code/Server/file)
# add_subdirectory(Chat_sys/Code/Server/friend)
# add_subdirectory(Chat_sys/Code/Server/message)
# add_subdirectory(Chat_sys/Code/Server/transmit)
# add_subdirectory(Chat_sys/Code/Server/getway)
add_subdirectory(Chat_sys/Code/Server/odb)


# add_library(nexus_im_common INTERFACE)
# target_compile_features(nexus_im_common INTERFACE cxx_std_17)
# target_include_directories(nexus_im_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
# target_link_libraries(nexus_im_common INTERFACE spdlog::spdlog)

# add_library(nexus_im_http INTERFACE)
# target_link_libraries(nexus_im_http INTERFACE nexus_im_common nexus_json cpr::cpr)

# set(SERVER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Chat_sys/Code/Server")
# set(NEXUS_RPC_DIR "${SERVER_DIR}/common/NexusRPC")

# add_library(nexus_rpc SHARED "${NEXUS_RPC_DIR}/NexusRPC/proto/rpc.pb.cc")
# target_compile_features(nexus_rpc PUBLIC cxx_std_17)
# target_include_directories(nexus_rpc PUBLIC
#     "${NEXUS_RPC_DIR}"
#     ${ETCD_CPP_INCLUDE_DIRS}
# )
# target_link_libraries(nexus_rpc PUBLIC
#     nexus_im_common
#     Threads::Threads
#     protobuf::libprotobuf
#     etcd-cpp-api
# )
# set_target_properties(nexus_rpc PROPERTIES
#     LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/NexusRPC"
# )

# option(NEXUS_RPC_BUILD_EXAMPLES "Build NexusRPC examples" OFF)
# if(NEXUS_RPC_BUILD_EXAMPLES)
#     add_subdirectory("${NEXUS_RPC_DIR}/examples/echo" NexusRPC/examples/echo)
# endif()

# add_library(speech_proto STATIC "${SERVER_DIR}/proto/speech.pb.cc")
# target_link_libraries(speech_proto PUBLIC protobuf::libprotobuf)

# add_executable(speech_server "${SERVER_DIR}/speech/source/Speech_Server.cpp")
# target_link_libraries(speech_server PRIVATE nexus_rpc speech_proto nexus_im_http OpenSSL::Crypto)
