# Minimum supported SDK interfaces. Acquisition versions and digests belong
# in dependencies.json and may be newer than these compatibility baselines.
set(AILO_CPKT_BASELINE 0.8.0)
set(AILO_CPKTMISC_BASELINE 0.4.0)
set(AILO_CURL_BASELINE 8.22.0)
set(AILO_OPENSSL_BASELINE 3.6.5)
set(AILO_LIBXML2_BASELINE 2.15.4)
set(AILO_ZLIB_BASELINE 1.3.2)
set(AILO_NGHTTP2_BASELINE 1.70.0)
set(AILO_LIBSSH2_BASELINE 1.11.1)
set(AILO_FFI_BASELINE 3.8.0)
set(AILO_LONEJSON_BASELINE 0.50.0)
set(AILO_PSLOG_BASELINE 0.13.0)
set(AILO_LQL_BASELINE 0.4.1)
set(AILO_SPIRV_HEADERS_BASELINE 1.5.5)
set(AILO_LOCKDC_BASELINE 0.31.0)
# libailo compiles against ABI 9 receiver layouts. 0.32.0 starts ABI 10.
set(AILO_LOCKDC_ABI_BREAK 0.32.0)
set(AILO_LOCKDC_RANGE "${AILO_LOCKDC_BASELINE}...<${AILO_LOCKDC_ABI_BREAK}")
