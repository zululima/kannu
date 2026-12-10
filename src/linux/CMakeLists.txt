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

# LiveKit's build of WebRTC M150 for Linux, pinned by the checksum GitHub lists for the archive.
# The Apple app's build of the same branch is pinned in src/apple/KannuCore/Package.swift.
set(KANNU_WEBRTC_RELEASE webrtc-a6e4448)
set(KANNU_WEBRTC_SHA256 f132b5744dc5b3d0a4a5cf5e06b8331a0a71fc955e73901cacb9f0ca027031fa)
set(_webrtc_name "webrtc-linux-x64-release.zip")
set(_webrtc_zip "${KANNU_DEPS_DIR}/${_webrtc_name}")
set(KANNU_WEBRTC_DIR "${KANNU_DEPS_DIR}/webrtc/linux-x64-release")
if(NOT EXISTS "${KANNU_WEBRTC_DIR}/lib/libwebrtc.a")
  message(STATUS "Downloading ${_webrtc_name}, 156 MB")
  file(DOWNLOAD
    "https://github.com/livekit/rust-sdks/releases/download/${KANNU_WEBRTC_RELEASE}/${_webrtc_name}"
    "${_webrtc_zip}" EXPECTED_HASH SHA256=${KANNU_WEBRTC_SHA256} STATUS _status)
  list(GET _status 0 _code)
  if(NOT _code EQUAL 0)
    message(FATAL_ERROR "Downloading WebRTC failed: ${_status}")
  endif()
  file(ARCHIVE_EXTRACT INPUT "${_webrtc_zip}" DESTINATION "${KANNU_DEPS_DIR}/webrtc")
endif()

# WebRTC brings its own libc++, so the call engine is a project of its own, built with clang
# against that library and sealed in libkannu_webrtc.so, which exports C functions only. Every
# other target keeps the system's compiler and libstdc++. src/docs/design.md has the reasons.
include(ExternalProject)
if(POLICY CMP0225)
  cmake_policy(SET CMP0225 NEW)
endif()
find_program(KANNU_CLANGXX NAMES clang++ REQUIRED)
set(_webrtc_build "${CMAKE_BINARY_DIR}/kannu_webrtc")
ExternalProject_Add(kannu_webrtc_build
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/webrtc"
  BINARY_DIR "${_webrtc_build}"
  CMAKE_GENERATOR "${CMAKE_GENERATOR}"
  CMAKE_ARGS -DCMAKE_CXX_COMPILER=${KANNU_CLANGXX} -DCMAKE_BUILD_TYPE=Release
    -DKANNU_WEBRTC_DIR=${KANNU_WEBRTC_DIR}
  BUILD_ALWAYS ON
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS "${_webrtc_build}/libkannu_webrtc.so")
add_library(kannu_webrtc SHARED IMPORTED)
set_target_properties(kannu_webrtc PROPERTIES
  IMPORTED_LOCATION "${_webrtc_build}/libkannu_webrtc.so"
  IMPORTED_SONAME "libkannu_webrtc.so"
  INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/webrtc/include")
add_dependencies(kannu_webrtc kannu_webrtc_build)

# Everything that is not a view, as KannuCore is on the Mac.
add_library(kannu_core STATIC
  core/src/call_signal.cpp
  core/src/configuration.cpp
  core/src/json.cpp
  core/src/kannu_client.cpp
  core/src/mapping.cpp
  core/src/voice_room.cpp
  core/src/webrtc_call_engine.cpp)
target_include_directories(kannu_core PUBLIC core/include PRIVATE core/src)
target_link_libraries(kannu_core PRIVATE marmot_c kannu_webrtc Threads::Threads)
target_compile_options(kannu_core PRIVATE -Wall -Wextra)

# A ChatService that answers from memory and a CallEngine that connects nothing, for the tests
# and the pictures of the views.
add_library(kannu_testing STATIC core/testing/fake_chat_service.cpp)
target_include_directories(kannu_testing PUBLIC core/testing)
target_link_libraries(kannu_testing PUBLIC kannu_core Threads::Threads)

# The Qt layer: view models over ChatService, the QML views and the app. Everything above
# needs no Qt.
option(KANNU_BUILD_APP "Build the view models, the views and the kannu app" ON)
if(KANNU_BUILD_APP)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Widgets)
  qt_standard_project_setup(REQUIRES 6.8)
  set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

  # One QObject view model per screen, as the Swift ones in KannuCore's ViewModels.
  qt_add_library(kannu_models STATIC
    models/src/background.h
    models/src/chat_list_model.cpp
    models/src/conversation_model.cpp
    models/src/group_models.cpp
    models/src/rows.cpp
    models/src/session_model.cpp
    models/src/sign_in_model.cpp
    models/src/view_model.cpp
    models/src/voice_room_model.cpp
    models/include/kannu/models/chat_list_model.h
    models/include/kannu/models/conversation_model.h
    models/include/kannu/models/enums.h
    models/include/kannu/models/group_models.h
    models/include/kannu/models/rows.h
    models/include/kannu/models/session_model.h
    models/include/kannu/models/sign_in_model.h
    models/include/kannu/models/view_model.h
    models/include/kannu/models/voice_room_model.h)
  qt_add_qml_module(kannu_models URI Kannu.Models VERSION 1.0)
  # The generated type registration includes each header by its bare name.
  target_include_directories(kannu_models PUBLIC models/include
    PRIVATE models/src models/include/kannu/models)
  target_link_libraries(kannu_models PUBLIC kannu_core Qt6::Core Qt6::Qml)
  target_compile_options(kannu_models PRIVATE -Wall -Wextra)

  # The QML views. No logic beyond bindings: every value comes from a view model.
  set_source_files_properties(views/Texts.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
  qt_add_library(kannu_views STATIC)
  qt_add_qml_module(kannu_views URI Kannu.Views VERSION 1.0
    QML_FILES
      views/Main.qml
      views/Texts.qml
      views/WelcomeView.qml
      views/SignInView.qml
      views/ChatsView.qml
      views/ChatListView.qml
      views/ConversationView.qml
      views/MemberEntrySection.qml
      views/NotAddedSection.qml
      views/NewGroupView.qml
      views/InviteView.qml
      views/ProfileView.qml
      views/ErrorDialog.qml
      views/VoiceRoomBar.qml
      views/VoiceRoomControls.qml
    IMPORTS Kannu.Models)
  target_link_libraries(kannu_views PRIVATE Qt6::Quick Qt6::QuickControls2)

  qt_add_executable(kannu app/main.cpp)
  target_link_libraries(kannu PRIVATE kannu_core kannu_models kannu_modelsplugin kannu_views
    kannu_viewsplugin Qt6::Widgets Qt6::Quick Qt6::QuickControls2)
endif()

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
    core/tests/mapping_tests.cpp
    core/tests/voice_room_tests.cpp)
  target_include_directories(kannu_core_tests PRIVATE core/src core/tests)
  target_link_libraries(kannu_core_tests PRIVATE kannu_core kannu_testing marmot_c
    GTest::gtest_main)
  gtest_discover_tests(kannu_core_tests PROPERTIES ENVIRONMENT "${_no_keyring}")

  # Real WebRTC between engines in one process: no sound device, loopback addresses only, no
  # STUN server.
  add_executable(kannu_call_tests core/tests/webrtc_call_engine_tests.cpp)
  target_link_libraries(kannu_call_tests PRIVATE kannu_core kannu_testing GTest::gtest_main)
  gtest_discover_tests(kannu_call_tests PROPERTIES ENVIRONMENT "${_no_keyring}" TIMEOUT 120)

  # Runs only with KANNU_RELAY_TESTS=1; skipped otherwise.
  add_executable(kannu_relay_tests core/tests/relay_tests.cpp)
  target_include_directories(kannu_relay_tests PRIVATE core/tests)
  target_link_libraries(kannu_relay_tests PRIVATE kannu_core GTest::gtest_main)
  gtest_discover_tests(kannu_relay_tests PROPERTIES ENVIRONMENT "${_no_keyring}" TIMEOUT 300)

  if(KANNU_BUILD_APP)
    # The view models against the fake service. No window, keyring or network.
    add_executable(kannu_models_tests
      models/tests/main.cpp
      models/tests/session_tests.cpp
      models/tests/chat_tests.cpp
      models/tests/group_tests.cpp
      models/tests/voice_room_tests.cpp)
    target_link_libraries(kannu_models_tests PRIVATE kannu_models kannu_testing GTest::gtest)
    gtest_discover_tests(kannu_models_tests
      PROPERTIES ENVIRONMENT "${_no_keyring};QT_QPA_PLATFORM=offscreen")

    # Draws each view over the fake service into a PNG, offscreen. Not a test: run by hand.
    qt_add_executable(kannu_view_shots models/tests/view_shots.cpp)
    target_link_libraries(kannu_view_shots PRIVATE kannu_models kannu_modelsplugin kannu_views
      kannu_viewsplugin kannu_testing Qt6::Widgets Qt6::Quick Qt6::QuickControls2)
  endif()
endif()
