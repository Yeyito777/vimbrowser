// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/network_session_configurator/browser/network_session_configurator.h"

#include <vector>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "components/network_session_configurator/common/network_switches.h"
#include "net/base/features.h"
#include "net/disk_cache/backend_experiment.h"
#include "net/http/http_network_session.h"
#include "net/quic/quic_context.h"
#include "net/spdy/spdy_session_pool.h"
#include "net/third_party/quiche/src/quiche/http2/core/spdy_protocol.h"
#include "net/third_party/quiche/src/quiche/quic/core/quic_packets.h"
#include "net/third_party/quiche/src/quiche/quic/core/quic_tag.h"
#include "url/scheme_host_port.h"

#if BUILDFLAG(IS_MAC)
#include "base/mac/mac_util.h"
#endif

namespace {

// Gets the value of the specified command line switch, as an integer. If unable
// to convert it to an int (It's not an int, or the switch is not present)
// returns 0.
int GetSwitchValueAsInt(const base::CommandLine& command_line,
                        const std::string& switch_name) {
  int value;
  if (!base::StringToInt(command_line.GetSwitchValueASCII(switch_name),
                         &value)) {
    return 0;
  }
  return value;
}

void ConfigureHttp2Params(const base::CommandLine& command_line,
                          net::HttpNetworkSessionParams* params) {
  // Enable/disable greasing SETTINGS, see
  // https://tools.ietf.org/html/draft-bishop-httpbis-grease-00.
  if (command_line.HasSwitch(switches::kDisableHttp2GreaseSettings)) {
    params->enable_http2_settings_grease = false;
  } else if (command_line.HasSwitch(switches::kEnableHttp2GreaseSettings)) {
    params->enable_http2_settings_grease = true;
  }

  // Optionally define a frame of reserved type to "grease" frame types, see
  // https://tools.ietf.org/html/draft-bishop-httpbis-grease-00.
  if (command_line.HasSwitch(switches::kHttp2GreaseFrameType)) {
    const uint8_t type = 0x0b + 0x1f * base::RandGenerator(8);

    uint8_t flags;
    base::RandBytes(base::byte_span_from_ref(flags));

    const size_t length = base::RandGenerator(7);
    // RandBytesAsString() does not support zero length.
    const std::string payload =
        (length > 0) ? base::RandBytesAsString(length) : std::string();

    params->greased_http2_frame =
        std::optional<net::SpdySessionPool::GreasedHttp2Frame>(
            {type, flags, payload});
  }

  if (command_line.HasSwitch(switches::kHttp2EndStreamWithDataFrame)) {
    params->http2_end_stream_with_data_frame = true;
  }
}

void ConfigureQuicParams(bool is_quic_force_disabled,
                         net::HttpNetworkSessionParams* params,
                         net::QuicParams* quic_params) {
  if (is_quic_force_disabled) {
    params->enable_quic = false;
  }

  if (params->enable_quic) {
    quic_params->use_new_alps_codepoint =
        base::FeatureList::IsEnabled(net::features::kUseNewAlpsCodepointQUIC);
    if (base::FeatureList::IsEnabled(net::features::kAdditionalDelayMainJob) &&
        net::features::kDelayMainJobWithAvailableSpdySession.Get()) {
      quic_params->delay_main_job_with_available_spdy_session = true;
    }
  }

  if (base::FeatureList::IsEnabled(net::features::kLowerQuicMaxPacketSize)) {
    const size_t max_packet_length = net::features::kQuicMaxPacketSize.Get();
    if (max_packet_length != 0) {
      quic_params->max_packet_length = max_packet_length;
    }
  }
}

}  // anonymous namespace

namespace network_session_configurator {

void ParseCommandLine(const base::CommandLine& command_line,
                                    bool is_quic_force_disabled,
                                    net::HttpNetworkSessionParams* params,
                                    net::QuicParams* quic_params) {
  is_quic_force_disabled |= command_line.HasSwitch(switches::kDisableQuic);

  ConfigureQuicParams(is_quic_force_disabled, params, quic_params);
  ConfigureHttp2Params(command_line, params);

  if (command_line.HasSwitch(switches::kDisableHttp2))
    params->enable_http2 = false;

  if (params->enable_quic) {
    if (command_line.HasSwitch(switches::kQuicConnectionOptions)) {
      quic_params->connection_options = quic::ParseQuicTagVector(
          command_line.GetSwitchValueASCII(switches::kQuicConnectionOptions));
    }
    if (command_line.HasSwitch(switches::kQuicClientConnectionOptions)) {
      quic_params->client_connection_options =
          quic::ParseQuicTagVector(command_line.GetSwitchValueASCII(
              switches::kQuicClientConnectionOptions));
    }

    if (command_line.HasSwitch(switches::kQuicMaxPacketLength)) {
      unsigned value;
      if (base::StringToUint(
              command_line.GetSwitchValueASCII(switches::kQuicMaxPacketLength),
              &value)) {
        quic_params->max_packet_length = value;
      }
    }

    if (command_line.HasSwitch(switches::kQuicVersion)) {
      quic::ParsedQuicVersionVector supported_versions =
          quic::ParseQuicVersionVectorString(
              command_line.GetSwitchValueASCII(switches::kQuicVersion));
      if (!supported_versions.empty())
        quic_params->supported_versions = supported_versions;
    }

    if (command_line.HasSwitch(switches::kOriginToForceQuicOn)) {
      std::string origins =
          command_line.GetSwitchValueASCII(switches::kOriginToForceQuicOn);
      for (const std::string& host_port : base::SplitString(
               origins, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL)) {
        if (host_port == "*")
          quic_params->force_quic_everywhere = true;
        net::HostPortPair quic_host_port =
            net::HostPortPair::FromString(host_port);
        if (!quic_host_port.IsEmpty()) {
          quic_params->origins_to_force_quic_on.insert(url::SchemeHostPort(
              "https", quic_host_port.host(), quic_host_port.port()));
        }
      }
    }

    if (command_line.HasSwitch(switches::kWebTransportDeveloperMode)) {
      quic_params->webtransport_developer_mode = true;
    }
  }

  // Parameters only controlled by command line.
  if (command_line.HasSwitch(switches::kEnableUserAlternateProtocolPorts)) {
    params->enable_user_alternate_protocol_ports = true;
  }
  if (command_line.HasSwitch(switches::kIgnoreCertificateErrors)) {
    params->ignore_certificate_errors = true;
  }
  if (command_line.HasSwitch(switches::kTestingFixedHttpPort)) {
    params->testing_fixed_http_port =
        GetSwitchValueAsInt(command_line, switches::kTestingFixedHttpPort);
  }
  if (command_line.HasSwitch(switches::kTestingFixedHttpsPort)) {
    params->testing_fixed_https_port =
        GetSwitchValueAsInt(command_line, switches::kTestingFixedHttpsPort);
  }
}

net::URLRequestContextBuilder::HttpCacheParams::Type ChooseCacheType() {
  if (base::FeatureList::IsEnabled(
          net::features::kDiskCacheBackendExperiment)) {
    switch (net::features::kDiskCacheBackendParam.Get()) {
      case net::features::DiskCacheBackend::kDefault:
        break;
      case net::features::DiskCacheBackend::kSimple:
        return net::URLRequestContextBuilder::HttpCacheParams::DISK_SIMPLE;
      case net::features::DiskCacheBackend::kBlockfile:
        return net::URLRequestContextBuilder::HttpCacheParams::DISK_BLOCKFILE;
    }
  }
  return disk_cache::IsSimpleBackendEnabledByDefaultPlatform()
             ? net::URLRequestContextBuilder::HttpCacheParams::DISK_SIMPLE
             : net::URLRequestContextBuilder::HttpCacheParams::DISK_BLOCKFILE;
}

}  // namespace network_session_configurator
