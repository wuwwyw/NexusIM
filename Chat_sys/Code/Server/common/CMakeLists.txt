add_library(nexus_im_common INTERFACE)

target_include_directories(nexus_im_common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(nexus_im_common INTERFACE
    NEXUSIM_DEFAULT_ENV_FILE="${PROJECT_SOURCE_DIR}/.env"
)
target_link_libraries(nexus_im_common INTERFACE spdlog::spdlog)

add_subdirectory(NexusRPC)
