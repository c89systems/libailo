# In-tree RF-DETR fork; GGML is supplied by libailo, never built here.
add_library(ailo-rfdetr STATIC
  src/common.cpp src/backend.cpp src/model_loader.cpp src/image_io.cpp
  src/dinov2.cpp src/projector.cpp src/two_stage.cpp src/transformer_ops.cpp
  src/decoder.cpp src/heads.cpp src/segmentation.cpp src/rfdetr_model.cpp
  src/trace.cpp src/postprocess.cpp)
target_include_directories(ailo-rfdetr PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(ailo-rfdetr SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
target_link_libraries(ailo-rfdetr PRIVATE ggml)
target_compile_features(ailo-rfdetr PRIVATE cxx_std_17)
target_compile_options(ailo-rfdetr PRIVATE -Wall -Wextra -Wpedantic -fvisibility=hidden -fvisibility-inlines-hidden)
set_target_properties(ailo-rfdetr PROPERTIES POSITION_INDEPENDENT_CODE ON)
