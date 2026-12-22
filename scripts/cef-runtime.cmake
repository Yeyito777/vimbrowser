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
