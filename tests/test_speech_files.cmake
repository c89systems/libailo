include("${CMAKE_CURRENT_LIST_DIR}/../cmake/AiloArchive.cmake")
set(hf "https://huggingface.co/mudler/parakeet-cpp-gguf/resolve/07a08a3a405d20c5434b9a1442f6e6cf571f57ad")
ailo_acquire_verified_archive(parakeet-test "${hf}/realtime_eou_120m-v1-q8_0.gguf"
  62616b914d6f5a683a5dea672df055b57de5c49dddf871b8b44b9c814dc3d896 parakeet)
ailo_acquire_verified_archive(nemotron-test "${hf}/nemotron-3.5-asr-streaming-0.6b-q8_0.gguf"
  ba2f13eccd4a5245be728f77e6149bd6a4fdcdd133ff2e08ac6005bcef7a99f1 nemotron)
ailo_acquire_verified_archive(jfk-test
  "https://raw.githubusercontent.com/ggml-org/whisper.cpp/b0a11594aec50892a02cd8d129eee2dfe93a8bb8/samples/jfk.wav"
  59dfb9a4acb36fe2a2affc14bacbee2920ff435cb13cc314a08c13f66ba7860e recording)
file(MAKE_DIRECTORY "${AILO_TEST_AUDIO_DIR}")
file(CREATE_LINK "${parakeet}" "${AILO_TEST_AUDIO_DIR}/parakeet.gguf" SYMBOLIC)
file(CREATE_LINK "${nemotron}" "${AILO_TEST_AUDIO_DIR}/nemotron.gguf" SYMBOLIC)
file(COPY_FILE "${recording}" "${AILO_TEST_AUDIO_DIR}/jfk.wav")
execute_process(COMMAND "${AILO_TEST_PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/speech_pcm_fixture.py"
  "${recording}" "${AILO_TEST_AUDIO_DIR}/jfk.f32" COMMAND_ERROR_IS_FATAL ANY)
