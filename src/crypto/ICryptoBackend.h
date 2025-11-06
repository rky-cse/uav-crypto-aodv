#pragma once
/**
 * ICryptoBackend.h
 *
 * Minimal, backend-agnostic crypto interface for the UAV secure AODV project.
 *
 * - Provides Ed25519 (sign/verify), X25519 (ECDH) and HKDF + AEAD primitives.
 * - All binary data is represented with ByteVec (std::vector<uint8_t>).
 *
 * Implementations should be lightweight wrappers around libsodium / OpenSSL or
 * other crypto libraries. Implementations should avoid throwing in production;
 * for simplicity some helper methods here may throw on malformed inputs.
 */

#include <cstddef>
#include <cstdint>
#include <vector>

using ByteVec = std::vector<uint8_t>;

struct KeyPair {
    ByteVec pub;   // public key bytes
    ByteVec priv;  // private key bytes
};

class ICryptoBackend {
public:
    virtual ~ICryptoBackend() = default;

    // Initialize backend library (e.g., sodium_init(), OpenSSL init, etc.)
    // Return true on success.
    virtual bool Init() = 0;

    // -------------------
    // Key generation
    // -------------------

    // Generate Ed25519 keypair (signature)
    virtual KeyPair GenerateEd25519KeyPair() = 0;

    // Generate X25519 keypair (key exchange)
    virtual KeyPair GenerateX25519KeyPair() = 0;

    // -------------------
    // Sign / Verify (Ed25519)
    // -------------------

    // Sign message with Ed25519 private key.
    // Returns signature bytes (should be crypto_sign_BYTES long for Ed25519).
    virtual ByteVec SignEd25519(const ByteVec &privKey, const ByteVec &message) = 0;

    // Verify Ed25519 signature. Returns true if valid.
    virtual bool VerifyEd25519(const ByteVec &pubKey, const ByteVec &message, const ByteVec &signature) = 0;

    // -------------------
    // Key agreement (X25519)
    // -------------------

    // Perform ECDH (X25519) and return shared secret bytes.
    // Returns empty vector on failure.
    virtual ByteVec EcdhX25519(const ByteVec &privKey, const ByteVec &peerPubKey) = 0;

    // -------------------
    // Key derivation
    // -------------------

    // HKDF-SHA256: derive outLen bytes from ikm with optional salt/info.
    // Returns derived key material (length == outLen) or empty on error.
    virtual ByteVec HkdfSha256(const ByteVec &ikm, const ByteVec &salt, const ByteVec &info, size_t outLen) = 0;

    // -------------------
    // AEAD (Authenticated Encryption with Associated Data)
    // -------------------

    // Encrypt plaintext using AEAD (e.g., AES-256-GCM or ChaCha20-Poly1305).
    // - key: symmetric key bytes (length depends on algorithm; e.g., 32 bytes for AES-256)
    // - nonce: nonce/IV bytes
    // - ad: associated data (can be empty)
    // - plaintext: input plaintext
    // - ciphertext: output ciphertext (filled by implementation)
    // - tag: authentication tag (filled by implementation, if separate)
    //
    // Returns true on success.
    virtual bool AeadEncrypt(const ByteVec &key,
                             const ByteVec &nonce,
                             const ByteVec &ad,
                             const ByteVec &plaintext,
                             ByteVec &ciphertext,
                             ByteVec &tag) = 0;

    // Decrypt AEAD ciphertext.
    // - tag provided if algorithm uses separate tag; some libs put tag appended to ciphertext.
    // - plaintext is filled on success.
    // Returns true on success (authentication OK).
    virtual bool AeadDecrypt(const ByteVec &key,
                             const ByteVec &nonce,
                             const ByteVec &ad,
                             const ByteVec &ciphertext,
                             const ByteVec &tag,
                             ByteVec &plaintext) = 0;
};
