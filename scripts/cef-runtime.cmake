# CEF's COPY_FILES runs only after a relink. A graphics library, snapshot
# or resource pack can change independently of the executable. Use an
# order-only dependency so a refresh never forces the shell to relink.
function(vimbrowser_sync_runtime target)
  list(TRANSFORM CEF_BINARY_FILES PREPEND "${CEF_BINARY_DIR}/" OUTPUT_VARIABLE binaries)
  list(TRANSFORM CEF_RESOURCE_FILES PREPEND "${CEF_RESOURCE_DIR}/" OUTPUT_VARIABLE resources)
  add_custom_target(${target}-runtime
    COMMAND "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/sync-chromium-runtime.sh"
            --from-distrib "${CEF_TARGET_OUT_DIR}" ${binaries} ${resources}
    VERBATIM)
  add_dependencies(${target} ${target}-runtime)
endfunction()

# The IPC client finds the screenshot decoder beside its own executable.
# Track it as a build output so a missing decoder is recovered on rebuild.
function(vimbrowser_stage_ipc_decoder target)
  set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/vimbrowser-ipc")
  set(decoder "${CEF_TARGET_OUT_DIR}/vimbrowser-ipc-screenshot")
  add_custom_command(OUTPUT "${decoder}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CEF_TARGET_OUT_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${source}" "${decoder}"
    DEPENDS "${source}"
    VERBATIM)
  add_custom_target(${target}-decoder DEPENDS "${decoder}")
  add_dependencies(${target} ${target}-decoder)
endfunction()
