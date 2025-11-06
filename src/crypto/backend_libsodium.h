#pragma once
/**
 * backend_libsodium.h
 *
 * Implementation of ICryptoBackend using libsodium.
 * Provides Ed25519 (sign/verify), X25519 (ECDH), HKDF-SHA256, and AES-256-GCM (via sodium’s crypto_aead_aes256gcm_*).
 *
 * Requires: libsodium development headers and library.
 */

#include "ICryptoBackend.h"
#include <sodium.h>
#include <stdexcept>
#include <string>

class LibsodiumBackend : public ICryptoBackend {
public:
    LibsodiumBackend() = default;
    ~LibsodiumBackend() override = default;

    bool Init() override;

    KeyPair GenerateEd25519KeyPair() override;
    KeyPair GenerateX25519KeyPair() override;

    ByteVec SignEd25519(const ByteVec &privKey, const ByteVec &message) override;
    bool VerifyEd25519(const ByteVec &pubKey, const ByteVec &message, const ByteVec &signature) override;

    ByteVec EcdhX25519(const ByteVec &privKey, const ByteVec &peerPubKey) override;

    ByteVec HkdfSha256(const ByteVec &ikm, const ByteVec &salt, const ByteVec &info, size_t outLen) override;

    bool AeadEncrypt(const ByteVec &key,
                     const ByteVec &nonce,
                     const ByteVec &ad,
                     const ByteVec &plaintext,
                     ByteVec &ciphertext,
                     ByteVec &tag) override;

    bool AeadDecrypt(const ByteVec &key,
                     const ByteVec &nonce,
                     const ByteVec &ad,
                     const ByteVec &ciphertext,
                     const ByteVec &tag,
                     ByteVec &plaintext) override;
};
