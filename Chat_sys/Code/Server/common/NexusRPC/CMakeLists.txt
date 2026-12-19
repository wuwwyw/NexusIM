set(PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/NexusRPC/proto)
set(OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR})

add_custom_command(
    OUTPUT
        ${OUTPUT_DIR}/rpc.pb.h
        ${OUTPUT_DIR}/rpc.pb.cc

    COMMAND 
        protobuf::protoc
        --cpp_out=${OUTPUT_DIR}
        --proto_path=${PROTO_DIR}
        ${PROTO_DIR}/rpc.proto

    DEPENDS
        ${PROTO_DIR}/rpc.proto
        protobuf::protoc

    COMMENT "Generating rpc.proto"
    VERBATIM
)

add_library(nexus_rpc SHARED ${OUTPUT_DIR}/rpc.pb.h ${OUTPUT_DIR}/rpc.pb.cc)
target_include_directories(nexus_rpc PUBLIC
    ${OUTPUT_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${ETCD_CPP_INCLUDE_DIRS}
)

target_link_libraries(nexus_rpc PUBLIC
    nexus_im_common
    Threads::Threads
    protobuf::libprotobuf
    etcd-cpp-api
)

option(NEXUS_RPC_BUILD_EXAMPLES "Build NexusRPC examples" OFF)

if(NEXUS_RPC_BUILD_EXAMPLES)
    add_subdirectory(examples/echo)
endif()