# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 YearNorth
# Same build as EasyMatrix and MultiMonitor: no Xcode, no plugin template. macOS arm64 links to the
# OBS.app installed on this Mac; Windows x64/ARM64 is cross-compiled with clang-cl (cmake/*-clang-cl.cmake).
cmake_minimum_required(VERSION 3.24)
project(quick-overlay VERSION 1.2.0 LANGUAGES CXX)
# The OBS release this plugin is built and verified against (same as EasyMatrix).
set(QUICKOVERLAY_TESTED_OBS "33.0.1")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Export only the module entry points.
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  add_compile_options(/utf-8)
endif()

set(OBS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.deps/obs-src" CACHE PATH "OBS headers (libobs, frontend/api)")
set(OBS_APP_PATH "/Applications/OBS.app" CACHE PATH "Installed OBS application on macOS")
set(OBS_INSTALL_PATH "C:/Program Files/obs-studio" CACHE PATH "Installed OBS directory on Windows")
set(OBS_IMPORT_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/obs-libs" CACHE PATH "obs.lib and obs-frontend-api.lib on Windows")
set(SIMDE_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.deps/simde-0.8.2" CACHE PATH "SIMDe headers required by libobs")

# In a cross build .deps/qt6 is the host Qt (QT_HOST_PATH); the toolchain points at the target Qt.
if(NOT CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt6/lib/cmake/Qt6/Qt6Config.cmake")
  list(PREPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt6")
endif()
# OBS 33.0.1 ships Qt 6.11.1.
find_package(Qt6 6.11 REQUIRED COMPONENTS Core Gui Widgets)
# QZipReader (QtCore's private zip reader, exported by the QtCore OBS ships) reads Excel workbooks.
find_package(Qt6 6.11 REQUIRED COMPONENTS CorePrivate)

if(NOT EXISTS "${OBS_SOURCE_DIR}/libobs/obs.h")
  message(FATAL_ERROR "OBS headers missing: run scripts/bootstrap-macos.py (and scripts/bootstrap-windows-cross.sh for Windows).")
endif()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/obs-config")
file(WRITE "${CMAKE_BINARY_DIR}/obs-config/obsconfig.h" "#pragma once\n#define OBS_RELEASE_CANDIDATE 0\n#define OBS_BETA 0\n")
add_library(OBS::libobs SHARED IMPORTED)
add_library(OBS::obs-frontend-api SHARED IMPORTED)
set_target_properties(OBS::libobs PROPERTIES
  INTERFACE_INCLUDE_DIRECTORIES "${OBS_SOURCE_DIR}/libobs;${CMAKE_BINARY_DIR}/obs-config;${SIMDE_INCLUDE_DIR}")
set_target_properties(OBS::obs-frontend-api PROPERTIES
  INTERFACE_INCLUDE_DIRECTORIES "${OBS_SOURCE_DIR}/frontend/api")
if(APPLE)
  set_target_properties(OBS::libobs PROPERTIES
    IMPORTED_LOCATION "${OBS_APP_PATH}/Contents/Frameworks/libobs.framework/libobs")
  set_target_properties(OBS::obs-frontend-api PROPERTIES
    IMPORTED_LOCATION "${OBS_APP_PATH}/Contents/Frameworks/libobs-frontend-api.1.dylib")
elseif(WIN32)
  set_target_properties(OBS::libobs PROPERTIES
    IMPORTED_IMPLIB "${OBS_IMPORT_LIBS}/obs.lib"
    IMPORTED_LOCATION "${OBS_INSTALL_PATH}/bin/64bit/obs.dll")
  set_target_properties(OBS::obs-frontend-api PROPERTIES
    IMPORTED_IMPLIB "${OBS_IMPORT_LIBS}/obs-frontend-api.lib"
    IMPORTED_LOCATION "${OBS_INSTALL_PATH}/bin/64bit/obs-frontend-api.dll")
else()
  message(FATAL_ERROR "QuickOverlay targets macOS and Windows.")
endif()

file(GLOB QUICKOVERLAY_LOCALES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/*.ini")

# Themes, templates, lists, rundown, channel rules and their saved format: QtCore only, no OBS,
# with tests of their own.
add_library(qo-model STATIC
  src/model/project.cpp src/model/project.hpp
  src/model/csv.cpp src/model/csv.hpp
  src/model/channel-state.cpp src/model/channel-state.hpp
  src/model/sources.cpp src/model/sources.hpp
  src/model/integration.cpp src/model/integration.hpp
  src/model/locale-text.cpp src/model/locale-text.hpp)
target_include_directories(qo-model PUBLIC src)
target_link_libraries(qo-model PUBLIC Qt6::Core PRIVATE Qt6::CorePrivate)

add_library(quick-overlay MODULE
  src/plugin-main.cpp
  src/controller/overlay-controller.cpp src/controller/overlay-controller.hpp
  src/obs/channel-source.cpp src/obs/channel-source.hpp
  src/obs/integration.cpp src/obs/integration.hpp
  src/net/http-get.cpp src/net/http-get.hpp
  src/obs/layer-scene.cpp src/obs/layer-scene.hpp
  src/surface/render-surface.cpp src/surface/render-surface.hpp
  src/ui/template-preview.cpp src/ui/template-preview.hpp
  src/ui/template-editor.cpp src/ui/template-editor.hpp
  src/ui/rundown-dialog.cpp src/ui/rundown-dialog.hpp
  src/obs/overlay-hub.cpp src/obs/overlay-hub.hpp
  src/obs/overlay-renderer.cpp src/obs/overlay-renderer.hpp
  src/ui/about.cpp src/ui/about.hpp
  src/ui/look.cpp src/ui/look.hpp
  src/ui/overlay-dock.cpp src/ui/overlay-dock.hpp
  src/obs/locale.cpp
  src/obs/remote.cpp src/obs/remote.hpp lib/obs-websocket-api.h)
target_include_directories(quick-overlay PRIVATE src lib)
# The words the user reads, built into the plugin (src/obs/locale.cpp): right whatever folder OBS
# loads it from. data/locale is still installed beside it, as before.
qt_add_resources(quick-overlay quick-overlay-locale PREFIX "/quick-overlay/locale"
  BASE "${CMAKE_CURRENT_SOURCE_DIR}/data/locale" FILES ${QUICKOVERLAY_LOCALES})
target_link_libraries(quick-overlay PRIVATE qo-model OBS::libobs OBS::obs-frontend-api Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_definitions(quick-overlay PRIVATE QT_NO_KEYWORDS
  QUICKOVERLAY_VERSION="${PROJECT_VERSION}" QUICKOVERLAY_TESTED_OBS="${QUICKOVERLAY_TESTED_OBS}")
set_target_properties(quick-overlay PROPERTIES PREFIX "")
# Links (Google Sheets) are downloaded with the system's own library: libcurl on macOS, WinHTTP
# on Windows. Qt Network is not used: OBS ships it without its TLS plugins.
if(APPLE)
  target_link_libraries(quick-overlay PRIVATE curl)
elseif(WIN32)
  target_link_libraries(quick-overlay PRIVATE winhttp)
endif()

if(APPLE)
  # OBS reads the module's data (locale/) from the bundle's Resources folder.
  target_sources(quick-overlay PRIVATE ${QUICKOVERLAY_LOCALES})
  set_source_files_properties(${QUICKOVERLAY_LOCALES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/locale)
  set_target_properties(quick-overlay PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION plugin
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
    BUILD_RPATH "${OBS_APP_PATH}/Contents/Frameworks"
    INSTALL_RPATH "@executable_path/../Frameworks")
  # Ad hoc signature of the whole bundle, resources included, as MultiMonitor does: a target of
  # its own, run on every build, so a changed locale file never leaves the signature stale.
  add_custom_target(quick-overlay-sign ALL
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:quick-overlay>"
    DEPENDS quick-overlay
    VERBATIM)
  install(TARGETS quick-overlay LIBRARY DESTINATION . BUNDLE DESTINATION .)
else()
  enable_language(RC)
  configure_file(cmake/version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version.rc" @ONLY)
  target_sources(quick-overlay PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
  # OBS plugins folder layout: quick-overlay/bin/64bit/quick-overlay.dll + quick-overlay/data/.
  # Both the x64 and the ARM64 OBS packages use bin/64bit.
  install(TARGETS quick-overlay RUNTIME DESTINATION quick-overlay/bin/64bit LIBRARY DESTINATION quick-overlay/bin/64bit)
  install(FILES ${QUICKOVERLAY_LOCALES} DESTINATION quick-overlay/data/locale)
endif()

foreach(_target qo-model quick-overlay)
  if(MSVC)
    target_compile_options(${_target} PRIVATE /W4)
  else()
    target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endforeach()

# Tests run on the build machine only: not in a cross build.
option(QUICKOVERLAY_BUILD_TESTS "Build the tests" ON)
if(QUICKOVERLAY_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
  enable_testing()
  foreach(_test model csv channel sources integration locale-text)
    add_executable(qo-${_test}-tests tests/${_test}-tests.cpp)
    # QtGui for QColor: the model tests check the preset themes' contrast.
    target_link_libraries(qo-${_test}-tests PRIVATE qo-model Qt6::Gui Qt6::CorePrivate)
    target_compile_definitions(qo-${_test}-tests PRIVATE QUICKOVERLAY_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ${_test} COMMAND qo-${_test}-tests)
  endforeach()
  # Every text the code uses is in both locales.
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME locale COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/scripts/check-locale.py ${CMAKE_SOURCE_DIR})
  endif()
endif()
