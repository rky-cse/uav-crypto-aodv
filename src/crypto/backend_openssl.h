#pragma once
/**
 * backend_openssl.h
 *
 * Implementation of ICryptoBackend using OpenSSL EVP API.
 * Supports:
 *  - Ed25519 signatures (EVP_PKEY_ED25519)
 *  - X25519 key exchange (EVP_PKEY_X25519)
 *  - HKDF (HKDF with SHA-256)
 *  - AES-256-GCM AEAD encryption/decryption
 */

#include "ICryptoBackend.h"
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <openssl/err.h>
#include <stdexcept>
#include <string>
#include <vector>

class OpenSSLBackend : public ICryptoBackend {
public:
    OpenSSLBackend();
    ~OpenSSLBackend() override;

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

private:
    void PrintLastError(const std::string &msg);
};
