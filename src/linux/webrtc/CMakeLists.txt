# libkannu_webrtc.so: the call engine on LiveKit's build of WebRTC, compiled with clang against
# the libc++ that build carries and linked with every symbol of libwebrtc.a hidden, so it exports
# the C functions of include/kannu_webrtc.h alone. The top-level build makes it as a project of
# its own, since the rest of the app is built with the system's compiler and C++ library.
cmake_minimum_required(VERSION 3.28)
project(kannu_webrtc LANGUAGES CXX)

set(KANNU_WEBRTC_DIR "" CACHE PATH "The unpacked webrtc-linux-x64-release archive")
if(NOT EXISTS "${KANNU_WEBRTC_DIR}/lib/libwebrtc.a")
  message(FATAL_ERROR "No libwebrtc.a under KANNU_WEBRTC_DIR: ${KANNU_WEBRTC_DIR}")
endif()
find_package(Threads REQUIRED)
find_package(X11 REQUIRED)

set(_include "${KANNU_WEBRTC_DIR}/include")
add_library(kannu_webrtc SHARED src/call_engine.cc src/silent_audio_device.cc)
target_include_directories(kannu_webrtc PRIVATE include src)
target_include_directories(kannu_webrtc SYSTEM BEFORE PRIVATE
  "${_include}/third_party/libc++/src/include" "${_include}/third_party/libc++abi/src/include"
  "${_include}/buildtools/third_party/libc++" "${_include}" "${_include}/out-x64-release/gen"
  "${_include}/third_party/abseil-cpp" "${_include}/third_party/libyuv/include")
# As WebRTC's own ninja files compile against these headers.
target_compile_options(kannu_webrtc PRIVATE -std=c++20 -fno-exceptions -nostdinc++
  -fvisibility=hidden -fvisibility-inlines-hidden -Wall -Wno-unused-parameter)
target_compile_definitions(kannu_webrtc PRIVATE WEBRTC_POSIX WEBRTC_LINUX WEBRTC_USE_H264 NDEBUG
  _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE _LIBCPP_DISABLE_VISIBILITY_ANNOTATIONS
  _LIBCXXABI_DISABLE_VISIBILITY_ANNOTATIONS _LIBCPP_INSTRUMENTED_WITH_ASAN=0
  ABSL_ALLOCATOR_NOTHROW=1)
target_link_options(kannu_webrtc PRIVATE -nostdlib++ -Wl,--exclude-libs,ALL -Wl,-z,defs
  -Wl,--gc-sections "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
set_target_properties(kannu_webrtc PROPERTIES LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
target_link_libraries(kannu_webrtc PRIVATE "${KANNU_WEBRTC_DIR}/lib/libwebrtc.a" X11::X11
  Threads::Threads ${CMAKE_DL_LIBS} m)
