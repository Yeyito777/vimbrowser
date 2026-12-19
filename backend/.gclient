solutions = [
  {
    "name": "src",
    "url": "https://chromium.googlesource.com/chromium/src.git",
    "deps_file": "DEPS",
    "managed": False,
    "custom_deps": {},
    "custom_vars": {
      "checkout_pgo_profiles": False,
      # ResultDB test-location metadata scans every platform ownership tree and
      # is unrelated to building vimbrowser. Unsupported platform roots are
      # physically absent from this fork, so never run that developer-only hook.
      "generate_location_tags": False,
      "source_tarball": False,
      "siso_version": "latest",
    },
  },
]
target_os = []
