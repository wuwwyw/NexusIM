add_executable(File_Server src/File_server.cpp)

target_link_libraries(File_Server PRIVATE
    nexus_rpc
    file_proto
    nexus_json
)

option(File_test_BUILD_EXAMPLES "Build File_test examples" ON)

if (File_test_BUILD_EXAMPLES)
    add_executable(File_test test/File_test.cpp)

    target_link_libraries(File_test PRIVATE
        nexus_rpc
        file_proto
    )
endif()