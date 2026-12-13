cmake_minimum_required(VERSION 3.13)

# app/modules/okey-engine/android -> depo kökü
get_filename_component(OKEY_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
include(${OKEY_REPO_ROOT}/engine/sources.cmake)

add_library(okey_engine_jsi STATIC
  ${OKEY_CORE_SOURCES}
  ${OKEY_REPO_ROOT}/engine/bindings/jsi/OkeyEngineModule.cpp
)

target_compile_features(okey_engine_jsi PUBLIC cxx_std_20)

target_include_directories(okey_engine_jsi PUBLIC
  ${OKEY_REPO_ROOT}/engine/bindings/jsi
  ${OKEY_CORE_INCLUDE_DIR}
)

# react_codegen_OkeyEngineSpec: spec'ten üretilen OkeyEngineSpecJSI.h (uygulama codegen'i).
target_link_libraries(okey_engine_jsi
  react_codegen_OkeyEngineSpec
  reactnative
  jsi
)
