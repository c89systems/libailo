set(ailo_parakeet "${AILO_DEPENDENCY_BUILD_ROOT}/parakeet/source")
set(ailo_pipewire "${AILO_DEPENDENCY_BUILD_ROOT}/pipewire")
if(NOT EXISTS "${ailo_parakeet}/src/streaming.cpp")
  message(FATAL_ERROR "Prepare the pinned speech dependencies through scripts/build.sh")
endif()

# Only the PCM streaming engine. It shares the existing GGML targets and
# brings in neither upstream file-audio codecs nor CLI/server dependencies.
set(parakeet_sources
  backend backend_pool bundle bundle_map common conformer ctc_decoder
  diar_pcm_stream diarization_encoder diarization_head diarization_streaming
  encoder exact_matvec fft ggml_graph joint mel mel_gpu model_loader
  pos_enc prediction prompt_kernel relpos_attention rnnt silero_vad streaming
  streaming_encoder subsampling ternary ternary_kernels_neon
  ternary_kernels_x86 tokenizer transcription vad_segmenter)
list(TRANSFORM parakeet_sources PREPEND "${ailo_parakeet}/src/")
list(TRANSFORM parakeet_sources APPEND ".cpp")
add_library(ailo-parakeet-objects OBJECT ${parakeet_sources})
target_link_libraries(ailo-parakeet-objects PRIVATE ggml)
target_compile_features(ailo-parakeet-objects PRIVATE cxx_std_17)
target_compile_definitions(ailo-parakeet-objects PRIVATE AILO_PARAKEET_EMBEDDED=1)
target_compile_options(ailo-parakeet-objects PRIVATE -ffile-prefix-map=${ailo_parakeet}=parakeet.cpp)
set_source_files_properties(
  "${ailo_parakeet}/src/ternary.cpp"
  "${ailo_parakeet}/src/ternary_kernels_x86.cpp"
  "${ailo_parakeet}/src/ternary_kernels_neon.cpp"
  PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
if(AILO_TARGET_ID MATCHES "^aarch64")
  set_property(SOURCE "${ailo_parakeet}/src/ternary_kernels_neon.cpp"
    APPEND PROPERTY COMPILE_OPTIONS "-march=armv8.2-a+dotprod")
endif()
add_library(ailo-parakeet STATIC $<TARGET_OBJECTS:ailo-parakeet-objects>)
target_link_libraries(ailo-parakeet PUBLIC ggml)
if(AILO_BUILD_SHARED AND NOT APPLE)
  string(JSON version GET "${ailo_native_pins}" parakeet version)
  string(REGEX REPLACE "^v" "" version "${version}")
  add_library(ailo-parakeet-shared SHARED $<TARGET_OBJECTS:ailo-parakeet-objects>)
  set_target_properties(ailo-parakeet-shared PROPERTIES
    OUTPUT_NAME ailo-parakeet VERSION "${version}" SOVERSION 0)
  target_link_libraries(ailo-parakeet-shared PRIVATE ggml)
  target_link_options(ailo-parakeet-shared PRIVATE
    -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL -Wl,-z,defs)
endif()

if(APPLE)
  add_library(ailo-audio-capture OBJECT src/ailo_audio_unavailable.c)
else()
  if(NOT EXISTS "${ailo_pipewire}/build/src/pipewire/libailo-pipewire.a")
    message(FATAL_ERROR "Prepare the pinned PipeWire dependency through scripts/build.sh")
  endif()
  add_library(ailo-pipewire STATIC IMPORTED)
  set_target_properties(ailo-pipewire PROPERTIES
    IMPORTED_LOCATION "${ailo_pipewire}/build/src/pipewire/libailo-pipewire.a")
  target_link_libraries(ailo-pipewire INTERFACE Threads::Threads m)
  set(ailo_capture_link ailo-pipewire)
  add_library(ailo-audio-capture OBJECT src/ailo_audio_capture.c src/ailo_audio_playback.c)
  target_include_directories(ailo-audio-capture SYSTEM PRIVATE
    "${ailo_pipewire}/source/src"
    "${ailo_pipewire}/build/src"
    "${ailo_pipewire}/source/spa/include")
  target_compile_definitions(ailo-audio-capture PRIVATE _GNU_SOURCE)
  target_link_libraries(ailo-audio-capture PRIVATE ailo-pipewire)
endif()

function(ailo_add_opus)
  # Keep the parent project's CTest enabled while excluding codec test tools.
  set(BUILD_TESTING OFF)
  set(OPUS_BUILD_TESTING OFF)
  set(OPUS_BUILD_SHARED_LIBRARY OFF)
  set(OPUS_BUILD_PROGRAMS OFF)
  set(OPUS_DRED OFF)
  set(OPUS_OSCE OFF)
  add_subdirectory("${AILO_DEPENDENCY_BUILD_ROOT}/opus/source"
    "${CMAKE_CURRENT_BINARY_DIR}/native/opus" EXCLUDE_FROM_ALL)
endfunction()
ailo_add_opus()

add_library(ailo-speech OBJECT src/ailo_speech.cpp src/ailo_speech_diarization.cpp
  src/ailo_speech_punctuation.cpp src/ailo_speech_receiver.cpp
  src/ailo_transcription.cpp)
target_include_directories(ailo-speech PRIVATE include)
target_include_directories(ailo-speech SYSTEM PRIVATE "${ailo_parakeet}/src")
target_include_directories(ailo-speech SYSTEM PRIVATE "${ailo_llama_source}/src")
target_compile_features(ailo-speech PRIVATE cxx_std_17)
target_compile_options(ailo-speech PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(ailo-speech PRIVATE ggml llama MNN opus)

set(ailo_vox_source "${AILO_DEPENDENCY_BUILD_ROOT}/vox/source")
if(NOT EXISTS "${ailo_vox_source}/CMakeLists.txt")
  message(FATAL_ERROR "Prepare the pinned Vox dependency through scripts/build.sh")
endif()
set(VOX_KOKORO_ONLY ON)
set(VOX_NATIVE OFF)
set(VOX_PYTHON OFF)
set(VOX_TESTS OFF)
set(VOX_VULKAN OFF)
add_subdirectory("${ailo_vox_source}" "${CMAKE_CURRENT_BINARY_DIR}/vendor/vox" EXCLUDE_FROM_ALL)
add_library(ailo-vox ALIAS vox_core)
set_target_properties(vox_core PROPERTIES OUTPUT_NAME ailo-vox)
target_compile_options(vox_core PRIVATE "-ffile-prefix-map=${ailo_vox_source}=vox")
if(AILO_TARGET_ID MATCHES "^x86_64-")
  # Match the SDK's x86-64 inference baseline across glibc and musl.
  target_compile_options(vox_core PRIVATE -mavx2 -mfma -mf16c)
endif()

add_library(ailo-tts OBJECT src/ailo_tts.c src/ailo_tts_wav.c)
target_include_directories(ailo-tts PRIVATE include)
target_compile_definitions(ailo-tts PRIVATE _FILE_OFFSET_BITS=64)
target_link_libraries(ailo-tts PRIVATE vox_core lonejson::lonejson_static)
ailo_c89_target(ailo-tts)

target_include_directories(ailo-audio-capture PRIVATE include)
target_compile_features(ailo-audio-capture PRIVATE c_std_11)
target_compile_options(ailo-audio-capture PRIVATE -Wall -Wextra -Werror)
