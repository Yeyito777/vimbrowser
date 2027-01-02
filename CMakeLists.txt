cmake_minimum_required(VERSION 3.21)
project(vimbrowser LANGUAGES C CXX)

# Shell rebuilds should take seconds: reuse objects across clean/rebuilt build
# dirs when ccache is available (disable with -DVIMBROWSER_CCACHE=OFF).
option(VIMBROWSER_CCACHE "Use ccache for the vimbrowser shell when available" ON)
if(VIMBROWSER_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
  find_program(VIMBROWSER_CCACHE_PROGRAM ccache)
  if(VIMBROWSER_CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${VIMBROWSER_CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${VIMBROWSER_CCACHE_PROGRAM}")
    set(CMAKE_OBJCXX_COMPILER_LAUNCHER "${VIMBROWSER_CCACHE_PROGRAM}")
  endif()
endif()
include(CTest)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CEF_ROOT "" CACHE PATH "Source-built vimbrowser CEF distribution root")
if(NOT CEF_ROOT)
  message(FATAL_ERROR
    "CEF_ROOT must point to a distribution built from backend/chromium")
endif()
set(VIMBROWSER_DEFAULT_PROFILE_DIR "" CACHE PATH
    "Persistent profile used when --profile-dir is not supplied")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")

find_package(CEF REQUIRED)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # CEF defaults to looking in the caller's working directory.
  list(REMOVE_ITEM CEF_LINKER_FLAGS "-Wl,-rpath,.")
endif()

find_package(PkgConfig REQUIRED)
# Query each package separately so FindPkgConfig caches its system include
# paths under the same name on the first and subsequent configurations.
pkg_check_modules(SCORE_CURL REQUIRED IMPORTED_TARGET libcurl)
pkg_check_modules(SCORE_CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(SCORE_RSVG REQUIRED IMPORTED_TARGET librsvg-2.0)

if(OS_MAC)
  # std::to_chars for floating point (json_output.cc) needs the
  # macOS 13.3+ libc++ availability; CEF's default deployment target is 12.0.
  list(TRANSFORM CEF_COMPILER_FLAGS REPLACE "^-mmacosx-version-min=.*$" "-mmacosx-version-min=13.3")
  set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
endif()

add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_BUILD_TYPE STREQUAL "Release"
    AND NOT CMAKE_CONFIGURATION_TYPES AND NOT BUILD_SHARED_LIBS)
  # The Linux shell is the only consumer of this static library. These
  # archive members are unused in its link map. Keep the CEF distribution
  # complete for other clients and the full wrapper for debug builds.
  get_target_property(wrapper_sources libcef_dll_wrapper SOURCES)
  list(REMOVE_ITEM wrapper_sources
    base/cef_lock.cc
    base/cef_lock_impl.cc
    base/cef_thread_checker_impl.cc
    cpptoc/base_ref_counted_cpptoc.cc
    cpptoc/base_scoped_cpptoc.cc
  )
  if(PROJECT_ARCH STREQUAL "x86_64")
    # Its functions are inline on x86 only.
    list(REMOVE_ITEM wrapper_sources base/cef_ref_counted.cc)
  endif()
  set_property(TARGET libcef_dll_wrapper PROPERTY SOURCES "${wrapper_sources}")

  # Default ccache settings cannot reuse objects built with a forced prefix.
  if(NOT CMAKE_CXX_COMPILER_LAUNCHER)
    target_precompile_headers(libcef_dll_wrapper PRIVATE
      "${CEF_INCLUDE_PATH}/include/cef_browser.h"
      "${CEF_INCLUDE_PATH}/include/capi/cef_browser_capi.h"
    )
  endif()
endif()

if(NOT OS_MAC)
  # On macOS libcef is never linked directly; the framework is loaded at
  # runtime by cef_library_loader from the app bundle.
  ADD_LOGICAL_TARGET(libcef_lib "${CEF_LIB_DEBUG}" "${CEF_LIB_RELEASE}")
endif()
SET_CEF_TARGET_OUT_DIR()
include(scripts/cef-runtime.cmake)

# Keep the downloader's native headers and compile options local to this file.
# It is a library of its own that the shell loads for a download, so that curl,
# librsvg and their dependencies aren't loaded at every start.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR OS_MAC)
  add_library(vimbrowser_musescore MODULE)
  target_compile_definitions(vimbrowser_musescore PRIVATE VIMBROWSER_MUSESCORE_LIBRARY)
  set_target_properties(vimbrowser_musescore PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "vimbrowser-musescore"
    LIBRARY_OUTPUT_DIRECTORY "${CEF_TARGET_OUT_DIR}"
    CXX_VISIBILITY_PRESET hidden
  )
  if(OS_MAC)
    # Staged beside the helpers; the app build copies and signs it.
    set_target_properties(vimbrowser_musescore PROPERTIES
      SUFFIX ".dylib"
      LIBRARY_OUTPUT_DIRECTORY "${CEF_TARGET_OUT_DIR}/.helpers"
    )
  else()
    install(TARGETS vimbrowser_musescore LIBRARY DESTINATION bin)
  endif()
else()
  add_library(vimbrowser_musescore STATIC)
endif()
target_sources(vimbrowser_musescore PRIVATE
  src/musescore_downloader.cc
  src/musescore_downloader.h
)
SET_COMMON_TARGET_PROPERTIES(vimbrowser_musescore)
if(OS_MAC)
  # CEF's flags are for executables (-pie).
  set_property(TARGET vimbrowser_musescore PROPERTY LINK_FLAGS "")
endif()
target_link_libraries(vimbrowser_musescore PRIVATE
  PkgConfig::SCORE_CURL PkgConfig::SCORE_CAIRO PkgConfig::SCORE_RSVG
)

set(VIMBROWSER_SRCS
  src/main.cc
  src/a26_keyboard.cc
  src/a26_touch.cc
  src/a26_keyboard.h
  src/app.cc
  src/app.h
  src/browser_font_settings.h
  src/browser_client.cc
  src/browser_client.h
  src/browser_window_autocomplete.cc
  src/browser_window_commands.cc
  src/browser_window_context_menu.cc
  src/browser_window_sidebar.cc
  src/sidebar_pointer.cc
  src/sidebar_pointer.h
  src/browser_window.cc
  src/browser_window.h
  src/browser_window_internal.cc
  src/browser_window_internal.h
  src/browser_window_input.cc
  src/browser_window_ipc.cc
  src/browser_window_tabs.cc
  src/completion.h
  src/config.cc
  src/config.h
  src/ipc_server.cc
  src/ipc_server.h
  src/json_output.cc
  src/json_output.h
  src/musescore_page.cc
  src/origin_text.h
  src/sandbox_check.h
  src/shortcuts.c
  src/shortcuts.h
  src/sidebar_model.h
  src/tab.h
  src/tab_strip.h
  src/theme.h
  src/vim.cc
  src/vim.h
)

if(OS_MAC)
  list(APPEND VIMBROWSER_SRCS src/mac/main_mac.mm)
endif()

macro(VIMBROWSER_SHELL_PROPERTIES target)
  SET_EXECUTABLE_TARGET_PROPERTIES(${target})
  add_dependencies(${target} libcef_dll_wrapper)
  target_include_directories(${target} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CEF_INCLUDE_PATH}"
  )
  target_precompile_headers(${target} PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/src/browser_pch.h>"
  )
  if(VIMBROWSER_DEFAULT_PROFILE_DIR)
    target_compile_definitions(${target} PRIVATE
      VIMBROWSER_DEFAULT_PROFILE_DIR="${VIMBROWSER_DEFAULT_PROFILE_DIR}"
    )
  endif()
endmacro()

if(OS_MAC)
  set(VIMBROWSER_APP "${CEF_TARGET_OUT_DIR}/vimbrowser.app")
  set(VIMBROWSER_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/mac/vimbrowser.icns")
  set(VIMBROWSER_CEF_FRAMEWORK_BINARY
      "${CEF_BINARY_DIR_RELEASE}/Chromium Embedded Framework.framework/Chromium Embedded Framework")
  execute_process(
    COMMAND /usr/bin/nm -gUj "${VIMBROWSER_CEF_FRAMEWORK_BINARY}"
    RESULT_VARIABLE VIMBROWSER_CEF_NM_RESULT
    OUTPUT_VARIABLE VIMBROWSER_CEF_EXPORTED_SYMBOLS
    ERROR_QUIET
  )
  if(NOT VIMBROWSER_CEF_NM_RESULT EQUAL 0 OR
     NOT VIMBROWSER_CEF_EXPORTED_SYMBOLS MATCHES
         "_cef_browser_host_vimbrowser_send_browser_command_key_event")
    message(FATAL_ERROR
      "CEF_ROOT must point to a source-built vimbrowser CEF distribution; stock CEF fallbacks have been removed")
  endif()
  set_source_files_properties(${VIMBROWSER_ICON} PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources"
  )

  # Referenced from Info.plist.in.
  set(EXECUTABLE_NAME "vimbrowser")
  set(PRODUCT_NAME "vimbrowser")

  add_executable(vimbrowser MACOSX_BUNDLE ${VIMBROWSER_SRCS} ${VIMBROWSER_ICON})
  VIMBROWSER_SHELL_PROPERTIES(vimbrowser)
  # CEF is loaded from the bundle instead of participating in the normal macOS
  # link line. Still make its binary a link dependency so an incremental
  # backend rebuild relinks/finalizes the app and reruns the framework copy and
  # signing steps below.
  set_property(TARGET vimbrowser APPEND PROPERTY LINK_DEPENDS
    "${VIMBROWSER_CEF_FRAMEWORK_BINARY}"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/codesign-mac-app.sh"
    # Plist-only edits must rerun bundle signing as well.
    "${CMAKE_CURRENT_SOURCE_DIR}/src/mac/Info.plist.in"
  )
  target_link_libraries(vimbrowser PRIVATE
    libcef_dll_wrapper
    ${CEF_STANDARD_LIBS}
  )
  set_target_properties(vimbrowser PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/mac/Info.plist.in"
  )

  # Our distribution holds the framework as built, with its versions and links.
  # CEF's COPY_MAC_FRAMEWORK expects one without versions: it put two more
  # copies of everything inside Versions/A.
  set(VIMBROWSER_CEF_FRAMEWORK
      "${VIMBROWSER_APP}/Contents/Frameworks/Chromium Embedded Framework.framework")
  add_custom_command(
    TARGET vimbrowser
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${VIMBROWSER_CEF_FRAMEWORK}"
    COMMAND /usr/bin/ditto
            "${CEF_BINARY_DIR}/Chromium Embedded Framework.framework"
            "${VIMBROWSER_CEF_FRAMEWORK}"
    VERBATIM
  )

  # CEF expects separately named and signed bundles, all with the same main.
  add_library(vimbrowser_helper_main OBJECT src/process_helper.cc)
  SET_COMMON_TARGET_PROPERTIES(vimbrowser_helper_main)
  target_include_directories(vimbrowser_helper_main PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

  # Scope the substitutions to each helper rather than the enclosing app.
  function(vimbrowser_helper_plist output name suffix)
    set(EXECUTABLE_NAME "${name}")
    set(PRODUCT_NAME "${name}")
    set(BUNDLE_ID_SUFFIX "${suffix}")
    configure_file(src/mac/helper-Info.plist.in "${output}")
  endfunction()

  # CEF builds from before this helper was dropped still list it, and existing
  # build trees still hold the bundle.
  list(REMOVE_ITEM CEF_HELPER_APP_SUFFIXES " (Alerts):_alerts:.alerts")
  file(REMOVE_RECURSE
    "${CEF_TARGET_OUT_DIR}/.helpers/vimbrowser Helper (Alerts).app"
    "${VIMBROWSER_APP}/Contents/Frameworks/vimbrowser Helper (Alerts).app"
  )

  foreach(_suffix_list ${CEF_HELPER_APP_SUFFIXES})
    string(REPLACE ":" ";" _suffix_list ${_suffix_list})
    list(GET _suffix_list 0 _name_suffix)
    list(GET _suffix_list 1 _target_suffix)
    list(GET _suffix_list 2 _plist_suffix)

    set(_helper_target "vimbrowser_helper${_target_suffix}")
    set(_helper_output_name "vimbrowser Helper${_name_suffix}")
    set(_helper_output_dir "${CEF_TARGET_OUT_DIR}/.helpers")

    # Older builds emitted helper bundles beside the main app, so Spotlight
    # presented GPU/Renderer/etc. as applications the user could launch.
    # Remove those legacy outputs and keep build-only helper bundles under a
    # hidden staging directory. Installed helpers still live in the standard
    # Contents/Frameworks location inside vimbrowser.app.
    file(REMOVE_RECURSE "${CEF_TARGET_OUT_DIR}/${_helper_output_name}.app")

    set(_helper_info_plist "${CMAKE_CURRENT_BINARY_DIR}/helper-Info${_target_suffix}.plist")
    vimbrowser_helper_plist("${_helper_info_plist}" "${_helper_output_name}" "${_plist_suffix}")
    add_executable(${_helper_target} MACOSX_BUNDLE $<TARGET_OBJECTS:vimbrowser_helper_main>)
    SET_EXECUTABLE_TARGET_PROPERTIES(${_helper_target})
    target_link_libraries(${_helper_target} PRIVATE libcef_dll_wrapper ${CEF_STANDARD_LIBS})
    set_target_properties(${_helper_target} PROPERTIES
      LINKER_LANGUAGE CXX
      MACOSX_BUNDLE_INFO_PLIST "${_helper_info_plist}"
      OUTPUT_NAME ${_helper_output_name}
      RUNTIME_OUTPUT_DIRECTORY ${_helper_output_dir}
    )

    add_dependencies(vimbrowser "${_helper_target}")
    # A helper-only edit must also copy and sign the nested bundle again.
    # Name the shared object, not the helper: make reads "Helper (GPU)" as an
    # archive member.
    set_property(TARGET vimbrowser APPEND PROPERTY LINK_DEPENDS
      "$<TARGET_OBJECTS:vimbrowser_helper_main>" "${_helper_info_plist}"
    )

    add_custom_command(
      TARGET vimbrowser
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
              "${_helper_output_dir}/${_helper_output_name}.app"
              "${VIMBROWSER_APP}/Contents/Frameworks/${_helper_output_name}.app"
      VERBATIM
    )
  endforeach()

  add_dependencies(vimbrowser vimbrowser_musescore)
  set_property(TARGET vimbrowser APPEND PROPERTY LINK_DEPENDS
    "$<TARGET_FILE:vimbrowser_musescore>"
  )
  add_custom_command(
    TARGET vimbrowser
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
            "$<TARGET_FILE:vimbrowser_musescore>"
            "${VIMBROWSER_APP}/Contents/Frameworks/"
    VERBATIM
  )

  # CMake/linker ad-hoc signs the main executable before the framework and
  # helper bundles are copied. Sign nested code inside-out, keeping CEF's large
  # framework ad-hoc signed for dyld while the outer app retains the stable
  # developer identity used by Keychain.
  set(VIMBROWSER_CODESIGN_IDENTITY "-" CACHE STRING
      "macOS code-signing identity; '-' selects an ad-hoc signature")
  add_custom_command(
    TARGET vimbrowser
    POST_BUILD
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/codesign-mac-app.sh"
            "${VIMBROWSER_APP}" "${VIMBROWSER_CODESIGN_IDENTITY}"
    VERBATIM
  )
else()
  add_executable(vimbrowser ${VIMBROWSER_SRCS})
  VIMBROWSER_SHELL_PROPERTIES(vimbrowser)
  target_link_libraries(vimbrowser PRIVATE
    libcef_lib
    libcef_dll_wrapper
    ${CEF_STANDARD_LIBS}
  )

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(vimbrowser-helper src/process_helper.cc)
    SET_EXECUTABLE_TARGET_PROPERTIES(vimbrowser-helper)
    target_include_directories(vimbrowser-helper PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(vimbrowser-helper PRIVATE libcef_lib ${CEF_STANDARD_LIBS})
    add_dependencies(vimbrowser vimbrowser-helper vimbrowser_musescore)
    install(TARGETS vimbrowser-helper RUNTIME DESTINATION bin)

    set_target_properties(vimbrowser vimbrowser-helper PROPERTIES
      BUILD_WITH_INSTALL_RPATH TRUE
      INSTALL_RPATH "$ORIGIN"
    )
    target_link_libraries(vimbrowser PRIVATE Xi)

    vimbrowser_sync_runtime(vimbrowser)
  else()
    target_link_libraries(vimbrowser PRIVATE vimbrowser_musescore)
    COPY_FILES(vimbrowser "${CEF_BINARY_FILES}" "${CEF_BINARY_DIR}" "${CEF_TARGET_OUT_DIR}")
    COPY_FILES(vimbrowser "${CEF_RESOURCE_FILES}" "${CEF_RESOURCE_DIR}" "${CEF_TARGET_OUT_DIR}")
  endif()
endif()

add_executable(vimbrowser-ipc
  src/ipc_client.c
)
vimbrowser_stage_ipc_decoder(vimbrowser-ipc)

if(BUILD_TESTING)
  find_package(Threads REQUIRED)
  add_executable(vimbrowser-ipc-server-test tests/ipc_server_test.cc src/ipc_server.cc)
  target_include_directories(vimbrowser-ipc-server-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_options(vimbrowser-ipc-server-test PRIVATE -UNDEBUG)
  target_link_libraries(vimbrowser-ipc-server-test PRIVATE Threads::Threads)
  add_test(NAME vimbrowser-ipc-server COMMAND vimbrowser-ipc-server-test)
  set_tests_properties(vimbrowser-ipc-server PROPERTIES TIMEOUT 20)

  add_executable(vimbrowser-json-output-test tests/json_output_test.cc src/json_output.cc)
  target_include_directories(vimbrowser-json-output-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_options(vimbrowser-json-output-test PRIVATE -UNDEBUG)
  add_test(NAME vimbrowser-json-output COMMAND vimbrowser-json-output-test)

  add_executable(vimbrowser-origin-text-test tests/origin_text_test.cc)
  target_include_directories(vimbrowser-origin-text-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_options(vimbrowser-origin-text-test PRIVATE -UNDEBUG)
  add_test(NAME vimbrowser-origin-text COMMAND vimbrowser-origin-text-test)

  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME vimbrowser-ipc-client
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client_test.py"
              "$<TARGET_FILE:vimbrowser-ipc>" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/vimbrowser-ipc")
    set_tests_properties(vimbrowser-ipc-client PROPERTIES TIMEOUT 30)
  endif()

  add_library(vimbrowser-test-config STATIC src/config.cc src/config.h)
  target_include_directories(vimbrowser-test-config PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
  add_executable(vimbrowser-sidebar-model-test tests/sidebar_model_test.cc)
  target_link_libraries(vimbrowser-sidebar-model-test PRIVATE vimbrowser-test-config)
  target_compile_options(vimbrowser-sidebar-model-test PRIVATE -UNDEBUG)
  add_test(NAME vimbrowser-sidebar-model COMMAND vimbrowser-sidebar-model-test)
  add_executable(vimbrowser-tab-strip-test tests/tab_strip_test.cc)
  target_include_directories(vimbrowser-tab-strip-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_options(vimbrowser-tab-strip-test PRIVATE -UNDEBUG)
  add_test(NAME vimbrowser-tab-strip COMMAND vimbrowser-tab-strip-test)
  add_executable(vimbrowser-completion-test tests/completion_test.cc)
  target_include_directories(vimbrowser-completion-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_options(vimbrowser-completion-test PRIVATE -UNDEBUG)
  add_test(NAME vimbrowser-completion COMMAND vimbrowser-completion-test)
  foreach(kind config context)
    add_executable(vimbrowser-${kind}-state-test tests/${kind}_state_test.cc)
    target_link_libraries(vimbrowser-${kind}-state-test PRIVATE vimbrowser-test-config)
    target_compile_options(vimbrowser-${kind}-state-test PRIVATE -UNDEBUG)
    add_test(NAME vimbrowser-${kind}-state COMMAND vimbrowser-${kind}-state-test)
  endforeach()
endif()

install(TARGETS vimbrowser RUNTIME DESTINATION bin BUNDLE DESTINATION .)
install(TARGETS vimbrowser-ipc RUNTIME DESTINATION bin)
install(PROGRAMS scripts/vimbrowser-ipc DESTINATION bin RENAME vimbrowser-ipc-screenshot)
