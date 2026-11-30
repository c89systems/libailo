set(ailo_glint "${AILO_DEPENDENCY_BUILD_ROOT}/glint/source")
set(ailo_opusenc "${AILO_DEPENDENCY_BUILD_ROOT}/libopusenc/source")
set(ailo_flac "${AILO_DEPENDENCY_BUILD_ROOT}/flac/source")

# Build just the two Glint encoders. Its top-level project enables host-native
# compiler flags and registers CLI and language-binding tests.
set(glint_sources subband mdct quantize huffman reservoir bitstream psycho
  encoder aac_mdct aac_coder aac_psy aac_tns aac_encoder)
list(TRANSFORM glint_sources PREPEND "${ailo_glint}/src/")
list(TRANSFORM glint_sources APPEND ".cpp")
add_library(ailo-glint STATIC ${glint_sources})
target_include_directories(ailo-glint PUBLIC "${ailo_glint}/include")
target_compile_features(ailo-glint PRIVATE cxx_std_17)
target_compile_definitions(ailo-glint PRIVATE GLINT_NO_THREADS)

# Match the released libopusenc library's Makefile.am inputs and configure
# definitions. Mono encoding uses mapping family 0 and the pinned Opus API.
set(opusenc_sources ogg_packer opus_header opusenc picture resample unicode_support)
list(TRANSFORM opusenc_sources PREPEND "${ailo_opusenc}/src/")
list(TRANSFORM opusenc_sources APPEND ".c")
add_library(ailo-opusenc STATIC ${opusenc_sources})
target_include_directories(ailo-opusenc PUBLIC "${ailo_opusenc}/include")
target_compile_definitions(ailo-opusenc PRIVATE OPE_BUILD OUTSIDE_SPEEX
  RANDOM_PREFIX=libopusenc PACKAGE_NAME="libopusenc" PACKAGE_VERSION="0.3"
  RESAMPLE_FULL_SINC_TABLE OP_HAVE_LRINTF)
target_link_libraries(ailo-opusenc PUBLIC opus)

function(ailo_add_flac)
  # Only the BSD-licensed native library is part of the link closure.
  set(BUILD_TESTING OFF)
  set(BUILD_PROGRAMS OFF)
  set(BUILD_EXAMPLES OFF)
  set(BUILD_CXXLIBS OFF)
  set(BUILD_DOCS OFF)
  set(INSTALL_MANPAGES OFF)
  set(WITH_OGG OFF)
  set(ENABLE_MULTITHREADING OFF)
  add_subdirectory("${ailo_flac}" "${CMAKE_CURRENT_BINARY_DIR}/native/flac"
    EXCLUDE_FROM_ALL)
endfunction()
ailo_add_flac()

set(ailo_codec_targets ailo-glint ailo-opusenc FLAC)
foreach(codec IN LISTS ailo_codec_targets)
  set_target_properties(${codec} PROPERTIES C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
endforeach()
