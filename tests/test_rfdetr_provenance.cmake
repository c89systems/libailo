# Imported build sources must carry their own notices in addition to packaging.
file(GLOB_RECURSE files "${AILO_ROOT}/vendor/rfdetr/src/*.cpp" "${AILO_ROOT}/vendor/rfdetr/src/*.c"
  "${AILO_ROOT}/vendor/rfdetr/src/*.hpp" "${AILO_ROOT}/vendor/rfdetr/include/*.h"
  "${AILO_ROOT}/vendor/rfdetr/scripts/*.py"
  "${AILO_ROOT}/vendor/rfdetr/third_party/stb/*.h")
foreach(path IN LISTS files)
  file(READ "${path}" header LIMIT 1400)
  foreach(required "Derived from" "https://github.com/" "Copyright" "SPDX-License-Identifier:" "C89 Systems AB")
    string(FIND "${header}" "${required}" found)
    if(found EQUAL -1)
      message(FATAL_ERROR "Imported source lacks inline ${required}: ${path}")
    endif()
  endforeach()
  if(path MATCHES "/third_party/stb/")
    set(copyright "Copyright (c) 2017 Sean Barrett")
  else()
    set(copyright "Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.")
  endif()
  string(FIND "${header}" "${copyright}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "Imported source lacks upstream copyright: ${path}")
  endif()
endforeach()
