cmake_minimum_required(VERSION 3.24)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
string(RANDOM LENGTH 12 ALPHABET abcdef0123456789 random)
set(work "${root}/build/tests/drivers-${random}")
file(MAKE_DIRECTORY "${work}")
if(AILO_TEST_TARGET MATCHES "^(x86_64|aarch64)-linux-(gnu|musl)$")
  file(MAKE_DIRECTORY "${work}/assembler")
  file(WRITE "${work}/assembler/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.24)
project(ailo_assembler LANGUAGES ASM)
if(NOT CMAKE_ASM_COMPILER STREQUAL CMAKE_C_COMPILER)
  message(FATAL_ERROR "Assembler did not come from the pinned compiler collection")
endif()
]=])
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "ASM=${CMAKE_COMMAND}"
    "${CMAKE_COMMAND}" -S "${work}/assembler" -B "${work}/assembler-build"
    "-DCMAKE_TOOLCHAIN_FILE=${root}/cmake/AiloToolchain.cmake"
    "-DAILO_TARGET_ID=${AILO_TEST_TARGET}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Pinned assembler selection failed: ${output}${error}")
  endif()
endif()
file(READ "${root}/CMakePresets.json" presets)
string(JSON preset_version GET "${presets}" version)
if(preset_version GREATER 5)
  message(FATAL_ERROR "CMake 3.24 supports preset schema up to version 5")
endif()

function(expect_preset preset expected)
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_PRESET=${preset}" "-DAILO_PRESET_RESULT=${work}/preset"
    -P "${root}/cmake/AiloPreset.cmake" RESULT_VARIABLE result ERROR_VARIABLE error)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Preset ${preset} failed: ${error}")
  endif()
  file(READ "${work}/preset" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Preset ${preset}: expected ${expected}; actual ${actual}")
  endif()
endfunction()
expect_preset(debug "target=x86_64-linux-gnu\nvulkan=ON\n")
expect_preset(valgrind "target=x86_64-linux-gnu\nvulkan=ON\n")
expect_preset(cpu "target=x86_64-linux-gnu\nvulkan=OFF\n")
expect_preset(cpu-release "target=x86_64-linux-gnu\nvulkan=OFF\n")
foreach(target x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl)
  expect_preset("${target}-release" "target=${target}\nvulkan=ON\n")
endforeach()
expect_preset(arm64-apple-darwin-release "target=arm64-apple-darwin\nvulkan=OFF\n")
foreach(preset base nonexistent "../debug" armhf-linux-gnu-release armhf-linux-musl-release)
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_PRESET=${preset}" "-DAILO_PRESET_RESULT=${work}/preset"
    -P "${root}/cmake/AiloPreset.cmake" RESULT_VARIABLE result ERROR_QUIET)
  if(result EQUAL 0)
    message(FATAL_ERROR "Invalid/hidden preset ${preset} was accepted")
  endif()
endforeach()
foreach(driver build deps format build-gpu-deps build-gpu-tools)
  execute_process(COMMAND "${root}/scripts/${driver}.sh" --unknown
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
  if(NOT result EQUAL 2)
    message(FATAL_ERROR "${driver}: invalid options must produce a usage error")
  endif()
endforeach()
foreach(arguments "--target;armhf-linux-gnu" "--component;unknown")
  execute_process(COMMAND "${root}/scripts/build-gpu-deps.sh" ${arguments}
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
  if(NOT result EQUAL 2)
    message(FATAL_ERROR "GPU dependency driver accepted invalid arguments: ${arguments}")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env AILO_JOBS=0 "${root}/scripts/build-gpu-deps.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 2)
  message(FATAL_ERROR "Invalid GPU dependency worker count was accepted")
endif()
execute_process(COMMAND "${root}/scripts/build-gpu-tools.sh" --component unknown
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 2)
  message(FATAL_ERROR "Unknown host GPU tool was accepted")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env AILO_JOBS=0 "${root}/scripts/build-gpu-tools.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 2)
  message(FATAL_ERROR "Invalid host GPU tool worker count was accepted")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=host -DAILO_DEPENDENCY=cpkt
  -P "${root}/cmake/AiloDependencies.cmake" RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "source archives only")
  message(FATAL_ERROR "Host source preparation accepted a target SDK: ${error}")
endif()
foreach(target armhf-linux-gnu armhf-linux-musl)
  execute_process(COMMAND "${root}/scripts/deps.sh" --target "${target}" --component cpkt
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
  if(result EQUAL 0 OR NOT error MATCHES "Unsupported dependency target")
    message(FATAL_ERROR "Retired ${target} acquisition was not rejected")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_TARGET_ID=${target}" -P "${root}/cmake/AiloToolchain.cmake"
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
  if(result EQUAL 0 OR NOT error MATCHES "Unsupported libailo target")
    message(FATAL_ERROR "Retired ${target} toolchain selection was not rejected")
  endif()
  set(retired_archive "${work}/libailo-0.0.0-${target}.tar.gz")
  file(WRITE "${retired_archive}" "must not be inspected or extracted")
  execute_process(COMMAND "${root}/scripts/verify_sdk_archive.sh" "${retired_archive}"
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
  if(NOT result EQUAL 2 OR NOT error MATCHES "invalid SDK artifact name")
    message(FATAL_ERROR "Retired ${target} shipment was not rejected")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env AILO_JOBS=0 "${root}/scripts/build.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 2)
  message(FATAL_ERROR "Invalid build worker count was accepted")
endif()

# Observe that the shell driver accepts every declared target name and reaches
# its configure step. Stop the mocked CMake before any dependency/build action.
file(MAKE_DIRECTORY "${work}/driver/scripts" "${work}/bin")
file(COPY "${root}/scripts/build.sh" DESTINATION "${work}/driver/scripts")
file(WRITE "${work}/bin/cmake" "#!/usr/bin/env bash\nexit 75\n")
file(CHMOD "${work}/bin/cmake" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
foreach(target x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}" AILO_JOBS=1
    "${work}/driver/scripts/build.sh" --preset "${target}-release" --configure-only
    RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
  if(NOT result EQUAL 75)
    message(FATAL_ERROR "Build driver rejected ${target}-release before configuring: ${result}: ${error}")
  endif()
endforeach()

# A wrong host compiler version must fail before any download/build action.
file(COPY "${root}/scripts/build-gpu-tools.sh" DESTINATION "${work}/driver/scripts")
file(WRITE "${work}/bin/llvm-config-23" "#!/usr/bin/env bash\nprintf '20.1.8\\n'\n")
file(CHMOD "${work}/bin/llvm-config-23" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh" RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "requires LLVM 23")
  message(FATAL_ERROR "Mismatched host LLVM was not rejected before dependency preparation: ${error}")
endif()
file(MAKE_DIRECTORY "${work}/llvm/lib" "${work}/llvm/include/clang/Basic")
file(WRITE "${work}/bin/llvm-config-23"
  "#!/usr/bin/env bash\ncase \"$1\" in --version) printf '23.1.4\\n' ;; --includedir) printf '%s\\n' '${work}/llvm/include' ;; *) printf '%s\\n' '${work}/llvm/lib' ;; esac\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh" RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "development headers missing")
  message(FATAL_ERROR "Missing Clang host headers were accepted: ${error}")
endif()
file(WRITE "${work}/llvm/include/clang/Basic/Version.inc" "#define CLANG_VERSION_STRING \"23.1.3\"\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "headers must match LLVM 23.1.4")
  message(FATAL_ERROR "Mismatched Clang SDK patch version was accepted: ${error}")
endif()
file(WRITE "${work}/llvm/include/clang/Basic/Version.inc" "#define CLANG_VERSION_STRING \"23.1.4\"\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "static development libraries missing")
  message(FATAL_ERROR "Missing Clang host libraries were accepted: ${error}")
endif()
file(WRITE "${work}/llvm/lib/libclangBasic.a" "synthetic preflight marker only\n")
file(WRITE "${work}/driver/scripts/deps.sh" "#!/usr/bin/env bash\nexit 75\n")
file(CHMOD "${work}/driver/scripts/deps.sh" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 75)
  message(FATAL_ERROR "Matching LLVM/Clang 23 SDK did not reach source preparation: ${result}: ${error}")
endif()
file(WRITE "${work}/bin/meson" "#!/usr/bin/env bash\nexit 75\n")
file(CHMOD "${work}/bin/meson" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/bin:$ENV{PATH}"
  "${work}/driver/scripts/build-gpu-tools.sh" --component mesa
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "prepare host prerequisites")
  message(FATAL_ERROR "Missing Mesa host prerequisites were not rejected before source preparation: ${error}")
endif()

# Synthetic source acquisition uses its own counted/test archive cache only.
set(component "fixture-${random}")
file(MAKE_DIRECTORY "${work}/seed/${component}")
file(WRITE "${work}/seed/${component}/CMakeLists.txt" "# pinned synthetic source\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${work}/fixture.tar.gz"
  "--mtime=1970-01-01 00:00:00 UTC" "${component}"
  WORKING_DIRECTORY "${work}/seed" COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${work}/fixture.tar.gz" sha)
file(MAKE_DIRECTORY "${work}/shared/archives/sha256/${sha}")
file(COPY "${work}/fixture.tar.gz" DESTINATION "${work}/shared/archives/sha256/${sha}")
file(WRITE "${work}/pins.json" "{\"${component}\": {\"url\": \"https://invalid.invalid/unused.tar.gz\", \"sha256\": \"${sha}\"}}")
set(prepared "${root}/.cache/deps-build/x86_64-linux-gnu/${component}")
set(install "${root}/.cache/deps/x86_64-linux-gnu/${component}")
set(contract "${root}/.cache/dependency-contracts/x86_64-linux-gnu/${component}.txt")
foreach(iteration RANGE 1 3)
  execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-gnu
    "-DAILO_DEPENDENCY_LOCK=${work}/pins.json" "-DAILO_DEPENDENCY=${component}"
    "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${root}/cmake/AiloDependencies.cmake"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result EQUAL 0 OR NOT EXISTS "${prepared}/source/CMakeLists.txt")
    message(FATAL_ERROR "Synthetic dependency preparation failed: ${output} ${error}")
  endif()
  file(TIMESTAMP "${prepared}/source/CMakeLists.txt" year "%Y" UTC)
  if(NOT year MATCHES "^[0-9]+$" OR year LESS_EQUAL 1970)
    message(FATAL_ERROR "Prepared dependency source kept its archive timestamp")
  endif()
  if(iteration EQUAL 1)
    file(REMOVE_RECURSE "${prepared}" "${install}")
    file(REMOVE "${contract}")
  elseif(iteration EQUAL 2)
    file(WRITE "${work}/pins.json" "{\"${component}\": {\"url\": \"https://invalid.invalid/different-name.tar.gz\", \"sha256\": \"${sha}\"}}")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=host
  "-DAILO_DEPENDENCY_LOCK=${work}/pins.json" "-DAILO_DEPENDENCY=${component}"
  "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${root}/cmake/AiloDependencies.cmake"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
set(host_prepared "${root}/.cache/deps-build/host/${component}")
if(NOT result EQUAL 0 OR NOT EXISTS "${host_prepared}/source/CMakeLists.txt")
  message(FATAL_ERROR "Independent host source preparation failed: ${output} ${error}")
endif()
file(REMOVE_RECURSE "${host_prepared}" "${root}/.cache/deps/host/${component}")
file(REMOVE "${root}/.cache/dependency-contracts/host/${component}.txt"
  "${root}/.cache/dependency-contracts/host/${component}.txt.lock")
file(REMOVE_RECURSE "${prepared}" "${install}")
file(REMOVE "${contract}" "${contract}.lock")

# Installed SDK members become fresh native build inputs despite the release
# archive's reproducible timestamps. Use an isolated copy of the SDK driver.
file(MAKE_DIRECTORY "${work}/sdk-driver/cmake" "${work}/sdk-seed/knurl/lib"
  "${work}/sdk-seed/knurl/include")
file(COPY "${root}/cmake/AiloArchive.cmake" "${root}/cmake/AiloDependencies.cmake"
  DESTINATION "${work}/sdk-driver/cmake")
file(WRITE "${work}/sdk-seed/knurl/lib/libknurl.a" "synthetic archive member\n")
file(WRITE "${work}/sdk-seed/knurl/include/knurl.h" "/* synthetic header */\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${work}/sdk.tar.gz"
  "--mtime=1970-01-01 00:00:00 UTC" knurl
  WORKING_DIRECTORY "${work}/sdk-seed" COMMAND_ERROR_IS_FATAL ANY)
file(ARCHIVE_EXTRACT INPUT "${work}/sdk.tar.gz" DESTINATION "${work}/sdk-control")
file(TIMESTAMP "${work}/sdk-control/knurl/lib/libknurl.a" archived_year "%Y" UTC)
if(NOT archived_year STREQUAL "1970")
  message(FATAL_ERROR "Synthetic SDK archive must use a fixed timestamp")
endif()
file(SHA256 "${work}/sdk.tar.gz" sdk_sha)
file(MAKE_DIRECTORY "${work}/shared/archives/sha256/${sdk_sha}")
file(COPY "${work}/sdk.tar.gz" DESTINATION "${work}/shared/archives/sha256/${sdk_sha}")
file(WRITE "${work}/sdk-pins.json"
  "{\"libknurl\":{\"assets\":{\"x86_64-linux-musl\":{\"url\":\"https://invalid.invalid/sdk.tar.gz\",\"sha256\":\"${sdk_sha}\"}}}}")
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-musl
  -DAILO_DEPENDENCY=libknurl "-DAILO_DEPENDENCY_LOCK=${work}/sdk-pins.json"
  "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${work}/sdk-driver/cmake/AiloDependencies.cmake"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Synthetic SDK preparation failed: ${output} ${error}")
endif()
foreach(member lib/libknurl.a include/knurl.h)
  file(TIMESTAMP "${work}/sdk-driver/.cache/deps/x86_64-linux-musl/libknurl/install/${member}" year "%Y" UTC)
  if(NOT year MATCHES "^[0-9]+$" OR year LESS_EQUAL 1970)
    message(FATAL_ERROR "SDK member ${member} kept its archive timestamp")
  endif()
endforeach()

# Target GPU patches share the pristine extraction contract. A changed
# series must refresh only its dependency and leave host tools pristine.
set(gpu_driver "${work}/sdk-driver")
file(WRITE "${work}/gpu-pins.json" "{
  \"mesa\": {\"url\": \"https://invalid.invalid/mesa.tar.gz\", \"sha256\": \"${sha}\"},
  \"libdrm\": {\"url\": \"https://invalid.invalid/libdrm.tar.gz\", \"sha256\": \"${sha}\"},
  \"vulkan-loader\": {\"url\": \"https://invalid.invalid/loader.tar.gz\", \"sha256\": \"${sha}\"}
}")
function(prepare_gpu_sources target names)
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_TARGET_ID=${target}"
    "-DAILO_DEPENDENCY_LOCK=${work}/gpu-pins.json" "-DAILO_DEPENDENCY=${names}"
    "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${gpu_driver}/cmake/AiloDependencies.cmake"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "GPU source preparation failed: ${output} ${error}")
  endif()
endfunction()
function(write_gpu_patch directory label)
  file(WRITE "${directory}/fixture.patch"
    "--- a/CMakeLists.txt\n+++ b/CMakeLists.txt\n@@ -1 +1 @@\n-# pinned synthetic source\n+# patched ${label}\n")
endfunction()
set(gpu_sources "${gpu_driver}/.cache/deps-build/x86_64-linux-gnu")
foreach(gpu mesa libdrm vulkan-loader)
  set(directory "${gpu_driver}/vendor/${gpu}/patches")
  file(MAKE_DIRECTORY "${directory}")
  file(WRITE "${directory}/series" "fixture.patch\n")
  write_gpu_patch("${directory}" "${gpu}")
endforeach()
prepare_gpu_sources(x86_64-linux-gnu "mesa;libdrm;vulkan-loader")
foreach(gpu mesa libdrm vulkan-loader)
  file(READ "${gpu_sources}/${gpu}/source/CMakeLists.txt" contents)
  if(NOT contents STREQUAL "# patched ${gpu}\n")
    message(FATAL_ERROR "${gpu}: target series was not applied on extraction")
  endif()
  file(WRITE "${gpu_sources}/${gpu}/warm-marker" "")
endforeach()
prepare_gpu_sources(host mesa)
file(READ "${gpu_driver}/.cache/deps-build/host/mesa/source/CMakeLists.txt" contents)
if(NOT contents STREQUAL "# pinned synthetic source\n")
  message(FATAL_ERROR "Mesa host tools received the target patch series")
endif()
set(mesa_patches "${gpu_driver}/vendor/mesa/patches")
write_gpu_patch("${mesa_patches}" "edited mesa")
prepare_gpu_sources(x86_64-linux-gnu "mesa;libdrm;vulkan-loader")
file(READ "${gpu_sources}/mesa/source/CMakeLists.txt" contents)
if(NOT contents STREQUAL "# patched edited mesa\n" OR
    EXISTS "${gpu_sources}/mesa/warm-marker" OR
    NOT EXISTS "${gpu_sources}/libdrm/warm-marker" OR
    NOT EXISTS "${gpu_sources}/vulkan-loader/warm-marker")
  message(FATAL_ERROR "GPU patch edit did not replace only the changed dependency")
endif()
file(WRITE "${mesa_patches}/series" "# patch removed\n")
prepare_gpu_sources(x86_64-linux-gnu mesa)
file(READ "${gpu_sources}/mesa/source/CMakeLists.txt" contents)
if(NOT contents STREQUAL "# pinned synthetic source\n")
  message(FATAL_ERROR "Removing the Mesa patch left stale source changes")
endif()

# The same verified archive path supports Meson without requiring CMake inputs.
# An unsupported recipe or missing build entry point must fail before a ready
# contract is published. All URLs deliberately fail if the cache is bypassed.
set(component "meson-fixture-${random}")
set(prepared "${root}/.cache/deps-build/x86_64-linux-gnu/${component}")
set(install "${root}/.cache/deps/x86_64-linux-gnu/${component}")
set(contract "${root}/.cache/dependency-contracts/x86_64-linux-gnu/${component}.txt")
file(MAKE_DIRECTORY "${work}/meson-seed/${component}")
file(WRITE "${work}/meson-seed/${component}/meson.build" "project('fixture', 'c')\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${work}/meson.tar.gz" "${component}"
  WORKING_DIRECTORY "${work}/meson-seed" COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${work}/meson.tar.gz" sha)
file(MAKE_DIRECTORY "${work}/shared/archives/sha256/${sha}")
file(COPY "${work}/meson.tar.gz" DESTINATION "${work}/shared/archives/sha256/${sha}")
foreach(build_system unknown cmake meson)
  file(WRITE "${work}/pins.json" "{\"${component}\": {\"url\": \"https://invalid.invalid/meson.tar.gz\", \"sha256\": \"${sha}\", \"build_system\": \"${build_system}\"}}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-gnu
    "-DAILO_DEPENDENCY_LOCK=${work}/pins.json" "-DAILO_DEPENDENCY=${component}"
    "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${root}/cmake/AiloDependencies.cmake"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(build_system STREQUAL meson)
    if(NOT result EQUAL 0 OR NOT EXISTS "${prepared}/source/meson.build" OR NOT EXISTS "${contract}")
      message(FATAL_ERROR "Meson source preparation failed: ${output} ${error}")
    endif()
  elseif(build_system STREQUAL cmake)
    if(result EQUAL 0 OR NOT error MATCHES "prepared archive is missing" OR EXISTS "${contract}")
      message(FATAL_ERROR "CMake source without build entry point was accepted: ${error}")
    endif()
  elseif(result EQUAL 0 OR NOT error MATCHES "unsupported source build system" OR EXISTS "${contract}")
    message(FATAL_ERROR "Unknown build system was accepted: ${build_system}: ${error}")
  endif()
endforeach()
file(REMOVE_RECURSE "${prepared}" "${install}")
file(REMOVE "${contract}" "${contract}.lock")
# A valid archive with the wrong build entry point must not become ready.
file(WRITE "${work}/pins.json" "{\"${component}\": {\"url\": \"https://invalid.invalid/missing.tar.gz\", \"sha256\": \"${sha}\"}}")
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-gnu
  "-DAILO_DEPENDENCY_LOCK=${work}/pins.json" "-DAILO_DEPENDENCY=${component}"
  "-DCPKT_DEPENDENCY_CACHE=${work}/shared" -P "${root}/cmake/AiloDependencies.cmake"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "prepared archive is missing" OR EXISTS "${contract}")
  message(FATAL_ERROR "Source without required build entry point was accepted: ${error}")
endif()
file(REMOVE_RECURSE "${prepared}" "${install}")
file(REMOVE "${contract}" "${contract}.lock")
set(no_devices "1.0.0\n")
set(bad_version "2.0.0\n1114, C2, name\n")
set(bad_row "1.0.0\n1114, nope, name\n")
set(wide_id "1.0.0\n11140, C2, name\n")
foreach(case no_devices bad_version bad_row wide_id)
  file(WRITE "${work}/ids" "${${case}}")
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DINPUT=${work}/ids" "-DOUTPUT=${work}/ids.h"
    -P "${root}/cmake/AiloEmbedDrmIds.cmake" RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
  if(result EQUAL 0 OR EXISTS "${work}/ids.h")
    message(FATAL_ERROR "Invalid AMDGPU table generated an output header: ${case}")
  endif()
endforeach()
set(identity_root "${work}/identity")
set(identity_inputs cmake/dependencies.json scripts/build-gpu-deps.sh scripts/cpkt-toolchains.sh
  cmake/AiloMesonToolchain.cmake cmake/meson-cross.ini.in cmake/meson-native.ini.in
  cmake/mesa-static.build vendor/libdrm/patches/0001-embed-marketing-names.patch
  cmake/AiloEmbedDrmIds.cmake vendor/mesa/patches/0001.patch
  cc cxx .cache/deps/host/mesa/install/bin/mesa_clc .cache/deps/host/mesa/install/bin/vtn_bindgen2
  .cache/deps/host/glslang/install/bin/glslangValidator)
foreach(input IN LISTS identity_inputs)
  get_filename_component(parent "${identity_root}/${input}" DIRECTORY)
  file(MAKE_DIRECTORY "${parent}")
  file(WRITE "${identity_root}/${input}" "fixture:${input}\n")
endforeach()
file(WRITE "${identity_root}/vendor/mesa/patches/series" "0001.patch\n")
file(WRITE "${identity_root}/vendor/libdrm/patches/series" "0001-embed-marketing-names.patch\n")
file(COPY "${root}/cmake/AiloMesaIdentity.cmake" DESTINATION "${identity_root}/cmake")
file(WRITE "${identity_root}/cmake/AiloToolchain.cmake"
  "get_filename_component(AILO_SOURCE_ROOT \"\${CMAKE_CURRENT_LIST_DIR}/..\" ABSOLUTE)\nset(CMAKE_C_COMPILER \"\${AILO_SOURCE_ROOT}/cc\")\nset(CMAKE_CXX_COMPILER \"\${AILO_SOURCE_ROOT}/cxx\")\n")
set(identity_header "${identity_root}/.cache/deps-build/x86_64-linux-gnu/mesa/source/include/ailo_mesa_build_id.h")
foreach(iteration RANGE 1 3)
  execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-gnu
    -P "${identity_root}/cmake/AiloMesaIdentity.cmake" COMMAND_ERROR_IS_FATAL ANY)
  file(SHA256 "${identity_header}" actual)
  file(TIMESTAMP "${identity_header}" stamp "%s.%f")
  if(iteration EQUAL 1)
    set(original "${actual}")
    set(original_stamp "${stamp}")
    file(READ "${identity_header}" header)
    string(REGEX MATCH "AILO_ANV_BUILD_ID_HEX \"([0-9a-f]+)\"" match "${header}")
    set(anv "${CMAKE_MATCH_1}")
    string(REGEX MATCH "AILO_RADV_BUILD_ID_HEX \"([0-9a-f]+)\"" match "${header}")
    if(anv STREQUAL CMAKE_MATCH_1 OR anv STREQUAL "")
      message(FATAL_ERROR "Static drivers do not have distinct embedded identities")
    endif()
  elseif(iteration EQUAL 2)
    if(NOT actual STREQUAL original OR NOT stamp STREQUAL original_stamp)
      message(FATAL_ERROR "Unchanged Mesa inputs regenerated the build identity")
    endif()
    file(WRITE "${identity_root}/cxx" "changed compiler identity\n")
  elseif(actual STREQUAL original)
    message(FATAL_ERROR "Changed compiler did not invalidate Mesa build identity")
  endif()
endforeach()
set(before_drm_patch "${actual}")
file(APPEND "${identity_root}/vendor/libdrm/patches/0001-embed-marketing-names.patch" "changed driver diagnostics\n")
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=x86_64-linux-gnu
  -P "${identity_root}/cmake/AiloMesaIdentity.cmake" COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${identity_header}" actual)
if(actual STREQUAL before_drm_patch)
  message(FATAL_ERROR "Changed libdrm patch did not invalidate Mesa build identity")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -DAILO_TARGET_ID=aarch64-linux-musl
  -P "${identity_root}/cmake/AiloMesaIdentity.cmake" COMMAND_ERROR_IS_FATAL ANY)
file(SHA256 "${identity_root}/.cache/deps-build/aarch64-linux-musl/mesa/source/include/ailo_mesa_build_id.h" other_target)
if(actual STREQUAL other_target)
  message(FATAL_ERROR "Mesa build identity did not bind the target architecture/libc")
endif()
find_program(notice_python NAMES python3 REQUIRED)
set(notice_base "${work}/notices/mesa")
file(MAKE_DIRECTORY "${notice_base}/source" "${notice_base}/build")
set(notice "/* Copyright fixture owner; preserve punctuation.\nPermission is hereby granted.\n*/")
file(WRITE "${notice_base}/source/code.c" "${notice}\nint value;\n")
file(WRITE "${notice_base}/source/header.h" "// SPDX-License-Identifier: MIT\n// Copyright header owner\nint header;\n")
file(WRITE "${notice_base}/source/kernel.cl" "/* Copyright shader owner */\n")
file(WRITE "${notice_base}/build/table.h" "/* Copyright generated table owner */\n")
file(WRITE "${work}/outside.c" "/* Copyright forbidden outside source */\n")
file(WRITE "${work}/notice-inputs" "../source/code.c\n../source/kernel.cl\ntable.h\n")
file(WRITE "${work}/notice-deps" "code.o: #deps 3\n    ../source/header.h\n    ${work}/outside.c\n")
execute_process(COMMAND "${notice_python}" "${root}/scripts/generate_gpu_notices.py"
  "${notice_base}" "${work}/notice-inputs" "${work}/notice-deps" "${work}/notices.txt"
  COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
file(READ "${work}/notices.txt" notices)
foreach(expected "${notice}" "Copyright header owner" "Copyright shader owner" "mesa/source/code.c" "mesa/generated/table.h")
  string(FIND "${notices}" "${expected}" position)
  if(position EQUAL -1)
    message(FATAL_ERROR "GPU source notices lost source attribution: ${expected}")
  endif()
endforeach()
if(notices MATCHES "forbidden|${work}")
  message(FATAL_ERROR "GPU source notices included an outside file or local path")
endif()
file(WRITE "${work}/notice-inputs" "")
file(WRITE "${work}/notice-deps" "")
execute_process(COMMAND "${notice_python}" "${root}/scripts/generate_gpu_notices.py"
  "${notice_base}" "${work}/notice-inputs" "${work}/notice-deps" "${work}/empty-notices.txt"
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(result EQUAL 0 OR EXISTS "${work}/empty-notices.txt")
  message(FATAL_ERROR "An empty GPU attribution input was accepted")
endif()
file(WRITE "${work}/cache-source-id" "fixed-source-and-driver-identity\n")
file(WRITE "${work}/shader.a" "first compiled shader bytes\n")
foreach(iteration RANGE 1 3)
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_CACHE_BASE_FILE=${work}/cache-source-id"
    "-DAILO_CACHE_SHADER_ARCHIVE=${work}/shader.a" "-DAILO_CACHE_HEADER=${work}/cache-build.h"
    -P "${root}/cmake/AiloCacheBuild.cmake" COMMAND_ERROR_IS_FATAL ANY)
  file(SHA256 "${work}/cache-build.h" actual)
  file(TIMESTAMP "${work}/cache-build.h" stamp "%s.%f")
  if(iteration EQUAL 1)
    set(original "${actual}")
    set(original_stamp "${stamp}")
  elseif(iteration EQUAL 2)
    if(NOT actual STREQUAL original OR NOT stamp STREQUAL original_stamp)
      message(FATAL_ERROR "Unchanged GPU shader bytes regenerated the cache identity")
    endif()
    file(WRITE "${work}/shader.a" "changed compiled shader bytes\n")
  elseif(actual STREQUAL original)
    message(FATAL_ERROR "Changed GPU shader bytes did not invalidate cache compatibility")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" "-DAILO_CACHE_BASE_FILE=${work}/cache-source-id"
  "-DAILO_CACHE_SHADER_ARCHIVE=${work}/missing.a" "-DAILO_CACHE_HEADER=${work}/missing-cache-build.h"
  -P "${root}/cmake/AiloCacheBuild.cmake" RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(result EQUAL 0 OR EXISTS "${work}/missing-cache-build.h")
  message(FATAL_ERROR "Missing compiled GPU shaders produced a cache identity")
endif()
find_program(dictation_make NAMES gmake make REQUIRED)
set(dictation_dir "${work}/dictation")
set(dictation_assets "build/asr-investigation")
set(dictation_pnc "${dictation_assets}/pnc-qualified")
set(dictation_vad "${dictation_assets}/silero-vad-f32.gguf")
set(dictation_diar "${dictation_assets}/nemotron-3-diarization-q8_0.gguf")
set(parakeet_model "${dictation_assets}/realtime_eou_120m-v1-q8_0.gguf")
set(nemotron_model "${dictation_assets}/localai-nemotron-3.5-asr-streaming-0.6b-q8_0.gguf")
file(MAKE_DIRECTORY "${dictation_dir}/build/x86_64-linux-gnu-release"
  "${dictation_dir}/${dictation_pnc}")
file(COPY "${root}/Makefile" DESTINATION "${dictation_dir}")
set(dictation_example "${dictation_dir}/build/x86_64-linux-gnu-release/ailo_transcribe_example")
file(WRITE "${dictation_example}" "#!/bin/sh\nprintf '%s\\n' \"$@\"\n")
file(CHMOD "${dictation_example}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
foreach(path "${parakeet_model}" "${nemotron_model}" "${dictation_vad}" "${dictation_diar}"
    "${dictation_pnc}/punctuation.mnn" "${dictation_pnc}/vocab.gguf")
  file(TOUCH "${dictation_dir}/${path}")
endforeach()
set(dictation_command "${CMAKE_COMMAND}" -E env --unset=MAKEFLAGS --unset=MAKEOVERRIDES
  --unset=DICTATION_BACKEND --unset=DICTATION_LANGUAGE --unset=DICTATION_MODEL
  --unset=DICTATION_PUNCTUATION --unset=DICTATION_VAD --unset=DICTATION_DIARIZATION
  "${dictation_make}" --no-print-directory -C "${dictation_dir}")
function(expect_dictation target expected)
  execute_process(COMMAND ${dictation_command} "${target}" ${ARGN}
    OUTPUT_VARIABLE actual COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE ";" "\n" expected "${expected}\n")
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "${target}: expected ${expected}, got ${actual}")
  endif()
endfunction()
foreach(family parakeet nemotron legacy)
  set(language en-US)
  set(model "${parakeet_model}")
  set(pnc --punctuation "${dictation_pnc}/punctuation.mnn" "${dictation_pnc}/vocab.gguf")
  set(prefix "dictation-${family}")
  if(family STREQUAL "nemotron")
    set(pnc "")
    set(language auto)
    set(model "${nemotron_model}")
  elseif(family STREQUAL "legacy")
    set(prefix dictation)
  endif()
  foreach(mode "" -mic -mix -mic-diarization -mix-diarization)
    if(family STREQUAL "legacy" AND mode STREQUAL "-mic")
      continue()
    endif()
    set(expected "${model}")
    if(mode MATCHES "^-mix")
      list(APPEND expected --mix)
    endif()
    if(mode MATCHES "-diarization$")
      list(APPEND expected --diarization "${dictation_diar}")
    endif()
    list(APPEND expected --vad "${dictation_vad}" ${pnc} --language "${language}")
    expect_dictation("${prefix}${mode}" "${expected}")
  endforeach()
endforeach()
expect_dictation(dictation-nemotron-mix-diarization "${nemotron_model};--vulkan;--mix;--language;sv-SE"
  DICTATION_LANGUAGE=sv-SE DICTATION_BACKEND=vulkan DICTATION_VAD= DICTATION_DIARIZATION=)

set(matrix "${work}/matrix")
file(MAKE_DIRECTORY "${matrix}/scripts" "${matrix}/tests" "${matrix}/bin")
file(COPY "${root}/scripts/run_release_matrix.sh" "${root}/scripts/release_version.sh"
  "${root}/scripts/version_parser.sh" DESTINATION "${matrix}/scripts")
set(matrix_stub [=[#!/usr/bin/env bash
set -euo pipefail
tool=${0##*/}
printf '%s %s\n' "$tool" "$*" >>"$AILO_MATRIX_TEST/calls"
case "$tool" in
  package.sh)
    [[ $1 == --preset && $3 == --matrix-stage && $4 == --output-directory &&
       $6 == --development ]]
    target=${2%-release}
    printf '%s\n' "$target" >"$5/libailo-0.0.0-$target.tar.gz"
    if [[ ${7:-} == --with-server ]]; then
      printf 'server\n' >"$5/ailo-0.0.0-x86_64-linux-musl.tar.gz"
    fi
    ;;
  package_source.sh)
    [[ $1 == --development && $2 == --output ]]
    printf 'source\n' >"$3"
    ;;
  package_lua.sh)
    [[ $1 == --development && $2 == --output-directory ]]
    for file in lua-ailo-0.0.0.tar.gz lua-ailo-0.0.0-1.rockspec lua-ailo-0.0.0-1.src.rock; do
      printf '%s\n' "$file" >"$3/$file"
    done
    ;;
  test_release_serving.sh)
    [[ $# == 3 && $(cat -- "$1") == server &&
      $2 == "$AILO_MATRIX_TEST/build/x86_64-linux-musl-release" &&
      $3 == "$AILO_MATRIX_TEST/.cache/deps-build/x86_64-linux-musl/parakeet/source/tests/fixtures/two_speakers.wav" ]]
    if [[ ${AILO_MATRIX_SERVING_REJECT:-0} == 1 ]]; then exit 68; fi
    ;;
  package_checksums.sh)
    cp -- "$3" "$AILO_MATRIX_TEST/inventory"
    (cd -- "$1"; while IFS= read -r file; do sha256sum -- "$file"; done <"$3") \
      >"$1/libailo-$2-CHECKSUMS"
    ;;
  verify_release_artifacts.sh)
    printf '%s\n' "$1" >"$AILO_MATRIX_TEST/verified-manifest"
    if [[ ${AILO_MATRIX_REJECT:-0} == 1 ]]; then exit 67; fi
    (cd -- "${1%/*}"; sha256sum --strict -c "${1##*/}")
    ;;
esac
]=])
foreach(stub package.sh lua.sh test_install_tree.sh test_scalar_matrix.sh
    package_source.sh package_lua.sh test_release_from_source.sh package_checksums.sh verify_release_artifacts.sh)
  file(WRITE "${matrix}/scripts/${stub}" "${matrix_stub}")
  file(CHMOD "${matrix}/scripts/${stub}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endforeach()
file(WRITE "${matrix}/tests/test_release_serving.sh" "${matrix_stub}")
file(WRITE "${matrix}/bin/ctest" "${matrix_stub}")
file(CHMOD "${matrix}/bin/ctest" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
execute_process(COMMAND "${matrix}/scripts/run_release_matrix.sh"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 2 OR NOT error MATCHES "tagged Git checkout" OR EXISTS "${matrix}/dist")
  message(FATAL_ERROR "Release matrix acted outside a tagged checkout: ${output} ${error}")
endif()
set(matrix_output "${matrix}/build/out")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${matrix}/bin:$ENV{PATH}" "AILO_MATRIX_TEST=${matrix}"
  "${matrix}/scripts/run_release_matrix.sh" --development --output-directory "${matrix_output}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Release matrix driver failed: ${output} ${error}")
endif()
file(STRINGS "${matrix}/verified-manifest" matrix_manifest)
get_filename_component(matrix_stage "${matrix_manifest}" DIRECTORY)
get_filename_component(matrix_stage_parent "${matrix_stage}" DIRECTORY)
get_filename_component(matrix_stage_name "${matrix_stage}" NAME)
if(NOT matrix_stage_parent STREQUAL "${matrix}/build/packaging" OR
    NOT matrix_stage_name MATCHES "^release-matrix[.]" OR EXISTS "${matrix_stage}")
  message(FATAL_ERROR "Release matrix did not verify and clean a private staging directory")
endif()
file(STRINGS "${matrix}/calls" matrix_calls)
list(FIND matrix_calls "test_release_from_source.sh ${matrix_stage}/libailo-0.0.0.tar.gz" rebuilt)
list(FIND matrix_calls "verify_release_artifacts.sh ${matrix_manifest}" verified)
if(rebuilt LESS 0 OR verified LESS rebuilt)
  message(FATAL_ERROR "Release matrix did not reconstruct its shipped sources before final verification")
endif()
list(FIND matrix_calls "ctest --test-dir ${matrix}/build/x86_64-linux-musl-release --output-on-failure -j1" tested_musl)
list(FIND matrix_calls "test_release_serving.sh ${matrix_stage}/ailo-0.0.0-x86_64-linux-musl.tar.gz ${matrix}/build/x86_64-linux-musl-release ${matrix}/.cache/deps-build/x86_64-linux-musl/parakeet/source/tests/fixtures/two_speakers.wav" tested_serving)
if(tested_musl LESS 0 OR tested_serving LESS_EQUAL tested_musl OR verified LESS tested_serving)
  message(FATAL_ERROR "Release matrix missed staged server inference after the regular musl suite")
endif()
list(FILTER matrix_calls INCLUDE REGEX "^package\\.sh ")
set(expected_calls "")
set(expected_inventory "")
foreach(target x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl arm64-apple-darwin)
  set(flags "")
  if(target STREQUAL "x86_64-linux-musl")
    set(flags " --with-server")
  endif()
  list(APPEND expected_calls
    "package.sh --preset ${target}-release --matrix-stage --output-directory ${matrix_stage} --development${flags}")
  list(APPEND expected_inventory "libailo-0.0.0-${target}.tar.gz")
  if(target STREQUAL "x86_64-linux-musl")
    list(APPEND expected_inventory "ailo-0.0.0-x86_64-linux-musl.tar.gz")
  endif()
endforeach()
list(APPEND expected_inventory libailo-0.0.0.tar.gz lua-ailo-0.0.0.tar.gz
  lua-ailo-0.0.0-1.rockspec lua-ailo-0.0.0-1.src.rock)
file(STRINGS "${matrix}/inventory" actual_inventory)
if(NOT matrix_calls STREQUAL expected_calls OR NOT actual_inventory STREQUAL expected_inventory)
  message(FATAL_ERROR "Unexpected matrix build requests or release inventory: ${matrix_calls}; ${actual_inventory}")
endif()
execute_process(COMMAND sha256sum --strict -c libailo-0.0.0-CHECKSUMS
  WORKING_DIRECTORY "${matrix_output}" RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Release matrix changed artifacts after verification: ${output} ${error}")
endif()
set(matrix_rejected "${matrix}/build/rejected")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${matrix}/bin:$ENV{PATH}" "AILO_MATRIX_TEST=${matrix}"
  AILO_MATRIX_REJECT=1 "${matrix}/scripts/run_release_matrix.sh" --development --output-directory "${matrix_rejected}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
file(GLOB leaked_artifacts "${matrix_rejected}/*")
file(STRINGS "${matrix}/verified-manifest" rejected_manifest)
get_filename_component(rejected_stage "${rejected_manifest}" DIRECTORY)
if(NOT result EQUAL 67 OR leaked_artifacts OR EXISTS "${rejected_stage}")
  message(FATAL_ERROR "A failed verification published artifacts or leaked the stage: ${output} ${error}")
endif()
set(serving_rejected "${matrix}/build/serving-rejected")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${matrix}/bin:$ENV{PATH}" "AILO_MATRIX_TEST=${matrix}"
  AILO_MATRIX_SERVING_REJECT=1 "${matrix}/scripts/run_release_matrix.sh" --development --output-directory "${serving_rejected}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
file(GLOB leaked_artifacts "${serving_rejected}/*" "${matrix}/build/packaging/release-matrix.*")
if(NOT result EQUAL 68 OR leaked_artifacts)
  message(FATAL_ERROR "Failed model serving published artifacts or leaked the stage: ${output} ${error}")
endif()

# Exercise the signed driver sequence in a disposable tree without creating
# release refs. Version/signature validation has its own contract test.
file(COPY "${root}/scripts/package.sh" "${root}/scripts/package_source.sh"
  "${root}/scripts/package_lua.sh" DESTINATION "${matrix}/scripts")
file(WRITE "${matrix}/scripts/release_version.sh" "#!/usr/bin/env bash\n[[ $1 == --require-release ]] && printf '1.2.3\\n'\n")
file(WRITE "${matrix}/bin/git" "#!/usr/bin/env bash\nprintf 'fixture-commit\\n'\n")
file(WRITE "${matrix}/bin/make" "#!/usr/bin/env bash\n[[ $# == 3 && $1 == -C && $3 == clean ]] && exit 75\nexit 1\n")
file(WRITE "${matrix}/scripts/build.sh" [=[#!/usr/bin/env bash
set -euo pipefail
[[ $# == 3 && $1 == --preset && $2 == x86_64-linux-musl-release && $3 == --server ]]
root=$(dirname -- "$(dirname -- "$0")")
mkdir -p "$root/.cache/deps-build/x86_64-linux-musl/llama/source" "$root/build/$2/install"
printf 'target=x86_64-linux-musl\nversion=1.2.3\nsource_commit=fixture-commit\nstrip=/bin/true\n' \
  >"$root/build/$2/install/test-settings.txt"
]=])
file(WRITE "${matrix}/bin/python3" [=[#!/usr/bin/env bash
[[ $# == 3 && $1 == "$AILO_MATRIX_TEST/scripts/generate_native.py" &&
   $2 == --check && $3 == --require-complete &&
   -d "$AILO_MATRIX_TEST/.cache/deps-build/x86_64-linux-gnu/llama/source" ]] && exit 77
[[ $# == 5 && $1 == "$AILO_MATRIX_TEST/scripts/generate_native.py" &&
   $2 == --check && $3 == --require-complete && $4 == --llama-source &&
   $5 == "$AILO_MATRIX_TEST/.cache/deps-build/x86_64-linux-musl/llama/source" &&
   -d $5 ]] && exit 76
exit 1
]=])
file(WRITE "${matrix}/scripts/deps.sh" [=[#!/usr/bin/env bash
set -euo pipefail
[[ $# == 4 && $1 == --target && $2 == x86_64-linux-gnu && $3 == --component && $4 == llama ]]
mkdir -p "$AILO_MATRIX_TEST/.cache/deps-build/$2/llama/source"
]=])
foreach(stub zip unzip luarocks)
  file(WRITE "${matrix}/bin/${stub}" "#!/usr/bin/env bash\nexit 1\n")
  file(CHMOD "${matrix}/bin/${stub}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endforeach()
foreach(stub bin/git bin/make bin/python3 scripts/release_version.sh scripts/build.sh scripts/deps.sh)
  file(CHMOD "${matrix}/${stub}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endforeach()
set(release_environment "${CMAKE_COMMAND}" -E env "PATH=${matrix}/bin:$ENV{PATH}" "AILO_MATRIX_TEST=${matrix}")
execute_process(COMMAND ${release_environment} "${matrix}/scripts/run_release_matrix.sh"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 75)
  message(FATAL_ERROR "A cold release matrix must reach clean before checking facade inputs: ${output} ${error}")
endif()
execute_process(COMMAND ${release_environment} "${matrix}/scripts/package.sh" --server
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 76)
  message(FATAL_ERROR "A cold server package must check the facade with its prepared llama sources: ${output} ${error}")
endif()
foreach(package package_source.sh package_lua.sh)
  file(REMOVE_RECURSE "${matrix}/.cache/deps-build/x86_64-linux-gnu")
  execute_process(COMMAND ${release_environment} "${matrix}/scripts/${package}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result EQUAL 77)
    message(FATAL_ERROR "${package} must prepare pinned headers before checking the facade: ${output} ${error}")
  endif()
endforeach()

file(REMOVE_RECURSE "${work}")
message(STATUS "Bash/CMake drivers, preset inheritance, and offline dependency reconstruction: passed")
