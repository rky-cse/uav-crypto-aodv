#include "backend_libsodium.h"
#include <iostream>

bool LibsodiumBackend::Init() {
    if (sodium_init() < 0) {
        std::cerr << "[LibsodiumBackend] sodium_init() failed\n";
        return false;
    }
    return true;
}

// --------------------
// Key Generation
// --------------------
KeyPair LibsodiumBackend::GenerateEd25519KeyPair() {
    KeyPair kp;
    kp.pub.resize(crypto_sign_PUBLICKEYBYTES);
    kp.priv.resize(crypto_sign_SECRETKEYBYTES);
    crypto_sign_keypair(kp.pub.data(), kp.priv.data());
    return kp;
}

KeyPair LibsodiumBackend::GenerateX25519KeyPair() {
    KeyPair kp;
    kp.pub.resize(crypto_scalarmult_BYTES);
    kp.priv.resize(crypto_scalarmult_SCALARBYTES);
    randombytes_buf(kp.priv.data(), kp.priv.size());
    crypto_scalarmult_base(kp.pub.data(), kp.priv.data());
    return kp;
}

// --------------------
// Sign / Verify
// --------------------
ByteVec LibsodiumBackend::SignEd25519(const ByteVec &privKey, const ByteVec &message) {
    ByteVec sig(crypto_sign_BYTES);
    if (crypto_sign_detached(sig.data(), nullptr, message.data(), message.size(), privKey.data()) != 0) {
        throw std::runtime_error("SignEd25519 failed");
    }
    return sig;
}

bool LibsodiumBackend::VerifyEd25519(const ByteVec &pubKey, const ByteVec &message, const ByteVec &signature) {
    if (signature.size() != crypto_sign_BYTES) return false;
    return crypto_sign_verify_detached(signature.data(), message.data(), message.size(), pubKey.data()) == 0;
}

// --------------------
// ECDH (X25519)
// --------------------
ByteVec LibsodiumBackend::EcdhX25519(const ByteVec &privKey, const ByteVec &peerPubKey) {
    if (privKey.size() != crypto_scalarmult_SCALARBYTES ||
        peerPubKey.size() != crypto_scalarmult_BYTES)
        return {};

    ByteVec shared(crypto_scalarmult_BYTES);
    if (crypto_scalarmult(shared.data(), privKey.data(), peerPubKey.data()) != 0) {
        return {};
    }
    return shared;
}

// --------------------
// HKDF-SHA256
// --------------------
ByteVec LibsodiumBackend::HkdfSha256(const ByteVec &ikm, const ByteVec &salt, const ByteVec &info, size_t outLen) {
    ByteVec out(outLen);
    if (crypto_kdf_derive_from_key(out.data(), outLen, 1, reinterpret_cast<const char*>(info.data()), ikm.data()) != 0) {
        throw std::runtime_error("HKDF failed");
    }
    return out;
}

// --------------------
// AEAD AES-256-GCM
// --------------------
bool LibsodiumBackend::AeadEncrypt(const ByteVec &key,
                                   const ByteVec &nonce,
                                   const ByteVec &ad,
                                   const ByteVec &plaintext,
                                   ByteVec &ciphertext,
                                   ByteVec &tag) {
    if (key.size() != crypto_aead_aes256gcm_KEYBYTES) return false;
    if (nonce.size() != crypto_aead_aes256gcm_NPUBBYTES) return false;

    ciphertext.resize(plaintext.size());
    tag.resize(crypto_aead_aes256gcm_ABYTES);

    unsigned long long clen;
    if (crypto_aead_aes256gcm_is_available() == 0) {
        std::cerr << "[LibsodiumBackend] AES-256-GCM not available on this CPU\n";
        return false;
    }

    if (crypto_aead_aes256gcm_encrypt(ciphertext.data(), &clen,
                                      plaintext.data(), plaintext.size(),
                                      ad.data(), ad.size(),
                                      nullptr,
                                      nonce.data(), key.data()) != 0) {
        return false;
    }
    ciphertext.resize(clen);
    return true;
}

bool LibsodiumBackend::AeadDecrypt(const ByteVec &key,
                                   const ByteVec &nonce,
                                   const ByteVec &ad,
                                   const ByteVec &ciphertext,
                                   const ByteVec &tag,
                                   ByteVec &plaintext) {
    if (key.size() != crypto_aead_aes256gcm_KEYBYTES) return false;
    if (nonce.size() != crypto_aead_aes256gcm_NPUBBYTES) return false;

    plaintext.resize(ciphertext.size());
    unsigned long long mlen;
    if (crypto_aead_aes256gcm_decrypt(plaintext.data(), &mlen, nullptr,
                                      ciphertext.data(), ciphertext.size(),
                                      ad.data(), ad.size(),
                                      nonce.data(), key.data()) != 0) {
        return false;
    }
    plaintext.resize(mlen);
    return true;
}
