// Copyright (c) 2013 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "quiche/quic/core/crypto/crypto_utils.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

#include "absl/base/macros.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "openssl/bytestring.h"
#include "openssl/err.h"
#include "openssl/hkdf.h"
#include "openssl/mem.h"
#include "openssl/sha.h"
#include "quiche/quic/core/crypto/aes_128_gcm_decrypter.h"
#include "quiche/quic/core/crypto/aes_128_gcm_encrypter.h"
#include "quiche/quic/core/crypto/quic_crypter.h"
#include "quiche/quic/core/crypto/quic_decrypter.h"
#include "quiche/quic/core/crypto/quic_encrypter.h"
#include "quiche/quic/core/crypto/quic_random.h"
#include "quiche/quic/core/quic_connection_id.h"
#include "quiche/quic/core/quic_constants.h"
#include "quiche/quic/core/quic_data_writer.h"
#include "quiche/quic/core/quic_time.h"
#include "quiche/quic/core/quic_types.h"
#include "quiche/quic/core/quic_utils.h"
#include "quiche/quic/core/quic_versions.h"
#include "quiche/quic/platform/api/quic_bug_tracker.h"
#include "quiche/quic/platform/api/quic_logging.h"
#include "quiche/common/quiche_endian.h"
#include "quiche/common/wire_serialization.h"

namespace quic {

namespace {

inline constexpr size_t kMaxKeySize = 32;
inline constexpr size_t kMaxIVSize = 12;

// Implements the HKDF-Expand-Label function as defined in section 7.1 of RFC
// 8446. The HKDF-Expand-Label function takes 4 explicit arguments (Secret,
// Label, Context, and Length), as well as implicit PRF which is the hash
// function negotiated by TLS. Its use in QUIC (as needed by the QUIC stack,
// instead of as used internally by the TLS stack) is only for deriving initial
// secrets for obfuscation, for calculating packet protection keys and IVs from
// the corresponding packet protection secret and key update in the same quic
// session. None of these uses need a Context (a zero-length context is
// provided), so this argument is omitted here.
//
// The implicit PRF is explicitly passed into HkdfExpandLabel as |prf|; the
// Secret, Label, and Length are passed in as |secret|, |label|, and
// |out_len|, respectively. The resulting expanded secret is returned.
bool HkdfExpandLabel(const EVP_MD* prf, absl::Span<const uint8_t> secret,
                     absl::string_view label, absl::Span<uint8_t> out) {
  constexpr absl::string_view kLabelPrefix = "tls13 ";
  constexpr size_t kMaxLabelLength = 10;  // "quicv2 key" is the longest
  QUICHE_DCHECK_LE(label.length(), kMaxLabelLength);
  char quic_hkdf_label[sizeof(uint16_t) + sizeof(uint8_t) +
                       kLabelPrefix.length() + kMaxLabelLength +
                       sizeof(uint8_t)];
  QuicDataWriter writer(ABSL_ARRAYSIZE(quic_hkdf_label), quic_hkdf_label);
  if (!quiche::SerializeIntoWriter(
           writer, quiche::WireUint16(static_cast<uint16_t>(out.length())),
           quiche::WireUint8(
               static_cast<uint8_t>(kLabelPrefix.length() + label.length())),
           quiche::WireBytes(kLabelPrefix), quiche::WireBytes(label),
           quiche::WireUint8(0))
           .ok()) {
    QUIC_LOG(ERROR) << "Failed to serialize label";
    return false;
  }
  if (!HKDF_expand(out.data(), out.size(), prf, secret.data(), secret.size(),
                   reinterpret_cast<const uint8_t*>(quic_hkdf_label),
                   writer.length())) {
    QUIC_LOG(ERROR) << "Running HKDF-Expand-Label failed";
    return false;
  }
  return true;
}

// "quicv2 key" is the longest string for a version label.
constexpr size_t kMaxVersionLabelLength = 10;

}  // namespace

// Populates |out| with the label for |version| and |predicate|, returning a
// string_view of the correct length.
absl::string_view GetLabelForVersion(const ParsedQuicVersion& version,
                                     absl::string_view predicate,
                                     absl::Span<char> out) {
  QuicDataWriter writer(out.size(), out.data());
  writer.WriteStringPiece("quic ");
  writer.WriteStringPiece(predicate);
  return absl::string_view(out.data(), writer.length());
}

// static
void CryptoUtils::InitializeCrypterSecrets(const EVP_MD* prf,
                                           absl::Span<const uint8_t> pp_secret,
                                           const ParsedQuicVersion& version,
                                           QuicCrypter* crypter) {
  SetKeyAndIV(prf, pp_secret, version, crypter);
  uint8_t header_protection_key[kMaxKeySize];
  QUIC_BUG_IF(quic_bug_hp_length_mismatch,
              crypter->GetKeySize() > sizeof(header_protection_key))
      << "HP length does not match crypter";
  GenerateHeaderProtectionKey(
      prf, pp_secret, version,
      absl::Span<uint8_t>(header_protection_key, crypter->GetKeySize()));
  crypter->SetHeaderProtectionKey(absl::string_view(
      reinterpret_cast<char*>(header_protection_key), crypter->GetKeySize()));
}

// static
void CryptoUtils::SetKeyAndIV(const EVP_MD* prf,
                              absl::Span<const uint8_t> pp_secret,
                              const ParsedQuicVersion& version,
                              QuicCrypter* crypter) {
  uint8_t key[kMaxKeySize];
  QUIC_BUG_IF(quic_bug_key_length_mismatch, crypter->GetKeySize() > sizeof(key))
      << "Key length does not match crypter";

  char version_label_raw[kMaxVersionLabelLength];
  constexpr absl::string_view kKeyPredicate = "key";
  absl::string_view version_label = GetLabelForVersion(
      version, kKeyPredicate,
      absl::Span<char>(version_label_raw, kMaxVersionLabelLength));
  HkdfExpandLabel(prf, pp_secret, version_label,
                  absl::Span<uint8_t>(key, crypter->GetKeySize()));
  uint8_t iv[kMaxIVSize];
  QUIC_BUG_IF(quic_bug_iv_length_mismatch, crypter->GetIVSize() > sizeof(iv))
      << "IV length does not match crypter";
  constexpr absl::string_view kIvPredicate = "iv";
  version_label = GetLabelForVersion(
      version, kIvPredicate,
      absl::Span<char>(version_label_raw, kMaxVersionLabelLength));
  HkdfExpandLabel(prf, pp_secret, version_label,
                  absl::Span<uint8_t>(iv, crypter->GetIVSize()));
  crypter->SetKey(
      absl::string_view(reinterpret_cast<char*>(key), crypter->GetKeySize()));
  crypter->SetIV(
      absl::string_view(reinterpret_cast<char*>(iv), crypter->GetIVSize()));
}

// static
bool CryptoUtils::GenerateHeaderProtectionKey(
    const EVP_MD* prf, absl::Span<const uint8_t> pp_secret,
    const ParsedQuicVersion& version, absl::Span<uint8_t> out) {
  char version_label_raw[kMaxVersionLabelLength];
  constexpr absl::string_view kHeaderProtectionPredicate = "hp";
  absl::string_view version_label = GetLabelForVersion(
      version, kHeaderProtectionPredicate,
      absl::Span<char>(version_label_raw, kMaxVersionLabelLength));
  return HkdfExpandLabel(prf, pp_secret, version_label, out);
}

// static
bool CryptoUtils::GenerateNextKeyPhaseSecret(
    const EVP_MD* prf, const ParsedQuicVersion& version,
    const absl::Span<const uint8_t> current_secret, absl::Span<uint8_t> out) {
  char version_label_raw[kMaxVersionLabelLength];
  constexpr absl::string_view kKeyUpdatePredicate = "ku";
  absl::string_view version_label = GetLabelForVersion(
      version, kKeyUpdatePredicate,
      absl::Span<char>(version_label_raw, kMaxVersionLabelLength));
  return HkdfExpandLabel(prf, current_secret, version_label, out);
}

namespace {

// Salt from RFC 9001, section 5.2.
const uint8_t kRFCv1InitialSalt[] = {0x38, 0x76, 0x2c, 0xf7, 0xf5, 0x59, 0x34,
                                     0xb3, 0x4d, 0x17, 0x9a, 0xe6, 0xa4, 0xc8,
                                     0x0c, 0xad, 0xcc, 0xbb, 0x7f, 0x0a};
// Retry Integrity Protection Key and Nonce from RFC 9001, section 5.8.
const uint8_t kRFCv1RetryIntegrityKey[] = {0xbe, 0x0c, 0x69, 0x0b, 0x9f, 0x66,
                                           0x57, 0x5a, 0x1d, 0x76, 0x6b, 0x54,
                                           0xe3, 0x68, 0xc8, 0x4e};
const uint8_t kRFCv1RetryIntegrityNonce[] = {
    0x46, 0x15, 0x99, 0xd3, 0x5d, 0x63, 0x2b, 0xf2, 0x23, 0x98, 0x25, 0xbb};
}  // namespace

// static
void CryptoUtils::PopulateInitialObfuscators(Perspective perspective,
                                             const ParsedQuicVersion& version,
                                             QuicConnectionId& connection_id,
                                             QuicCrypter* encrypter,
                                             QuicCrypter* decrypter) {
  QUIC_BUG_IF(quic_bug_12871_1, !QuicUtils::IsConnectionIdValidForVersion(
                                    connection_id, version.transport_version))
      << "CreateTlsInitialCrypters: attempted to use connection ID "
      << connection_id << " which is invalid with version " << version;
  const EVP_MD* hash = EVP_sha256();

  QUICHE_DCHECK(version == ParsedQuicVersion::RFCv1());
  uint8_t handshake_secret_raw[EVP_MAX_MD_SIZE];
  size_t handshake_secret_len;
  const bool hkdf_extract_success =
      HKDF_extract(handshake_secret_raw, &handshake_secret_len, hash,
                   reinterpret_cast<const uint8_t*>(connection_id.data()),
                   connection_id.length(), kRFCv1InitialSalt,
                   ABSL_ARRAYSIZE(kRFCv1InitialSalt));
  QUIC_BUG_IF(quic_bug_12871_2, !hkdf_extract_success)
      << "HKDF_extract failed when creating initial crypters";
  absl::Span<const uint8_t> handshake_secret(handshake_secret_raw,
                                             handshake_secret_len);

  constexpr absl::string_view kClientLabel = "client in";
  constexpr absl::string_view kServerLabel = "server in";
  absl::string_view encryption_label, decryption_label;
  if (perspective == Perspective::IS_CLIENT) {
    encryption_label = absl::string_view(kClientLabel);
    decryption_label = absl::string_view(kServerLabel);
  } else {
    encryption_label = absl::string_view(kServerLabel);
    decryption_label = absl::string_view(kClientLabel);
  }
  if (encrypter != nullptr) {
    uint8_t encryption_secret[32];
    QUIC_BUG_IF(quic_bug_digest_mismatch,
                EVP_MD_size(hash) != sizeof(encryption_secret))
        << "EVP_MD_size(hash) != sizeof(encryption_secret)";
    HkdfExpandLabel(
        hash, handshake_secret, encryption_label,
        absl::Span<uint8_t>(encryption_secret, sizeof(encryption_secret)));
    InitializeCrypterSecrets(hash, encryption_secret, version, encrypter);
  }
  if (decrypter != nullptr) {
    uint8_t decryption_secret[32];
    QUIC_BUG_IF(quic_bug_digest_mismatch,
                EVP_MD_size(hash) != sizeof(decryption_secret))
        << "EVP_MD_size(hash) != sizeof(decryption_secret)";
    HkdfExpandLabel(
        hash, handshake_secret, decryption_label,
        absl::Span<uint8_t>(decryption_secret, sizeof(decryption_secret)));
    InitializeCrypterSecrets(hash, decryption_secret, version, decrypter);
  }
}

// static
void CryptoUtils::CreateInitialObfuscators(Perspective perspective,
                                           ParsedQuicVersion version,
                                           QuicConnectionId connection_id,
                                           CrypterPair* crypters) {
  crypters->encrypter = std::make_unique<Aes128GcmEncrypter>();
  crypters->decrypter = std::make_unique<Aes128GcmDecrypter>();

  PopulateInitialObfuscators(perspective, version, connection_id,
                             crypters->encrypter.get(),
                             crypters->decrypter.get());
}

// static
bool CryptoUtils::ValidateRetryIntegrityTag(
    ParsedQuicVersion version, QuicConnectionId original_connection_id,
    absl::string_view retry_without_tag, absl::string_view integrity_tag) {
  unsigned char computed_integrity_tag[kRetryIntegrityTagLength];
  if (integrity_tag.length() != ABSL_ARRAYSIZE(computed_integrity_tag)) {
    QUIC_BUG(quic_bug_10699_4)
        << "Invalid retry integrity tag length " << integrity_tag.length();
    return false;
  }
  char retry_pseudo_packet[kMaxIncomingPacketSize + 256];
  QuicDataWriter writer(ABSL_ARRAYSIZE(retry_pseudo_packet),
                        retry_pseudo_packet);
  if (!writer.WriteLengthPrefixedConnectionId(original_connection_id)) {
    QUIC_BUG(quic_bug_10699_5)
        << "Failed to write original connection ID in retry pseudo packet";
    return false;
  }
  if (!writer.WriteStringPiece(retry_without_tag)) {
    QUIC_BUG(quic_bug_10699_6)
        << "Failed to write retry without tag in retry pseudo packet";
    return false;
  }
  QUICHE_DCHECK(version == ParsedQuicVersion::RFCv1());
  const absl::string_view key(
      reinterpret_cast<const char*>(kRFCv1RetryIntegrityKey),
      ABSL_ARRAYSIZE(kRFCv1RetryIntegrityKey));
  const absl::string_view nonce(
      reinterpret_cast<const char*>(kRFCv1RetryIntegrityNonce),
      ABSL_ARRAYSIZE(kRFCv1RetryIntegrityNonce));
  Aes128GcmEncrypter crypter;
  crypter.SetKey(key);
  absl::string_view associated_data(writer.data(), writer.length());
  absl::string_view plaintext;  // Plaintext is empty.
  if (!crypter.Encrypt(nonce, associated_data, plaintext,
                       computed_integrity_tag)) {
    QUIC_BUG(quic_bug_10699_7) << "Failed to compute retry integrity tag";
    return false;
  }
  if (CRYPTO_memcmp(computed_integrity_tag, integrity_tag.data(),
                    ABSL_ARRAYSIZE(computed_integrity_tag)) != 0) {
    QUIC_DLOG(ERROR) << "Failed to validate retry integrity tag";
    return false;
  }
  return true;
}

// static
bool CryptoUtils::ValidateChosenVersion(
    const QuicVersionLabel& version_information_chosen_version,
    const ParsedQuicVersion& session_version, std::string* error_details) {
  if (version_information_chosen_version !=
      CreateQuicVersionLabel(session_version)) {
    *error_details = absl::StrCat(
        "Detected version mismatch: version_information contained ",
        QuicVersionLabelToString(version_information_chosen_version),
        " instead of ", ParsedQuicVersionToString(session_version));
    return false;
  }
  return true;
}

// static
bool CryptoUtils::ValidateServerVersions(
    const QuicVersionLabelVector& version_information_other_versions,
    const ParsedQuicVersion& session_version,
    const ParsedQuicVersionVector& client_original_supported_versions,
    std::string* error_details) {
  if (client_original_supported_versions.empty()) {
    // We did not receive a version negotiation packet.
    return true;
  }
  // Parse the server's other versions.
  ParsedQuicVersionVector parsed_other_versions =
      ParseQuicVersionLabelVector(version_information_other_versions);
  // Find the first version that we originally supported that is listed in the
  // server's other versions.
  ParsedQuicVersion expected_version = ParsedQuicVersion::Unsupported();
  for (const ParsedQuicVersion& client_version :
       client_original_supported_versions) {
    if (std::find(parsed_other_versions.begin(), parsed_other_versions.end(),
                  client_version) != parsed_other_versions.end()) {
      expected_version = client_version;
      break;
    }
  }
  if (expected_version != session_version) {
    *error_details = absl::StrCat(
        "Downgrade attack detected: used ",
        ParsedQuicVersionToString(session_version), " but ServerVersions(",
        version_information_other_versions.size(), ")[",
        QuicVersionLabelVectorToString(version_information_other_versions, ",",
                                       30),
        "] ClientOriginalVersions(", client_original_supported_versions.size(),
        ")[",
        ParsedQuicVersionVectorToString(client_original_supported_versions, ",",
                                        30),
        "]");
    return false;
  }
  return true;
}

std::string CryptoUtils::GetSSLErrorStack() {
  std::string result;
  const char* file;
  const char* data;
  int line;
  int flags;
  int packed_error = ERR_get_error_line_data(&file, &line, &data, &flags);
  if (packed_error != 0) {
    char buffer[ERR_ERROR_STRING_BUF_LEN];
    while (packed_error != 0) {
      ERR_error_string_n(packed_error, buffer, sizeof(buffer));
      absl::StrAppendFormat(&result, "[%s:%d] %s", PosixBasename(file), line,
                            buffer);
      if (data && (flags & ERR_TXT_STRING)) {
        absl::StrAppendFormat(&result, "(%s)", data);
      }
      packed_error = ERR_get_error_line_data(&file, &line, &data, &flags);
      if (packed_error != 0) {
        absl::StrAppend(&result, ", ");
      }
    }
  }
  return result;
}

}  // namespace quic
