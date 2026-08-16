# MicroTFLite v1.0.4 本地组件（阶段 3b 唤醒词）：voice_wake_model 直接用 TFLM API。
# tensorflow/lite 全量（含 kernels/cmsis_nn：Register_CONV_2D/Depthwise/FullyConnected
# 只定义在那里，被 voice_wake_model 的 MicroMutableOpResolver 引用）；cmsis_nn/Source
# 提供其依赖的 arm_nn* 实现，在 Xtensa 上走 reference 分支（PIO 全量编已验证）。
file(GLOB_RECURSE SOURCES
  ${CMAKE_CURRENT_LIST_DIR}/src/tensorflow/**/*.cpp
  ${CMAKE_CURRENT_LIST_DIR}/src/tensorflow/**/*.c)
file(GLOB_RECURSE CMSIS_NN_SOURCES
  ${CMAKE_CURRENT_LIST_DIR}/src/third_party/cmsis_nn/Source/*.c)
# micro_time.cpp 的 GetCurrentTimeTicks 依赖 MicroTFLite 时钟端口（Arduino 实现）
list(APPEND SOURCES
  ${CMSIS_NN_SOURCES}
  ${CMAKE_CURRENT_LIST_DIR}/src/peripherals/utility_arduino.cpp)

idf_component_register(
  SRCS ${SOURCES}
  INCLUDE_DIRS "src" "src/third_party/flatbuffers/include"
  PRIV_REQUIRES log espressif__arduino-esp32)
