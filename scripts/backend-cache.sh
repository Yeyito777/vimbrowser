#!/usr/bin/env bash
# Prebuilt-backend cache: skip the Chromium/CEF build entirely when the backend
# source has not changed.
#
#   scripts/backend-cache.sh key       print the cache key for the current tree
#   scripts/backend-cache.sh save      pack the current CEF binary distribution
#   scripts/backend-cache.sh restore   unpack a matching distribution (exit 1 if none)
#   scripts/backend-cache.sh status    show key, cache dir and whether it is a hit
#
# The key is sha256(git tree of backend/chromium + uncommitted backend diff +
# generated args.gn + host arch), so any backend edit or GN-arg change is a
# miss. Artifacts live in $VIMBROWSER_BACKEND_CACHE (default
# ~/.cache/vimbrowser/backend); point it at shared storage (NFS, a synced
# folder, ...) to reuse one machine's build on others. Set
# VIMBROWSER_BACKEND_CACHE_URL=https://host/path to also try downloading
# <key>.tar.zst from a read-only HTTP mirror on restore.
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
chromium="${repo_dir}/backend/chromium"
cache_dir=${VIMBROWSER_BACKEND_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/vimbrowser/backend}
build_dir=${CHROMIUM_BUILD_DIR:-Release_GN_x64}
distrib_parent="${chromium}/cef/binary_distrib"

compute_key() {
  local tree diff_hash args_hash
  tree=$(git -C "${repo_dir}" rev-parse HEAD:backend/chromium)
  # Stat-only check first; hashing the diff only when something is dirty.
  if git -C "${repo_dir}" diff --quiet HEAD -- backend/chromium; then
    diff_hash=clean
  else
    diff_hash=$(git -C "${repo_dir}" diff HEAD -- backend/chromium | sha256sum | cut -d' ' -f1)
  fi
  # Same args the build script would write (generated without building).
  args_hash=$(sed -n '/^cat > "\${args_tmp}"/,/^fi$/p' "${repo_dir}/scripts/build-chromium-cef.sh" | sha256sum | cut -d' ' -f1)
  printf '%s %s %s %s %s\n' "${tree}" "${diff_hash}" "${args_hash}" "$(uname -s)" "$(uname -m)" |
    sha256sum | cut -c1-32
}

latest_distrib() {
  ls -d "${distrib_parent}"/cef_binary_*_minimal 2>/dev/null | tail -n 1 || true
}

compressor() {
  if command -v zstd >/dev/null 2>&1; then echo "zstd -T0 -3"; else echo "gzip -1"; fi
}

cmd=${1:-status}
key=$(compute_key)
artifact="${cache_dir}/${key}.tar.zst"
[[ -f "${artifact}" ]] || { [[ -f "${cache_dir}/${key}.tar.gz" ]] && artifact="${cache_dir}/${key}.tar.gz"; }

case "${cmd}" in
  key)
    echo "${key}"
    ;;
  status)
    echo "key:   ${key}"
    echo "cache: ${cache_dir}"
    if [[ -f "${artifact}" ]]; then echo "hit:   ${artifact} ($(du -h "${artifact}" | cut -f1))"; else echo "miss"; fi
    ;;
  save)
    distrib=$(latest_distrib)
    [[ -n "${distrib}" ]] || { echo "error: no CEF binary distribution to save; run make source-distrib" >&2; exit 1; }
    mkdir -p "${cache_dir}"
    if command -v zstd >/dev/null 2>&1; then out="${cache_dir}/${key}.tar.zst"; else out="${cache_dir}/${key}.tar.gz"; fi
    tmp="${out}.tmp.$$"
    tar -C "${distrib_parent}" -cf - "$(basename "${distrib}")" | $(compressor) > "${tmp}"
    mv "${tmp}" "${out}"
    echo "[+] saved $(basename "${distrib}") -> ${out} ($(du -h "${out}" | cut -f1))"
    ;;
  restore)
    if [[ ! -f "${artifact}" && -n "${VIMBROWSER_BACKEND_CACHE_URL:-}" ]]; then
      mkdir -p "${cache_dir}"
      if curl -fsSL -o "${cache_dir}/${key}.tar.zst.part" "${VIMBROWSER_BACKEND_CACHE_URL%/}/${key}.tar.zst"; then
        mv "${cache_dir}/${key}.tar.zst.part" "${cache_dir}/${key}.tar.zst"
        artifact="${cache_dir}/${key}.tar.zst"
      else
        rm -f "${cache_dir}/${key}.tar.zst.part"
      fi
    fi
    if [[ ! -f "${artifact}" ]]; then
      echo "[-] backend cache miss (${key}); build it with: make build-chromium-cef source-distrib" >&2
      exit 1
    fi
    mkdir -p "${distrib_parent}"
    case "${artifact}" in
      *.zst) zstd -dc "${artifact}" | tar -C "${distrib_parent}" -xf - ;;
      *) gzip -dc "${artifact}" | tar -C "${distrib_parent}" -xf - ;;
    esac
    echo "[+] restored backend ${key} into $(latest_distrib)"
    ;;
  *)
    echo "usage: $0 key|status|save|restore" >&2
    exit 2
    ;;
esac
