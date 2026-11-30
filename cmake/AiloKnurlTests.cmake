if(NOT AILO_BUILD_TESTS OR NOT AILO_TARGET_ID STREQUAL "x86_64-linux-musl")
  message(FATAL_ERROR "AILO_TEST_KNURL requires the x86_64-linux-musl test build")
endif()

set(server_lock "${CMAKE_CURRENT_LIST_DIR}/server-dependencies.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${server_lock}")
file(READ "${server_lock}" server_pins)
string(JSON knurl_pin GET "${server_pins}" libknurl version)
string(REGEX REPLACE "^v" "" knurl_version "${knurl_pin}")
set(knurl_DIR "${AILO_DEPENDENCY_ROOT}/libknurl/install/lib/cmake/knurl")
find_package(knurl "${knurl_version}" EXACT CONFIG REQUIRED COMPONENTS static
  PATHS "${knurl_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

add_executable(ailo_knurl_bearer_fixture tests/knurl_bearer_fixture.c)
ailo_c89_target(ailo_knurl_bearer_fixture)
target_link_libraries(ailo_knurl_bearer_fixture PRIVATE knurl::static)
target_link_options(ailo_knurl_bearer_fixture PRIVATE -static)
add_test(NAME knurl-bearer COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_knurl_bearer.sh"
  $<TARGET_FILE:ailo_knurl_bearer_fixture> "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_READELF}")
set_tests_properties(knurl-bearer PROPERTIES TIMEOUT 25 LABELS "server;integration")
