execute_process(COMMAND ${AILO_RUNNER} "${AILO_PROGRAM}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "QEMU glibc guarded workers failed: ${result}: ${output}${error}")
endif()
# With the same binary, stock QEMU either has working guards or exposes its
# unsupported MADV guard. A launch error is not the expected guard failure.
execute_process(COMMAND ${AILO_CONTROL} "${AILO_PROGRAM}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0)
  message(STATUS "Stock QEMU guard protection works as well")
elseif(NOT result EQUAL 1 OR NOT error MATCHES "Worker stack guard did not fault")
  message(FATAL_ERROR "Unexpected QEMU guard control: ${result}: ${output}${error}")
endif()
