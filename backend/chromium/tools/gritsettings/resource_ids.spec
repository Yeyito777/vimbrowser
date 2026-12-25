# Copyright 2012 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
#
# This file is used to assign starting resource ids for resources and strings
# used by Chromium.  This is done to ensure that resource ids are unique
# across all the grd files.  If you are adding a new grd file, please add
# a new entry to this file.
#
# The entries below are organized into sections. When adding new entries,
# please use the right section. Try to keep entries in alphabetical order.
#
# - chrome/app/
# - chrome/browser/
# - chrome/ WebUI
# - chrome/ miscellaneous
# - components/
# - content/
# - everything else
#
# The range of ID values, which is used by pak files, is from 0 to 2^16 - 1.
#
# IMPORTANT: For update instructions, see README.md.
{
  # The first entry in the file, SRCDIR, is special: It is a relative path from
  # this file to the base of your checkout.
  "SRCDIR": "../..",

  # START chrome/app section.
  "chrome/app/chromium_strings.grd": {
    "messages": [800],
  },

  # Leave lots of space for generated_resources since it has most of our
  # strings.
  "chrome/app/generated_resources.grd": {
    # Big alignment since strings (previous item) are frequently added.
    "META": {"align": 200},
    "messages": [1000],
  },

  "chrome/app/resources/locale_settings_linux.grd": {
    "messages": [2100],
  },
  "chrome/app/resources/locale_settings_mac.grd": {
    "messages": [2100],
  },

  "chrome/app/theme/chrome_unscaled_resources.grd": {
    "META": {"join": 2},
    "includes": [2120],
  },

  # Leave space for theme_resources since it has many structures.
  "chrome/app/theme/theme_resources.grd": {
    "structures": [2160],
  },
  # END chrome/app section.

  # START chrome/browser section.
  "chrome/browser/browser_resources.grd": {
    # Big alignment at start of section.
    "META": {"align": 100},
    "includes": [2200],
    "structures": [2220],
  },
  # END chrome/browser section.

  # START chrome/ WebUI resources section
  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/certificate_viewer/resources.grd": {
    "META": {"sizes": {"includes": [10],}},
    "includes": [2960],
  },
  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/net_internals/resources.grd": {
    "META": {"sizes": {"includes": [20]}},
    "includes": [4380],
  },
  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/pdf/resources.grd": {
    "META": {"sizes": {"includes": [200]}},
    "includes": [4540],
  },
  "<(SHARED_INTERMEDIATE_DIR)/chrome/browser/resources/sandbox_internals/resources.grd": {
    "META": {"sizes": {"includes": [5],}},
    "includes": [4680],
  },

  # START chrome/ miscellaneous section.
  "chrome/renderer/resources/renderer_resources.grd": {
    "includes": [5580],
    "structures": [5600],
  },

  # START components/ section.
  "components/components_chromium_strings.grd": {
    # Big alignment at start of section.
    "messages": [7020],
  },
  "components/components_locale_settings.grd": {
    "messages": [7060],
  },
  "components/components_strings.grd": {
    "messages": [7080],
  },
  # components/policy/resources/policy_templates.grd and
  # components/policy/resources/policy_templates.build.grd must share the same
  # id because they are based on the same structure, however they are used in
  # different pipelines.
  "components/policy/resources/policy_templates.grd": {
    "structures": [7180],
  },
  "components/policy/resources/policy_templates.build.grd": {
    "structures": [7180],
  },
  "components/resources/components_resources.grd": {
    "META": {"join": 2},
    "includes": [7220],
  },
  "components/resources/components_scaled_resources.grd": {
    "structures": [7240],
  },
  "<(SHARED_INTERMEDIATE_DIR)/components/net_log/resources/resources.grd": {
    "META": {"sizes": {"includes": [5]}},
    "includes": [7385],
  },
  "<(SHARED_INTERMEDIATE_DIR)/components/webui/chrome_urls/resources/resources.grd": {
    "META": {"sizes": {"includes": [10]}},
    "includes": [7450],
  },
  "<(SHARED_INTERMEDIATE_DIR)/components/webui/version/resources/resources.grd": {
    "META": {"sizes": {"includes": [5]}},
    "includes": [7470],
  },
  # END components/ section.

  # START content/ section.
  "content/content_resources.grd": {
    # Big alignment at start of section.
    "META": {"align": 100},
    "includes": [8000],
  },

  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/gpu/resources.grd": {
    "META": {"sizes": {"includes": [20]}},
    "includes": [8080],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/indexed_db/resources.grd": {
    "META": {"sizes": {"includes": [20]}},
    "includes": [8120],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/media/resources.grd": {
    "META": {"sizes": {"includes": [10],}},
    "includes": [8140],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/net/resources.grd": {
    "META": {"sizes": {"includes": [5],}},
    "includes": [8160],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/process/resources.grd": {
    "META": {"sizes": {"includes": [10],}},
    "includes": [8180],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/resources/service_worker/resources.grd": {
    "META": {"sizes": {"includes": [10],}},
    "includes": [8200],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/tracing/tracing_resources.grd": {
    "META": {"sizes": {"includes": [20],}},
    "includes": [8300],
  },
  "<(SHARED_INTERMEDIATE_DIR)/content/browser/webrtc/resources/resources.grd": {
    "META": {"sizes": {"includes": [20],}},
    "includes": [8320],
  },
  # END content/ section.

  # START "everything else" section.

  "device/bluetooth/bluetooth_strings.grd": {
    "messages": [9320],
  },

  "device/fido/fido_strings.grd": {
    "messages": [9340],
  },

  "mojo/public/js/mojo_bindings_resources.grd": {
    "includes": [9480],
  },

  "net/base/net_resources.grd": {
    "includes": [9500],
  },

  "services/services_strings.grd": {
    "messages": [9540],
  },
  "third_party/blink/public/blink_image_resources.grd": {
    "structures": [9560],
  },
  "third_party/blink/public/blink_resources.grd": {
    "includes": [9580],
  },
  "third_party/blink/public/strings/blink_strings.grd": {
    "messages": [9600],
  },
  "third_party/blink/public/strings/permission_element_strings.grd": {
    "messages": [9620],
  },
  "third_party/blink/renderer/modules/media_controls/resources/media_controls_resources.grd": {
    "includes": [9640],
    "structures": [9640],
  },

  "ui/resources/ui_resources.grd": {
    "structures": [9820],
  },
  "ui/resources/ui_unscaled_resources.grd": {
    "includes": [9840],
  },
  "ui/strings/app_locale_settings.grd": {
    "messages": [9860],
  },
  "ui/strings/auto_image_annotation_strings.grd": {
    "messages": [9870],
  },
  "ui/strings/ax_strings.grd": {
    "messages": [9880],
  },
  "ui/strings/ui_strings.grd": {
    "messages": [9900],
  },
  "ui/views/resources/views_resources.grd": {
    "structures": [9940],
  },
  "<(SHARED_INTERMEDIATE_DIR)/ui/webui/resources/webui_resources.grd": {
    "META": {"sizes": {"includes": [1100]}},
    "includes": [10000],
  },

  # This file is generated during the build.
  # .grd extension is required because it's checked before var interpolation.
  "<(DEVTOOLS_GRD_PATH).grd": {
    # In debug build, devtools frontend sources are not bundled and therefore
    # includes a lot of individual resources
    "META": {"sizes": {"includes": [4000],}},
    "includes": [10040],
  },

  # This file is generated during the build.
  "<(SHARED_INTERMEDIATE_DIR)/resources/inspector_overlay/inspector_overlay_resources.grd": {
    "META": {"sizes": {"includes": [50],}},
    "includes": [10060],
  },

  "<(SHARED_INTERMEDIATE_DIR)/third_party/blink/public/strings/permission_element_generated_strings.grd": {
    "META": {"sizes": {"messages": [2000],}},
    "messages": [10080],
  },

  # END "everything else" section.

  "cef/libcef/resources/cef_resources.grd": {
    "includes": [12500],
  },
  "cef/libcef/resources/cef_strings.grd": {
    "messages": [12510],
  }

  # Thinking about appending to the end?
  # Please read the header and find the right section above instead.
}
