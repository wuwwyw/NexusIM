add_executable(Speech_Server src/Speech_Server.cpp)

target_link_libraries(Speech_Server PRIVATE
    nexus_rpc
    speech_proto
    nexus_json
    cpr::cpr
    OpenSSL::Crypto
)

option(Speech_test_BUILD_EXAMPLES "Build Speech_test examples" ON)

if(Speech_test_BUILD_EXAMPLES)
    add_executable(Speech_test test/Speech_test.cpp)

    target_link_libraries(Speech_test PRIVATE
        nexus_rpc
        speech_proto
    )
endif()