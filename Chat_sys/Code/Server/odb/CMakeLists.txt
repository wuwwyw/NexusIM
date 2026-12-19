function(add_odb name)
    set(ODB_DIR ${CMAKE_CURRENT_SOURCE_DIR})
    set(OUTODB_DIR ${CMAKE_CURRENT_BINARY_DIR}/${name}_odb)

    add_custom_command(
        OUTPUT
            ${OUTODB_DIR}/${name}-odb.cxx
            ${OUTODB_DIR}/${name}-odb.hxx
            ${OUTODB_DIR}/${name}-odb.ixx
            ${OUTODB_DIR}/${name}.sql

        COMMAND
            ${CMAKE_COMMAND} -E make_directory ${OUTODB_DIR}

        COMMAND
            /usr/local/bin/odb
            -d mysql
            --std c++17
            --generate-query
            --generate-schema
            --output-dir ${OUTODB_DIR}
            ${ODB_DIR}/${name}.hxx

        DEPENDS
            ${ODB_DIR}/${name}.hxx
        COMMENT "Generating ${name}-odb"
        VERBATIM
    )

    add_library(${name}_odb SHARED ${OUTODB_DIR}/${name}-odb.cxx)

    target_include_directories(${name}_odb PUBLIC ${ODB_DIR} ${OUTODB_DIR})
    target_link_libraries(${name}_odb PUBLIC
        /usr/local/lib/libodb-mysql.so
        /usr/local/lib/libodb.so
    )

endfunction()

add_odb(user)