find_package(gflags CONFIG REQUIRED)

add_executable(UserTable_test test/UserTable_test.cpp)
target_link_libraries(UserTable_test PRIVATE user_odb nexus_im_common ${GFLAGS_LIBRARIES})

add_executable(ESUser_test test/ESUser_test.cpp)
target_link_libraries(ESUser_test PRIVATE user_odb nexus_im_common nexus_json cpr::cpr)
