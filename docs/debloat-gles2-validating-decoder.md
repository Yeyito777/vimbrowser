# Validating GLES2 decoder removal

Commit `a68eb0387514` removed `GLES2DecoderImpl`, the decoder that checked GL
commands itself. `GLES2DecoderPassthroughImpl`, which hands them to ANGLE, was
already the only decoder either product could create.

Paths are relative to `backend/chromium/`. Line numbers are those of the parent
commit, `29b0a34ceb56`, before the removal. This comes from reading the source;
nothing was built or run for it.

## Build

| | Linux x64 | macOS arm64 |
| --- | --- | --- |
| `enable_validating_command_decoder` (`ui/gl/features.gni:21`) | false | false |
| Old factory (`gpu/command_buffer/service/gles2_cmd_decoder.cc:2846-2863`) | validating branch compiled "to run fuzzers" (2856-2859), after the passthrough return (2851) | `LOG(FATAL)` (2861) |

`scripts/build-chromium-cef.sh` never set the argument. Only a hand-written
`GN_ARGUMENTS` could have, so it is now a constant and not a build argument.

## Startup flags

`gpu_preferences.use_passthrough_cmd_decoder` picks the decoder.

- `ui/gl/gl_utils.cc:64-90`: with the build flag off,
  `--use-cmd-decoder=validating` logs "Ignoring request for the validating
  command decoder" and the function returns true. The false return at line 65
  needs `g_is_angle_enabled` (line 26), which nothing sets.
- `ui/gl/gl_features.cc:83-85`: also always true.
- `gpu/command_buffer/service/service_utils.cc:194,237`: `ParseGpuPreferences`
  stores that value.
- `content/public/browser/gpu_utils.cc:51-56` and
  `content/browser/gpu/gpu_data_manager_impl_private.cc:767-771`: the browser
  passes it to the GPU process. `UpdateGpuPreferences` (796-834) leaves it alone.

## Where each mode gets its decoder

| Mode | Linux and macOS |
| --- | --- |
| Hardware GL, Vulkan or Graphite | `gpu/ipc/service/gpu_init.cc:490-492` sets passthrough again, outside any platform check. Earlier exits all return false, meaning startup failed (313, 412, 423). |
| Software GL (SwiftShader) | Same lines, before the fallback at 507. Linux then exits so the process restarts on SwiftShader (511-514); macOS switches in place (516-517 on). |
| No GL (`--disable-gpu`, or the last fallback) | `gpu_data_manager_impl_private.cc:334,788-789` starts the process with GL disabled. The preferences still say passthrough, and 490-492 still runs. |
| GPU in the browser process (`--in-process-gpu`, `--single-process`) | `content/browser/gpu/gpu_process_host.cc:736-743` passes the preferences above to `GpuInit::InitializeInProcess` (`gpu_init.cc:811`), which has no override of its own. |
| In-process command buffers | `gpu/ipc/in_process_gpu_thread_holder.cc:30` calls `ParseGpuPreferences`. |

`GLES2Decoder::Create` had two callers: `gles2_command_buffer_stub.cc:126` and
`in_process_command_buffer.cc:426`. It now does
`CHECK(group->use_passthrough_cmd_decoder())`, so a wrong preference stops the
process rather than picking another decoder.

## Unchanged

- The fallback order (`gpu_data_manager_impl_private.cc:329-364`), the
  SwiftShader choice and software compositing.
- The passthrough decoder's own checks, and when ANGLE validation is on
  (`gl_features.cc:97-107` and the `can_skip_validation` users).
- The GPU sandbox. No file under `sandbox/`, `content/` or `components/` was
  touched.
- `ContextGroup`'s minimum GL limit checks.

## To test after the combined build

On both platforms: WebGL 1 and 2, accelerated canvas and video, each on
hardware, with SwiftShader, and with `--disable-gpu`; one start with
`--use-cmd-decoder=validating` and one with `--in-process-gpu`.
