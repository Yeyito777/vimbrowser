#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

if [[ $# -ne 3 ]]; then
  cat >&2 <<'EOF'
usage: scripts/backend-dev-build.sh <source-build-dir> <cef-root-or-empty> <jobs>

Runs the backend-dev build loop and writes <source-build-dir>/.backend-dev-changed
with 1 when the shell/wrapper needs reinstalling, or 0 when the installed
wrapper is already up to date.
EOF
  exit 2
fi

source_build_dir=$1
cef_root_arg=$2
jobs=$3

case "${source_build_dir}" in
  /*) ;;
  *) source_build_dir="${repo_dir}/${source_build_dir}" ;;
esac

mkdir -p "${source_build_dir}"
changed_file="${source_build_dir}/.backend-dev-changed"
printf '1\n' >"${changed_file}"

latest_cef_root() {
  ls -d "${repo_dir}"/backend/chromium/cef/binary_distrib/cef_binary_*_linux64_minimal 2>/dev/null | tail -n 1 || true
}

resolve_cef_root() {
  if [[ -n "${cef_root_arg}" ]]; then
    case "${cef_root_arg}" in
      /*) printf '%s\n' "${cef_root_arg}" ;;
      *) printf '%s\n' "${repo_dir}/${cef_root_arg}" ;;
    esac
  else
    latest_cef_root
  fi
}

cef_root=$(resolve_cef_root)
if [[ -z "${cef_root}" || ! -d "${cef_root}" ]]; then
  echo "error: no source-built CEF distribution found" >&2
  echo "       Run 'make source-distrib' once, or set CEF_ROOT." >&2
  exit 1
fi

# Always pass through the selected distribution. Otherwise the next shell
# build can overwrite an engine-only update with the previous runtime.
"$repo_dir/scripts/build-chromium-cef.sh"
CEF_DIST_DIR="$cef_root" "$repo_dir/scripts/sync-chromium-cef-distrib.sh"

# Ninja tracks the shell, CEF headers and CMake's own configure inputs.
# The runtime target also checks resources that do not appear on the link line.
if [[ ! -f "$source_build_dir/build.ninja" ]] ||
    ! grep -Fqx "CEF_ROOT:PATH=$cef_root" "$source_build_dir/CMakeCache.txt" 2>/dev/null; then
  cmake -S "$repo_dir" -B "$source_build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT="$cef_root"
fi

launcher_inputs() {
  stat -c '%i %s %y' "$source_build_dir"/Release/vimbrowser{,-helper,-ipc,-ipc-screenshot} 2>/dev/null || true
}
before=$(launcher_inputs)
cmake --build "$source_build_dir" -j"$jobs"
if [[ "$before" == "$(launcher_inputs)" ]]; then
  printf '0\n' > "$changed_file"
else
  "$repo_dir/scripts/slim-cef-runtime.sh" "$source_build_dir/Release"
fi
