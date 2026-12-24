// Copyright 2013 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef QUICHE_QUIC_CORE_CRYPTO_QUIC_CRYPTO_CLIENT_CONFIG_H_
#define QUICHE_QUIC_CORE_CRYPTO_QUIC_CRYPTO_CLIENT_CONFIG_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/strings/string_view.h"
#include "openssl/base.h"
#include "openssl/ssl.h"
#include "quiche/quic/core/crypto/crypto_handshake.h"
#include "quiche/quic/core/crypto/quic_random.h"
#include "quiche/quic/core/crypto/transport_parameters.h"
#include "quiche/quic/core/quic_connection_id.h"
#include "quiche/quic/core/quic_error_codes.h"
#include "quiche/quic/core/quic_server_id.h"
#include "quiche/quic/core/quic_time.h"
#include "quiche/quic/core/quic_types.h"
#include "quiche/quic/core/quic_versions.h"
#include "quiche/common/platform/api/quiche_export.h"
#include "quiche/common/platform/api/quiche_logging.h"
#include "quiche/common/platform/api/quiche_reference_counted.h"

namespace quic {

class ProofVerifier;
class ProofVerifyDetails;

// QuicResumptionState stores the state a client needs for performing connection
// resumption.
struct QUICHE_EXPORT QuicResumptionState {
  // |tls_session| holds the cryptographic state necessary for a resumption. It
  // includes the ALPN negotiated on the connection where the ticket was
  // received.
  bssl::UniquePtr<SSL_SESSION> tls_session;

  // If the application using QUIC doesn't support 0-RTT handshakes or the
  // client didn't receive a 0-RTT capable session ticket from the server,
  // |transport_params| will be null. Otherwise, it will contain the transport
  // parameters received from the server on the original connection.
  std::unique_ptr<TransportParameters> transport_params = nullptr;

  // If |transport_params| is null, then |application_state| is ignored and
  // should be empty. |application_state| contains serialized state that the
  // client received from the server at the application layer that the client
  // needs to remember when performing a 0-RTT handshake.
  std::unique_ptr<ApplicationState> application_state = nullptr;

  // Opaque token received in NEW_TOKEN frame if any.
  std::string token;
};

// SessionCache is an interface for managing storing and retrieving
// QuicResumptionState structs.
class QUICHE_EXPORT SessionCache {
 public:
  virtual ~SessionCache() {}

  // Inserts |session|, |params|, and |application_states| into the cache, keyed
  // by |server_id|. Insert is first called after all three values are present.
  // The ownership of |session| is transferred to the cache, while other two are
  // copied. Multiple sessions might need to be inserted for a connection.
  // SessionCache implementations should support storing
  // multiple entries per server ID.
  virtual void Insert(const QuicServerId& server_id,
                      bssl::UniquePtr<SSL_SESSION> session,
                      const TransportParameters& params,
                      const ApplicationState* application_state) = 0;

  // Lookup is called once at the beginning of each TLS handshake to potentially
  // provide the saved state both for the TLS handshake and for sending 0-RTT
  // data (if supported). Lookup may return a nullptr. Implementations should
  // delete cache entries after returning them in Lookup so that session tickets
  // are used only once.
  virtual std::unique_ptr<QuicResumptionState> Lookup(
      const QuicServerId& server_id, QuicWallTime now, const SSL_CTX* ctx) = 0;

  // Called when 0-RTT is rejected. Disables early data for all the TLS tickets
  // associated with |server_id|.
  virtual void ClearEarlyData(const QuicServerId& server_id) = 0;

  // Called when NEW_TOKEN frame is received.
  virtual void OnNewTokenReceived(const QuicServerId& server_id,
                                  absl::string_view token) = 0;

  // Called to remove expired entries.
  virtual void RemoveExpiredEntries(QuicWallTime now) = 0;

  // Clear the session cache.
  virtual void Clear() = 0;

  // Returns the current size of the cache.
  virtual size_t GetSize() const = 0;

  // Returns the maximum size of the cache.
  virtual size_t GetMaxSize() const = 0;

  // Update the maximum size of the cache. If the new capacity is smaller than
  // current size, evicts the oldest entries.
  virtual void UpdateMaxSize(size_t max_entries) = 0;
};

// QuicCryptoClientConfig contains crypto-related configuration settings for a
// client. Note that this object isn't thread-safe. It's designed to be used on
// a single thread at a time.
class QUICHE_EXPORT QuicCryptoClientConfig {
 public:
  // DEPRECATED: Use the constructor below instead.
  explicit QuicCryptoClientConfig(
      std::unique_ptr<ProofVerifier> proof_verifier);
  QuicCryptoClientConfig(std::unique_ptr<ProofVerifier> proof_verifier,
                         std::shared_ptr<SessionCache> session_cache);
  QuicCryptoClientConfig(const QuicCryptoClientConfig&) = delete;
  QuicCryptoClientConfig& operator=(const QuicCryptoClientConfig&) = delete;
  ~QuicCryptoClientConfig();

  ProofVerifier* proof_verifier() const;
  SessionCache* session_cache() const;
  SSL_CTX* ssl_ctx() const;

  // The groups to use for key exchange in the TLS handshake.
  const std::vector<uint16_t>& preferred_groups() const {
    return preferred_groups_;
  }

  // If non-empty, the groups for which to send key shares in the TLS handshake.
  const std::vector<uint16_t>& client_key_shares() const {
    return client_key_shares_;
  }

  // Sets the preferred groups that will be used in the TLS handshake. Values
  // in the |preferred_groups| vector are NamedGroup enum codepoints from
  // https://datatracker.ietf.org/doc/html/rfc8446#section-4.2.7.
  void set_preferred_groups(const std::vector<uint16_t>& preferred_groups) {
    preferred_groups_ = preferred_groups;
  }

  // Sets the groups for which to send key shares in the TLS handshake. Values
  // in the |key_shares| vector are NamedGroup enum codepoints from
  // https://datatracker.ietf.org/doc/html/rfc8446#section-4.2.7.
  void set_client_key_shares(const std::vector<uint16_t>& key_shares) {
    client_key_shares_ = key_shares;
  }

  bool alps_use_new_codepoint() const { return alps_use_new_codepoint_; }
  void set_alps_use_new_codepoint(bool new_value) {
    alps_use_new_codepoint_ = new_value;
  }

  std::optional<ssl_compliance_policy_t> ssl_compliance_policy() const {
    return ssl_compliance_policy_;
  }

  void set_ssl_compliance_policy(ssl_compliance_policy_t policy) {
    QUICHE_DCHECK_NE(ssl_compliance_policy_none, policy)
        << "ssl_compliance_policy_none is not a valid policy to set.";
    if (policy != ssl_compliance_policy_none) {
      ssl_compliance_policy_.emplace(policy);
    }
  }

  const QuicSSLConfig& ssl_config() const { return ssl_config_; }
  QuicSSLConfig& ssl_config() { return ssl_config_; }

 private:
  std::unique_ptr<ProofVerifier> proof_verifier_;
  std::shared_ptr<SessionCache> session_cache_;

  bssl::UniquePtr<SSL_CTX> ssl_ctx_;

  // The groups to use for key exchange in the TLS handshake.
  std::vector<uint16_t> preferred_groups_;

  // If non-empty, the groups for which to send key shares in the initial
  // ClientHello of the TLS handshake.
  std::vector<uint16_t> client_key_shares_;

  // Set whether ALPS uses the new codepoint or not.
  bool alps_use_new_codepoint_ = true;

  // If not nullopt, the SSL compliance policy to use. See documentation for
  // ssl_compliance_policy_t values in BoringSSL:
  // https://commondatastorage.googleapis.com/chromium-boringssl-docs/ssl.h.html#Compliance-policy-configurations
  std::optional<ssl_compliance_policy_t> ssl_compliance_policy_ = std::nullopt;

  // Configs applied to BoringSSL's SSL object. TLS only.
  QuicSSLConfig ssl_config_;
};

}  // namespace quic

#endif  // QUICHE_QUIC_CORE_CRYPTO_QUIC_CRYPTO_CLIENT_CONFIG_H_
