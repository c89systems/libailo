file(MAKE_DIRECTORY "${AILO_WORK}")
execute_process(COMMAND "${AILO_PYTHON}" "${AILO_ROOT}/tests/rfdetr_conversion_data.py" "${AILO_WORK}"
  RESULT_VARIABLE generated OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT generated EQUAL 0)
  message(FATAL_ERROR "Converter metadata generation failed: ${output}${error}")
endif()
execute_process(COMMAND ${AILO_RUNNER} "${AILO_NATIVE}" --conversion "${AILO_WORK}"
  RESULT_VARIABLE checked OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT checked EQUAL 0)
  message(FATAL_ERROR "Converted class mapping mismatch: ${output}${error}")
endif()
foreach(case bad-count bad-type bad-nul bad-size)
  execute_process(COMMAND "${AILO_PYTHON}" "${AILO_ROOT}/tests/rfdetr_conversion_data.py" "${AILO_WORK}" "${case}"
    RESULT_VARIABLE rejected OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(rejected EQUAL 0 OR NOT error MATCHES "ValueError: checkpoint class_names")
    message(FATAL_ERROR "Converter did not reject ${case}: ${output}${error}")
  endif()
endforeach()
