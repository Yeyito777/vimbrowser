#!/usr/bin/env bash
# Prebuilt-backend cache: skip the Chromium/CEF build entirely when the backend
# source has not changed.
#
#   scripts/backend-cache.sh key       print the cache key for the current tree
#   scripts/backend-cache.sh save      pack the current CEF binary distribution
#   scripts/backend-cache.sh restore   unpack a matching distribution (exit 1 if none)
#                                     add --print-path for the restored CEF_ROOT
#   scripts/backend-cache.sh status    show key, cache dir and whether it is a hit
#
# The key covers the committed Chromium tree, tracked edits, generated args.gn,
# package options and host architecture. Artifacts live in $VIMBROWSER_BACKEND_CACHE (default
# ~/.cache/vimbrowser/backend); point it at shared storage (NFS, a synced
# folder, ...) to reuse one machine's build on others. Set
# VIMBROWSER_BACKEND_CACHE_URL=https://host/path to also try downloading
# <key>.tar.zst from a read-only HTTP mirror on restore.
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
chromium="${repo_dir}/backend/chromium"
cache_dir=${VIMBROWSER_BACKEND_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/vimbrowser/backend}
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
  args_hash=$("${repo_dir}/scripts/build-chromium-cef.sh" --print-args | sha256sum | cut -d' ' -f1)
  printf '%s\0' "$tree" "$diff_hash" "$args_hash" "$(uname -s)" "$(uname -m)" \
    "${GN_ARGUMENTS:-}" "${VIMBROWSER_STRIP_RELEASE:-1}" \
    "${VIMBROWSER_PRUNE_LOCALES:-1}" "${VIMBROWSER_KEEP_LOCALES:-en-US,en-GB}" |
    sha256sum | cut -c1-32
}

latest_distrib() {
  local platform=linux64
  if [[ "$(uname -s)" == Darwin ]]; then platform=macosarm64; fi
  ls -d "${distrib_parent}"/cef_binary_*_${platform}_minimal 2>/dev/null | tail -n 1 || true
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
    # Finish extraction before changing the installed package. Ninja must see
    # a changed header even when the cached build predates the current objects.
    staging=$(mktemp -d "${distrib_parent}/.restore.XXXXXXXX")
    trap 'rm -rf -- "$staging"' EXIT
    case "${artifact}" in
      *.zst) zstd -dc "${artifact}" | tar -C "$staging" -xmf - ;;
      *) gzip -dc "${artifact}" | tar -C "$staging" -xmf - ;;
    esac
    python3 - "$staging" "$key" "${2:-}" <<'PY'
import filecmp
import os
from pathlib import Path
import sys

stage = Path(sys.argv[1])
incoming, = stage.iterdir()
if not incoming.match("cef_binary_*_minimal") or incoming.is_symlink() or not incoming.is_dir():
    raise SystemExit("Expected a single CEF distribution in the cache")
target = stage.parent / incoming.name
if target.is_symlink():
    raise SystemExit(f"Cannot replace linked distribution {target}")
if target.exists():
    # tar -m set current mtimes. Preserve the previous times for matching
    # content so an ordinary cache hit needs no compiler or linker work.
    for directory, _, names in os.walk(incoming):
        for name in names:
            new = Path(directory) / name
            old = target / new.relative_to(incoming)
            if (not new.is_symlink() and not old.is_symlink() and old.is_file()
                    and filecmp.cmp(new, old, shallow=False)):
                info = old.stat()
                os.utime(new, ns=(info.st_atime_ns, info.st_mtime_ns))
    previous = stage / "previous"
    target.rename(previous)
    try:
        incoming.rename(target)
    except BaseException:
        previous.rename(target)
        raise
else:
    incoming.rename(target)
if sys.argv[3] == "--print-path":
    print(target)
else:
    print(f"[+] restored backend {sys.argv[2]} into {target}")
PY
    ;;
  *)
    echo "usage: $0 key|status|save|restore" >&2
    exit 2
    ;;
esac
