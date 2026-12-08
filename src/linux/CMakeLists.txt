cmake_minimum_required(VERSION 3.28)
project(kannu VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Threads REQUIRED)

# Marmot C from the MDK release the Apple app's MarmotKit comes from, pinned by the checksum of
# its archive. To move it, take both from the release's .sha256 and move MarmotKit with it.
set(KANNU_MARMOT_C_VERSION 0.21.0)
set(KANNU_MARMOT_C_SHA256 5f665925e7ec1ccd179fa92c262527f8f32e38ca735f89d357b3f5cdfe108910)
set(KANNU_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/deps" CACHE PATH
    "Where downloaded dependencies are kept")

set(_marmot_name "marmot-c-linux-x86_64-${KANNU_MARMOT_C_VERSION}.zip")
set(_marmot_zip "${KANNU_DEPS_DIR}/${_marmot_name}")
set(KANNU_MARMOT_C_DIR "${KANNU_DEPS_DIR}/marmot-c/marmot-c-${KANNU_MARMOT_C_VERSION}")
if(NOT EXISTS "${KANNU_MARMOT_C_DIR}/include/marmot.h")
  message(STATUS "Downloading ${_marmot_name}, 233 MB")
  set(_releases "https://github.com/marmot-protocol/mdk/releases/download")
  file(DOWNLOAD "${_releases}/marmotc-v${KANNU_MARMOT_C_VERSION}/${_marmot_name}"
    "${_marmot_zip}" EXPECTED_HASH SHA256=${KANNU_MARMOT_C_SHA256} STATUS _status)
  list(GET _status 0 _code)
  if(NOT _code EQUAL 0)
    message(FATAL_ERROR "Downloading Marmot C failed: ${_status}")
  endif()
  file(ARCHIVE_EXTRACT INPUT "${_marmot_zip}" DESTINATION "${KANNU_DEPS_DIR}/marmot-c")
endif()

# The library has no SONAME, so it is linked by name and found through the build's RPATH.
add_library(marmot_c SHARED IMPORTED)
set_target_properties(marmot_c PROPERTIES
  IMPORTED_LOCATION "${KANNU_MARMOT_C_DIR}/lib/libmarmot_c.so"
  IMPORTED_NO_SONAME TRUE
  INTERFACE_INCLUDE_DIRECTORIES "${KANNU_MARMOT_C_DIR}/include")

# Everything that is not a view, as KannuCore is on the Mac.
add_library(kannu_core STATIC
  core/src/configuration.cpp
  core/src/kannu_client.cpp
  core/src/mapping.cpp)
target_include_directories(kannu_core PUBLIC core/include PRIVATE core/src)
target_link_libraries(kannu_core PRIVATE marmot_c Threads::Threads)
target_compile_options(kannu_core PRIVATE -Wall -Wextra)

option(KANNU_BUILD_TESTS "Build the tests of kannu_core" ON)
if(KANNU_BUILD_TESTS)
  enable_testing()
  find_package(GTest 1.14 REQUIRED)
  include(GoogleTest)

  # No test may reach the desktop's keyring: with the session bus pointed nowhere, a call that
  # would fails instead.
  set(_no_keyring "DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent/kannu-tests-use-no-keyring")

  add_executable(kannu_core_tests
    core/tests/client_tests.cpp
    core/tests/configuration_tests.cpp
    core/tests/mapping_tests.cpp)
  target_include_directories(kannu_core_tests PRIVATE core/src core/tests)
  target_link_libraries(kannu_core_tests PRIVATE kannu_core marmot_c GTest::gtest_main)
  gtest_discover_tests(kannu_core_tests PROPERTIES ENVIRONMENT "${_no_keyring}")

  # Runs only with KANNU_RELAY_TESTS=1; skipped otherwise.
  add_executable(kannu_relay_tests core/tests/relay_tests.cpp)
  target_include_directories(kannu_relay_tests PRIVATE core/tests)
  target_link_libraries(kannu_relay_tests PRIVATE kannu_core GTest::gtest_main)
  gtest_discover_tests(kannu_relay_tests PROPERTIES ENVIRONMENT "${_no_keyring}" TIMEOUT 300)
endif()
