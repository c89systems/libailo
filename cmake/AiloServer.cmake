if(NOT AILO_TARGET_ID STREQUAL "x86_64-linux-musl")
  message(FATAL_ERROR "The standalone server and libknurl tests require x86_64-linux-musl")
endif()

set(server_lock "${CMAKE_CURRENT_LIST_DIR}/server-dependencies.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${server_lock}")
file(READ "${server_lock}" server_pins)
string(JSON knurl_pin GET "${server_pins}" libknurl version)
string(REGEX REPLACE "^v" "" knurl_version "${knurl_pin}")
set(knurl_sdk "${AILO_DEPENDENCY_ROOT}/libknurl/install")
set(knurl_DIR "${knurl_sdk}/lib/cmake/knurl")
find_package(knurl "${knurl_version}" EXACT CONFIG REQUIRED COMPONENTS static
  PATHS "${knurl_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

if(AILO_BUILD_SERVER)
  if(NOT TARGET ailo_static)
    message(FATAL_ERROR "The standalone ailo server requires the static SDK target")
  endif()
  add_executable(ailo_server server/main.cpp server/http.cpp)
  set_target_properties(ailo_server PROPERTIES OUTPUT_NAME ailo)
  target_compile_features(ailo_server PRIVATE cxx_std_17)
  target_compile_options(ailo_server PRIVATE -Wall -Wextra -Wpedantic -Werror)
  target_link_libraries(ailo_server PRIVATE ailo_static knurl::static OpenSSL::Crypto)
  target_link_options(ailo_server PRIVATE -static)
  if(AILO_INSTALL)
    install(TARGETS ailo_server RUNTIME DESTINATION bin COMPONENT ailo-server)
    install(FILES "${server_lock}" DESTINATION share/ailo COMPONENT ailo-server)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/install/dependencies.json"
      DESTINATION share/ailo RENAME sdk-dependencies.json COMPONENT ailo-server)
    install(FILES LICENSE server/README.md DESTINATION share/doc/ailo-server COMPONENT ailo-server)
    install(DIRECTORY "${knurl_sdk}/share/licenses/knurl/"
      DESTINATION share/ailo/licenses/knurl COMPONENT ailo-server)

    set(cpkt_doc "${AILO_DEPENDENCY_ROOT}/cpkt/install/share/doc/cpkt/core")
    install(FILES "${cpkt_doc}/LICENSE" DESTINATION share/ailo/licenses/cpkt COMPONENT ailo-server)
    foreach(dependency curl nghttp2 libssh2 libxml2 openssl zlib)
      install(FILES "${cpkt_doc}/third_party/${dependency}/LICENSE"
        DESTINATION "share/ailo/licenses/cpkt/${dependency}" COMPONENT ailo-server)
    endforeach()
    set(misc_doc "${AILO_DEPENDENCY_ROOT}/cpktmisc/install/share/doc/cpkt/misc")
    install(FILES "${misc_doc}/LICENSE"
      DESTINATION share/ailo/licenses/cpktmisc COMPONENT ailo-server)
    install(FILES "${misc_doc}/third_party/libffi/LICENSE"
      DESTINATION share/ailo/licenses/cpktmisc/libffi COMPONENT ailo-server)
    foreach(dependency lockdc liblql lonejson pslog)
      set(doc "lib${dependency}")
      if(dependency STREQUAL "liblql")
        set(doc liblql)
      endif()
      install(FILES "${AILO_DEPENDENCY_ROOT}/${dependency}/install/share/doc/${doc}/LICENSE"
        DESTINATION "share/ailo/licenses/${doc}" COMPONENT ailo-server)
    endforeach()
  endif()
endif()
