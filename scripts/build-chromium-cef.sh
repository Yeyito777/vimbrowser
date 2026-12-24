#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
backend_root="${repo_dir}/backend"
chromium_src="${backend_root}/chromium"
depot_tools="${backend_root}/depot_tools"
case "$(uname -s):$(uname -m)" in
  Darwin:arm64)
    default_build_dir=Release_GN_arm64
    default_target=cef_framework
    target_cpu=arm64
    ;;
  Linux:x86_64)
    default_build_dir=Release_GN_x64
    default_target=libcef
    target_cpu=x64
    ;;
  *)
    echo "error: unsupported Chromium build host $(uname -s)/$(uname -m)" >&2
    exit 1
    ;;
esac
build_dir=${CHROMIUM_BUILD_DIR:-${default_build_dir}}
# Build the production CEF shared library by default.
target=${CEF_TARGET:-${default_target}}
# Release builds take official Chrome's profile and ThinLTO. "pgo" or "lto"
# alone is for measuring.
case "${VIMBROWSER_ENGINE_RELEASE:-0}" in
  0) engine_release= ;;
  1) engine_release="pgo lto" ;;
  pgo|lto|"pgo lto"|"lto pgo") engine_release=${VIMBROWSER_ENGINE_RELEASE} ;;
  *)
    echo "error: VIMBROWSER_ENGINE_RELEASE must be 0 or 1" >&2
    exit 1
    ;;
esac

# The binary distribution cache needs exactly the same arguments as GN.
# A cache lookup should work without depot_tools or an output directory.
write_gn_args() {
  cat <<'EOF'
blink_heap_inside_shared_library=true
clang_use_chrome_plugins=false
disable_fieldtrial_testing_config=true
enable_backup_ref_ptr_support=false
enable_downgrade_processing=false
enable_printing=false
enable_resource_allowlist_generation=false
enable_widevine=true
# Sites such as X/Twitter and Steam serve MP4/H.264/AAC media.  Chromium's
# default open-source FFmpeg branding advertises only the free codec set, which
# makes those players fail with "media could not be played".
proprietary_codecs=true
ffmpeg_branding="Chrome"
rtc_use_h264=true
forbid_non_component_debug_builds=false
# Chromium enables DCHECKs by default for non-official optimized builds. That is
# useful for Chromium developer builds, but vimbrowser ships this backend as the
# interactive browser runtime; the extra hot-path checks make heavy pages feel
# throttled and can turn benign upstream DCHECKs into renderer crashes.
dcheck_always_on=false
enable_expensive_dchecks=false
# Clear locals that the code forgot to set to zero, as official builds do. The
# default here fills them with 0xAA, which turns bugs that Chrome's users never
# see into misbehaviour, and takes more code.
init_stack_vars_zero=true
is_component_build=false
is_debug=false
is_official_build=false
optimize_webui=true
symbol_level=0
treat_warnings_as_errors=false
use_partition_alloc_as_malloc=false
use_qt5=false
use_qt6=false
# The build command below passes Siso-only flags. Keep the backend explicit so
# autoninja never falls back to Ninja when generated gclient metadata is absent.
use_siso=true
v8_enable_builtins_optimization=true
EOF

  # Release settings of official Chrome that make a build slower or larger, so
  # they are off unless asked for. They change the arguments, and with them the
  # distribution cache key. See docs/engine.md.
  if [[ " ${engine_release} " == *" pgo "* ]]; then
    # Google's profile for this Chromium version. Fetched before GN runs.
    local profile=linux
    [[ "$(uname -s)" != "Darwin" ]] || profile=mac-arm
    cat <<EOF
chrome_pgo_phase=2
pgo_data_path="//chrome/build/pgo_profiles/$(<"${chromium_src}/chrome/build/${profile}.pgo.txt")"
EOF
  else
    echo 'chrome_pgo_phase=0'
  fi
  if [[ " ${engine_release} " == *" lto "* ]]; then
    cat <<'EOF'
use_thin_lto=true
thin_lto_enable_optimizations=true
# C++ only. Rust stays native code in the link.
toolchain_supports_rust_thin_lto=false
EOF
  fi
  if [[ "${VIMBROWSER_X64_V3:-0}" == "1" ]]; then
    # Needs AVX2. The shell checks the CPU when it starts.
    echo 'vimbrowser_x64_v3=true'
  fi

  if [[ "$(uname -s)" == "Darwin" ]]; then
    cat <<EOF
target_cpu="${target_cpu}"
enable_cdm_host_verification=true
enable_cdm_storage_id=true
alternate_cdm_storage_id_key="968b476909da4373b08903c28e859454"
enable_rlz=true
# Symbols were more than a third of the framework. The linker keeps an unstripped
# copy with the same UUID next to it: "Chromium Embedded Framework.unstripped".
enable_stripping=true
EOF
  else
    # This is a native build. Pack libcef's relocations when the loader
    # supports them and keep the two ABIs in separate distribution caches.
    local glibc relr=false
    glibc=$(getconf GNU_LIBC_VERSION 2>/dev/null || true)
    if [[ "$glibc" =~ ^glibc[[:space:]]+([0-9]+)\.([0-9]+)$ ]] &&
       (( BASH_REMATCH[1] > 2 || (BASH_REMATCH[1] == 2 && BASH_REMATCH[2] >= 36) )); then
      relr=true
    fi
    cat <<EOF
target_cpu="${target_cpu}"
vimbrowser_linux_relr=${relr}
use_sysroot=true
# Vimbrowser is an X11 browser. Retain headless Ozone for off-screen CEF use,
# but do not compile or expose the Wayland backend.
ozone_auto_platforms=false
ozone_platform="x11"
ozone_platform_headless=true
ozone_platform_x11=true

# Approved removals in vimbrowser-debloat-todo.md: printing (CUPS), matching
# Chromium's own build/args/headless.gn. (Web Bluetooth, H04, needs no arg:
# nothing links //device/bluetooth any more, so use_bluez is not declared.)
use_cups=false
# Linux uses Ganesh/GL. Blink includes WebGPU bindings and context
# providers only with Dawn. macOS needs Dawn/Metal for Graphite too.
use_dawn=false
skia_use_dawn=false
EOF
    # Build only the string packs that slim-cef-runtime.sh keeps. GN rejects a
    # second value for a list, so leave it out if GN_DEFINES has its own.
    if [[ "${VIMBROWSER_PRUNE_LOCALES:-1}" == 1 &&
          "${GN_DEFINES:-}" != *only_pak_locales* ]]; then
      local locale locales packs='"en-US"'
      IFS=',' read -ra locales <<<"${VIMBROWSER_KEEP_LOCALES:-en-US,en-GB}"
      for locale in "${locales[@]}"; do
        locale=${locale//[[:space:]]/}
        [[ -z "${locale}" || "${packs}" == *"\"${locale}\""* ]] ||
          packs+=", \"${locale}\""
      done
      printf 'only_pak_locales=[%s]\n' "${packs}"
    fi
  fi

  cat <<'EOF'
# Linux and macOS share these settings. Both link against the reduced
# desktop source tree. Keep Linux-only settings in the block above.
# See docs/engine.md for the build graph and source filter checks.
#
# PDFium XFA forms: kPdfXfaSupport is FEATURE_DISABLED_BY_DEFAULT, so XFA is
# compiled but never used. Ordinary PDF viewing/AcroForms/PDF JS are retained.
pdf_enable_xfa=false
# Dawn's Vulkan validation layers and SPIR-V validator are debugging aids.
# (spirv-tools itself stays; SwiftShader needs it.)
dawn_enable_vulkan_validation_layers=false
dawn_enable_spirv_validation=false
# Off in official Chrome builds: experimental ANGLE-on-WebGPU backend, ANGLE's
# backend that draws nothing, ANGLE frame capture tooling, the viz debugger,
# wasm fuzzers, unsafe developer code, and the IPC fuzzer's message dumps, which
# add two pointers to every Mojo message on macOS.
angle_enable_wgpu=false
angle_enable_null=false
enable_ipc_fuzzer=false
angle_has_frame_capture=false
use_viz_debugger=false
v8_wasm_random_fuzzers=false
is_unsafe_developer_build=false
enable_pseudolocales=false
enable_nocompile_tests=false
# Aggressive pass (owner-approved: keep vimbrowser + its Chromium patches,
# cut the rest). Chrome product features vimbrowser does not use: WebXR/VR,
# local service discovery (printers/cast), GWP-ASan crash sampling,
# touch WebUI tab strip, click-to-call,
# paint previews, Chrome Apps, background hosted-app pages, captive-portal probing, WebUI certificate viewer.
# ~140 more compile actions.
enable_vr=false
enable_service_discovery=false
enable_gwp_asan=false
enable_webui_tab_strip=false
enable_click_to_call=false
enable_paint_preview=false
enable_captive_portal_detection=false
enable_webui_certificate_viewer=false
# No XNNPACK (TFLite's CPU delegate; TFLite itself is off, see "debloat3
# services" below).
build_tflite_with_xnnpack=false
# PDF viewing stays (incl. vimbrowser's PDF hint links); drop Ink annotation
# editing (third_party/ink, ink_stroke_modeler, libtess2). -111 compiles.
enable_pdf_ink2=false
# No JS Temporal API in V8: drops temporal_capi and its ICU4X Rust crate tree
# (41 of 187 Rust crates). Sites feature-detect/polyfill Temporal; re-enable
# by deleting this line.
v8_enable_temporal_support=false
# Safe Browsing keeps scanning downloads, but no longer unpacks RAR archives
# (third_party/unrar). -50 compiles.
safe_browsing_use_unrar=false
# Decoders that are compiled but off by default at runtime
# (kSymphoniaAudioDecoding/kSymphoniaMp3Decoding, kJXLImageFormat): the Rust
# Symphonia audio decoder (FFmpeg decodes audio) and the Rust JPEG XL decoder.
media_use_symphonia=false
enable_jxl_decoder=false
# Google/enterprise features with no use in vimbrowser (no sign-in, no
# management): PDF "Save to Drive", enterprise content analysis/DLP (cloud and
# local scanning, data controls, Telomere reporting), and the Compute
# Pressure web API (feature-detected by sites).
enable_pdf_save_to_drive=false
enterprise_cloud_content_analysis=false
enterprise_local_content_analysis=false
enterprise_content_analysis=false
enterprise_data_controls=false
enterprise_telomere_reporting=false
enable_compute_pressure=false
# debloat3 services: no Crashpad. CEF only starts it when a crash_reporter.cfg
# ships next to the binary, which vimbrowser never did, so nothing was ever
# captured or uploaded. components/crash/core/app becomes no-op stubs and crash
# keys are stubbed; a crash still prints base's stack dump to stderr.
vimbrowser_crashpad=false
use_crash_key_stubs=true
# debloat3 services: no Safe Browsing. Without a Google API key every Safe
# Browsing request (list updates, hash/URL lookups, download pings, CSD model)
# gets HTTP 400 "API key not valid", and --disable-background-networking
# already stops list updates, so it never blocked anything in vimbrowser.
safe_browsing_mode=0
# debloat3 services: no TFLite. Every TFLite model in Chrome (language
# detection, WebRTC neural echo estimation, page annotations, permission and
# omnibox predictions) arrives through optimization-guide model downloads,
# which need a Google API key vimbrowser doesn't have, so none ever loaded.
build_with_tflite_lib=false
# debloat3 features: no enterprise watermarking or screenshot protection
# (both are driven only by cloud-managed data-protection policies).
enterprise_watermark=false
enterprise_screenshot_protection=false
# debloat3 features: no managed client-certificate provisioning (cloud
# policy only).
enterprise_client_certificates=false
# debloat3 features: no enterprise HTTP cache encryption (CacheEncryptionEnabled
# is a cloud-user-only policy).
enterprise_cache_encryption=false
# debloat3 platform: no AV1 *encoder* (libaom). AV1 decoding uses dav1d and
# stays; WebRTC sends VP8/VP9/H.264, WebCodecs/MediaRecorder lose AV1 encode.
enable_libaom=false
EOF

  # GN runs one ThinLTO link per 30 GB by itself and refuses a value here.
  if [[ "${VIMBROWSER_LOW_MEMORY:-0}" == "1" && " ${engine_release} " != *" lto "* ]]; then
    # Small hosts (~4 GB free): never run two big links at once. Combine with a
    # low JOBS value (e.g. JOBS=4) to bound compile memory too.
    printf '\n# VIMBROWSER_LOW_MEMORY=1\nconcurrent_links=1\n'
  fi

  if [[ -n "${GN_DEFINES:-}" ]]; then
    printf '\n# Appended from GN_DEFINES\n%s\n' "${GN_DEFINES}"
  fi
}

if [[ ${1:-} == --print-args ]]; then
  write_gn_args
  exit 0
fi

if [[ ! -f "${chromium_src}/BUILD.gn" || ! -d "${chromium_src}/cef" ]]; then
  echo "error: Chromium/CEF source is missing from backend/chromium" >&2
  echo "       This repo now tracks Chromium directly; restore backend/chromium from git." >&2
  exit 1
fi

if [[ ! -x "${depot_tools}/gn" || ! -x "${depot_tools}/autoninja" ]]; then
  echo "error: depot_tools is missing from backend/depot_tools; run scripts/bootstrap-chromium-source.sh" >&2
  exit 1
fi

export PATH="${depot_tools}:$PATH"
# Keep the pinned depot_tools from bootstrap-chromium-source.sh.
export DEPOT_TOOLS_UPDATE=0

if [[ "$(uname -s)" == "Darwin" ]] && ! xcrun metal --version >/dev/null 2>&1; then
  cat >&2 <<'EOF'
error: Xcode's Metal Toolchain component is not installed.
       Install it with: xcodebuild -downloadComponent MetalToolchain
       Then rerun this build with DEVELOPER_DIR pointing at that Xcode installation.
EOF
  exit 1
fi

if [[ " ${engine_release} " == *" pgo "* ]]; then
  "${repo_dir}/scripts/fetch-pgo-profile.py" >/dev/null
fi
# The profile for v8_enable_builtins_optimization.
"${repo_dir}/scripts/fetch-builtins-profile.py"

cd "${chromium_src}"

mkdir -p "out/${build_dir}"
args_path="out/${build_dir}/args.gn"
args_tmp=$(mktemp "out/${build_dir}/args.gn.XXXXXX")
write_gn_args > "${args_tmp}"

# Define only //:vimbrowser and its dependencies. Without a root pattern GN
# defines every target in each BUILD file it loads, including test targets
# whose //testing support was deleted with the debloat. Ninja's regeneration
# rule keeps the pattern.
gn_root_args=(--root-pattern=//:vimbrowser)

args_changed=1
if [[ -f "${args_path}" ]] && cmp -s "${args_tmp}" "${args_path}"; then
  args_changed=0
  rm -f "${args_tmp}"
else
  mv "${args_tmp}" "${args_path}"
fi

if [[ "${args_changed}" == "1" || ! -f "out/${build_dir}/build.ninja" || -n "${GN_ARGUMENTS:-}" || "${VIMBROWSER_FORCE_GN_GEN:-0}" == "1" ]]; then
  echo "[+] Generating Chromium/CEF GN files in backend/chromium/out/${build_dir}"
  gn gen "out/${build_dir}" "${gn_root_args[@]}" ${GN_ARGUMENTS:-}
  generated=1
else
  echo "[+] Reusing existing Chromium/CEF GN files in backend/chromium/out/${build_dir}"
  echo "    args.gn unchanged; autoninja will regenerate the manifest if GN inputs changed."
fi

if [[ "${VIMBROWSER_GN_ONLY:-0}" == "1" ]]; then
  # Generate (or refresh) the build graph without compiling anything; used by
  # scripts/debloat-graph-stats.sh and for cheap graph checks on small hosts.
  [[ "${generated:-0}" == "1" ]] || gn gen "out/${build_dir}" "${gn_root_args[@]}" ${GN_ARGUMENTS:-}
  echo "[+] VIMBROWSER_GN_ONLY=1: generated out/${build_dir}; skipping build."
  exit 0
fi

echo "[+] Building ${target} in backend/chromium/out/${build_dir}"
autoninja_args=(-C "out/${build_dir}" --fast_nop)
if [[ "${VIMBROWSER_BUILD_QUIET:-0}" == "1" ]]; then
  # Remote clean builds can contain tens of thousands of status updates. Keep
  # the transport alive without flooding its bounded output channel.
  autoninja_args+=(--quiet --heartbeat_period=5m)
fi
if [[ "${VIMBROWSER_SISO_CACHE:-0}" == "1" ]]; then
  # Siso's local content-addressed action cache (ccache equivalent): a wiped
  # or second out dir, or a branch switch back, reuses earlier outputs.
  autoninja_args+=(-local_cache_enable
    -cache_dir="${VIMBROWSER_SISO_CACHE_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/vimbrowser/siso}")
fi
if [[ "${VIMBROWSER_KEEP_GOING:-0}" == "1" ]]; then
  # Keep compiling independent work after a failure (long unattended builds).
  autoninja_args+=(-k 0)
fi
if [[ -n "${JOBS:-}" ]]; then
  if [[ ! "${JOBS}" =~ ^[1-9][0-9]*$ ]]; then
    echo "error: JOBS must be a positive integer, got '${JOBS}'" >&2
    exit 1
  fi
  autoninja_args+=(-j "${JOBS}")
fi
autoninja "${autoninja_args[@]}" "${target}"

cat <<EOF
[+] Build finished.

CEF artifacts are in:
  ${chromium_src}/out/${build_dir}

To create a CEF binary distribution suitable for vimbrowser's CMake build,
run the platform-specific source-distrib target from the repository root.

Then configure vimbrowser with CEF_ROOT pointing at the generated distribution.
EOF
