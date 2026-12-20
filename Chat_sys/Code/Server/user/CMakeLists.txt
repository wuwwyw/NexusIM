find_package(PkgConfig REQUIRED)
pkg_check_modules(REDISPP REQUIRED IMPORTED_TARGET redis++)


find_package(darabonba_core CONFIG REQUIRED)
find_package(alibabacloud_credentials CONFIG REQUIRED)
find_package(alibabacloud_open_api_v2 CONFIG REQUIRED)
find_package(alibabacloud_dypnsapi20170525 CONFIG REQUIRED)


add_executable(User_Server src/User_Server.cpp)

target_link_libraries(User_Server PRIVATE
    user_odb
    nexus_im_common
    nexus_rpc
    user_proto
    file_proto
    nexus_aliyun_json
    cpr::cpr
    OpenSSL::Crypto
    PkgConfig::REDISPP
    alibabacloud_dypnsapi20170525::alibabacloud_dypnsapi20170525
)

add_executable(UserTable_test test/UserTable_test.cpp)

target_link_libraries(UserTable_test PRIVATE
    user_odb
    nexus_im_common
    ${GFLAGS_LIBRARIES}
)

add_executable(ESUser_test test/ESUser_test.cpp)

target_link_libraries(ESUser_test PRIVATE
    user_odb
    nexus_im_common
    nexus_json
    cpr::cpr
)