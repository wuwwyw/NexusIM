set(PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR})

function(add_proto name) 
    set(dep_files, "")
    set(dep_libs, "")

    foreach(dep IN LISTS ARGN)
        list(APPEND dep_files ${PROTO_DIR}/${dep}.proto)
        list(APPEND dep_libs ${dep}_proto)
    endforeach()

    add_custom_command(
        OUTPUT
            ${OUTPUT_DIR}/${name}.pb.cc
            ${OUTPUT_DIR}/${name}.pb.h

        COMMAND 
            protobuf::protoc
            --experimental_allow_proto3_optional
            --cpp_out=${OUTPUT_DIR}
            --proto_path=${PROTO_DIR}
            ${PROTO_DIR}/${name}.proto
            
        DEPENDS 
            ${PROTO_DIR}/${name}.proto
            ${dep_files}
            protobuf::protoc

        COMMENT "Generating ${name}.proto"
        VERBATIM
    )

    add_library(${name}_proto SHARED ${OUTPUT_DIR}/${name}.pb.cc ${OUTPUT_DIR}/${name}.pb.h)
    target_include_directories(${name}_proto PUBLIC ${OUTPUT_DIR})
    target_link_libraries(${name}_proto PUBLIC
        protobuf::libprotobuf
        ${dep_libs}
    )   

endfunction()

add_proto(base)
add_proto(speech)
add_proto(user base)
add_proto(file base)
add_proto(friend base)
add_proto(message base)
add_proto(notify base)
add_proto(transmit base)
