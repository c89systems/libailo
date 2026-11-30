if(NOT AILO_BUILD_TESTS OR NOT AILO_TARGET_ID STREQUAL "x86_64-linux-musl")
  message(FATAL_ERROR "AILO_TEST_KNURL requires the x86_64-linux-musl test build")
endif()

add_executable(ailo_knurl_bearer_fixture tests/knurl_bearer_fixture.c)
ailo_c89_target(ailo_knurl_bearer_fixture)
target_link_libraries(ailo_knurl_bearer_fixture PRIVATE knurl::static)
target_link_options(ailo_knurl_bearer_fixture PRIVATE -static)
add_test(NAME knurl-bearer COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_knurl_bearer.sh"
  $<TARGET_FILE:ailo_knurl_bearer_fixture> "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_READELF}")
set_tests_properties(knurl-bearer PROPERTIES TIMEOUT 25 LABELS "server;integration")
