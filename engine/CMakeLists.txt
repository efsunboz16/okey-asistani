cmake_minimum_required(VERSION 3.20)
project(okey_engine VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OKEY_BUILD_TESTS "GoogleTest testlerini derle" ON)
option(OKEY_BUILD_PYTHON "pybind11 Python modülünü derle" OFF)

# scikit-build-core ile derlenirken yalnızca Python modülü gerekir.
if(SKBUILD)
  set(OKEY_BUILD_TESTS OFF)
  set(OKEY_BUILD_PYTHON ON)
endif()

# Çekirdek kaynakları: Android (JSI) derlemesi de bu listeyi kullanır.
include(${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake)

add_library(okey_core STATIC ${OKEY_CORE_SOURCES})
target_include_directories(okey_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
  target_compile_options(okey_core PUBLIC /utf-8 /W4 /permissive-)
else()
  target_compile_options(okey_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(OKEY_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  enable_testing()
  file(GLOB OKEY_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
  add_executable(okey_tests ${OKEY_TEST_SOURCES})
  target_link_libraries(okey_tests PRIVATE okey_core GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(okey_tests)
endif()

option(OKEY_BUILD_BENCH "Mikro kıyaslama aracını derle" ON)
if(OKEY_BUILD_BENCH AND NOT SKBUILD)
  add_executable(okey_bench bench/bench_main.cpp)
  target_link_libraries(okey_bench PRIVATE okey_core)
endif()

if(OKEY_BUILD_PYTHON)
  find_package(Python 3.10 REQUIRED COMPONENTS Interpreter Development.Module)
  find_package(pybind11 CONFIG REQUIRED)
  pybind11_add_module(okey_engine bindings/python/module.cpp)
  target_link_libraries(okey_engine PRIVATE okey_core)
  install(TARGETS okey_engine DESTINATION .)
endif()
