#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

usage() {
  cat >&2 <<'EOF'
usage: scripts/sync-chromium-runtime.sh <chromium-out-dir> <runtime-dir>
       scripts/sync-chromium-runtime.sh --to-distrib <chromium-out-dir> <cef-dist-root>
       scripts/sync-chromium-runtime.sh --from-distrib <runtime-dir> <cef-input>...
EOF
  exit 2
}

strip_tool=${STRIP:-strip}
strip_enabled=${VIMBROWSER_STRIP_RELEASE:-1}
changed=0

is_elf() {
  local path=$1
  [[ -f "${path}" ]] || return 1
  local magic
  magic=$(od -An -N4 -tx1 "${path}" 2>/dev/null | tr -d '[:space:]')
  [[ "${magic}" == "7f454c46" ]]
}

elf_build_id() {
  local path=$1
  readelf -n "${path}" 2>/dev/null | awk '/Build ID:/ && !found { print $3; found=1 }'
}

same_elf_build_id() {
  local src=$1
  local dst=$2
  local src_build_id dst_build_id
  src_build_id=$(elf_build_id "${src}")
  [[ -n "${src_build_id}" ]] || return 1
  dst_build_id=$(elf_build_id "${dst}")
  [[ "${src_build_id}" == "${dst_build_id}" ]]
}

copy_file() {
  local src=$1
  local dst=$2
  [[ -f "${src}" ]] || return 0

  # CMake can copy an older CEF distribution over this runtime with a NEW
  # destination mtime. Timestamps therefore cannot prove backend identity.
  # Compare ELF build IDs (stripped/unstripped compatible), or exact payloads.
  if [[ -f "${dst}" ]]; then
    if [[ "$strip_enabled" == 1 ]] && is_elf "$src" && is_elf "$dst" && same_elf_build_id "$src" "$dst"; then
      return 0
    fi
    if cmp -s "${src}" "${dst}"; then
      return 0
    fi
  fi

  # Existing processes can still have these files mapped. This includes
  # resources.pak, ICU and the V8 snapshot as well as shared libraries.
  (
    local tmp
    tmp=$(mktemp "${dst}.XXXXXX")
    trap 'rm -f -- "$tmp"' EXIT
    if [[ "$strip_enabled" == 1 ]] && is_elf "$src"; then
      if ! "$strip_tool" --strip-unneeded -o "$tmp" "$src" 2>/dev/null; then
        cp -pL "$src" "$tmp"
        "$strip_tool" --strip-unneeded "$tmp" 2>/dev/null || "$strip_tool" "$tmp"
      fi
      chmod --reference="$src" "$tmp"
    else
      cp -pL --reflink=auto "$src" "$tmp"
    fi
    mv -fT -- "$tmp" "$dst"
    trap - EXIT
  )

  changed=1
  echo "synced ${src#${repo_dir}/} -> ${dst#${repo_dir}/}"
}

locale_is_kept() {
  local base=$1
  [[ "${VIMBROWSER_PRUNE_LOCALES:-1}" == 1 ]] || return 0
  local keep_locales_csv=${VIMBROWSER_KEEP_LOCALES:-en-US,en-GB}
  local locale
  IFS=',' read -ra locales <<<"${keep_locales_csv}"
  for locale in "${locales[@]}"; do
    locale=${locale//[[:space:]]/}
    [[ -n "${locale}" ]] || continue
    case "${base}" in
      "${locale}.pak"|"${locale}.pak.info"|"${locale}"_*.pak|"${locale}"_*.pak.info)
        return 0
        ;;
    esac
  done
  return 1
}

sync_locales() {
  local src_dir=$1
  local dst_dir=$2
  [[ -d "${src_dir}" ]] || return 0
  mkdir -p "${dst_dir}"

  local file base removed=0
  while IFS= read -r -d '' file; do
    base=${file##*/}
    if locale_is_kept "${base}"; then
      copy_file "${file}" "${dst_dir}/${base}"
    fi
  done < <(find "${src_dir}" -type f \( -name '*.pak' -o -name '*.pak.info' \) -print0)

  while IFS= read -r -d '' file; do
    base=${file##*/}
    if ! locale_is_kept "${base}" || [[ ! -f "${src_dir}/${base}" ]]; then
      rm -f "${file}"
      removed=$((removed + 1))
      changed=1
    fi
  done < <(find "${dst_dir}" -type f \( -name '*.pak' -o -name '*.pak.info' \) -print0)

  if (( removed > 0 )); then
    echo "removed ${removed} stale runtime locales from ${dst_dir#${repo_dir}/}"
  fi
}

if [[ ${1:-} == --from-distrib ]]; then
  (( $# >= 3 )) || usage
  destination=$2
  shift 2
  # CMake supplies the complete file list from this CEF package. Validate it
  # before modifying the runtime. Keep packaged files byte-for-byte identical.
  for input in "$@"; do
    if [[ ! -f "$input" && ! ( "${input##*/}" == locales && -d "$input" ) ]]; then
      echo "error: required CEF input missing: $input" >&2
      exit 1
    fi
  done
  strip_enabled=0
  mkdir -p "$destination"
  for input in "$@"; do
    if [[ -d "$input" ]]; then
      sync_locales "$input" "$destination/locales"
    else
      copy_file "$input" "$destination/${input##*/}"
    fi
  done
else
  if [[ ${1:-} == --to-distrib ]]; then
    shift
    (( $# == 2 )) || usage
    binaries=$2/Release
    resources=$2/Resources
  else
    (( $# == 2 )) || usage
    binaries=$2
    resources=$2
  fi
  out_dir=$1
  destination=$2
  if [[ ! -d "$out_dir" ]]; then
    echo "error: Chromium output dir missing: $out_dir" >&2
    exit 1
  fi
  mkdir -p "$binaries" "$resources"
  copy_file "$out_dir/chrome_sandbox" "$binaries/chrome-sandbox"
  for name in libcef.so libEGL.so libGLESv2.so libvk_swiftshader.so libvulkan.so.1 \
              vk_swiftshader_icd.json v8_context_snapshot.bin; do
    copy_file "$out_dir/$name" "$binaries/$name"
  done
  for name in chrome_100_percent.pak chrome_200_percent.pak resources.pak icudtl.dat; do
    copy_file "$out_dir/$name" "$resources/$name"
  done
  sync_locales "$out_dir/locales" "$resources/locales"
fi

if (( changed )); then
  echo "[+] Updated CEF runtime: $destination"
else
  echo "[+] CEF runtime already up to date: $destination"
fi
