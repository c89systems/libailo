foreach(kind static shared)
  if(TARGET ailo_${kind})
    add_executable(ailo_speech_${kind}_test tests/speech.c)
    target_link_libraries(ailo_speech_${kind}_test PRIVATE ailo_${kind} Threads::Threads)
    ailo_c89_target(ailo_speech_${kind}_test)
    ailo_local_executable(ailo_speech_${kind}_test)
    add_test(NAME speech-c89-${kind} COMMAND ailo_speech_${kind}_test)
    set_tests_properties(speech-c89-${kind} PROPERTIES TIMEOUT 20 LABELS "unit;speech")
  endif()
endforeach()

if(AILO_BUILD_STATIC)
  add_executable(ailo_model_fixture tests/model_fixture.cpp)
  target_link_libraries(ailo_model_fixture PRIVATE llama ggml)
  target_compile_features(ailo_model_fixture PRIVATE cxx_std_17)
  target_compile_options(ailo_model_fixture PRIVATE -Wall -Wextra -Wpedantic -Werror)
  ailo_local_executable(ailo_model_fixture)
  set(model "${CMAKE_CURRENT_BINARY_DIR}/model-fixtures/tiny-llama.gguf")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/model-fixtures")
  add_test(NAME model-fixture COMMAND "${CMAKE_COMMAND}"
    "-DAILO_FIXTURE_WRITER=$<TARGET_FILE:ailo_model_fixture>" "-DAILO_MODEL_FIXTURE=${model}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_model_fixture.cmake")
  set_tests_properties(model-fixture PROPERTIES TIMEOUT 30 FIXTURES_SETUP model-gguf)

  add_executable(ailo_model_test tests/model.c)
  target_link_libraries(ailo_model_test PRIVATE ailo_static)
  ailo_c89_target(ailo_model_test)
  ailo_local_executable(ailo_model_test)
  add_test(NAME model-c89-cpu COMMAND ailo_model_test "${model}")
  set_tests_properties(model-c89-cpu PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED model-gguf)

  add_executable(ailo_openai_requests_test tests/openai_requests.cpp)
  target_include_directories(ailo_openai_requests_test PRIVATE src)
  target_link_libraries(ailo_openai_requests_test PRIVATE ailo_static llama lonejson::lonejson_static)
  target_compile_features(ailo_openai_requests_test PRIVATE cxx_std_17)
  target_compile_options(ailo_openai_requests_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
  ailo_local_executable(ailo_openai_requests_test)
  add_test(NAME openai-requests COMMAND ailo_openai_requests_test "${model}")
  set_tests_properties(openai-requests PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED model-gguf)

  add_executable(ailo_model_download_driver tests/model_download_driver.cpp)
  target_include_directories(ailo_model_download_driver PRIVATE src)
  target_link_libraries(ailo_model_download_driver PRIVATE ailo_static)
  target_compile_features(ailo_model_download_driver PRIVATE cxx_std_17)
  target_compile_options(ailo_model_download_driver PRIVATE -Wall -Wextra -Wpedantic -Werror)
  ailo_local_executable(ailo_model_download_driver)
  add_test(NAME model-download COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_model_download.sh"
    "$<TARGET_FILE:ailo_model_download_driver>" "${model}" "$<TARGET_FILE:ailo_model_test>" "${Python3_EXECUTABLE}")
  set_tests_properties(model-download PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED model-gguf)
endif()

if(NOT CMAKE_CROSSCOMPILING AND "$ENV{AILO_TEST_DARWIN_TRAINED}" STREQUAL "1")
  set(audio "${CMAKE_CURRENT_BINARY_DIR}/speech-files")
  add_test(NAME speech-file-fixtures COMMAND "${CMAKE_COMMAND}"
    "-DAILO_TEST_AUDIO_DIR=${audio}" "-DAILO_TEST_PYTHON=${Python3_EXECUTABLE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_speech_files.cmake")
  set_tests_properties(speech-file-fixtures PROPERTIES TIMEOUT 900 FIXTURES_SETUP speech-files)
  if(AILO_BUILD_SHARED)
    set(speech_test ailo_speech_shared_test)
  else()
    set(speech_test ailo_speech_static_test)
  endif()
  add_test(NAME speech-file-parakeet COMMAND ${speech_test}
    "${audio}/parakeet.gguf" "${audio}/jfk.f32" cpu events)
  add_test(NAME speech-file-nemotron COMMAND ${speech_test}
    "${audio}/nemotron.gguf" "${audio}/jfk.f32" cpu)
  set_tests_properties(speech-file-parakeet speech-file-nemotron
    PROPERTIES TIMEOUT 180 LABELS "speech;trained" FIXTURES_REQUIRED speech-files)
endif()

if(NOT CMAKE_CROSSCOMPILING AND AILO_INSTALL AND AILO_BUILD_STATIC AND AILO_BUILD_SHARED)
  get_filename_component(preset "${CMAKE_CURRENT_BINARY_DIR}" NAME)
  add_test(NAME install-tree COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_install_tree.sh" "${preset}")
  set_tests_properties(install-tree PROPERTIES TIMEOUT 180 FIXTURES_REQUIRED model-gguf)
endif()

get_property(tests DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS tests)
  set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
    "XDG_STATE_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-state/${test}"
    "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config/${test}")
endforeach()
