#include "backend_openssl.h"
#include <iostream>

OpenSSLBackend::OpenSSLBackend() {
    OpenSSL_add_all_algorithms();
    ERR_load_crypto_strings();
}

OpenSSLBackend::~OpenSSLBackend() {
    EVP_cleanup();
    ERR_free_strings();
}

bool OpenSSLBackend::Init() {
    // OpenSSL initializes itself automatically in newer versions
    return true;
}

void OpenSSLBackend::PrintLastError(const std::string &msg) {
    unsigned long err = ERR_get_error();
    if (err) {
        char buf[256];
        ERR_error_string_n(err, buf, sizeof(buf));
        std::cerr << "[OpenSSLBackend] " << msg << ": " << buf << "\n";
    } else {
        std::cerr << "[OpenSSLBackend] " << msg << ": Unknown error\n";
    }
}

// --------------------
// Key Generation
// --------------------
KeyPair OpenSSLBackend::GenerateEd25519KeyPair() {
    KeyPair kp;
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr);
    if (!pctx) throw std::runtime_error("Failed to create Ed25519 context");

    EVP_PKEY *pkey = nullptr;
    if (EVP_PKEY_keygen_init(pctx) <= 0 || EVP_PKEY_keygen(pctx, &pkey) <= 0) {
        PrintLastError("Ed25519 keygen");
        EVP_PKEY_CTX_free(pctx);
        throw std::runtime_error("Ed25519 keygen failed");
    }

    size_t priv_len = 0, pub_len = 0;
    EVP_PKEY_get_raw_private_key(pkey, nullptr, &priv_len);
    EVP_PKEY_get_raw_public_key(pkey, nullptr, &pub_len);

    kp.priv.resize(priv_len);
    kp.pub.resize(pub_len);
    EVP_PKEY_get_raw_private_key(pkey, kp.priv.data(), &priv_len);
    EVP_PKEY_get_raw_public_key(pkey, kp.pub.data(), &pub_len);

    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(pctx);
    return kp;
}

KeyPair OpenSSLBackend::GenerateX25519KeyPair() {
    KeyPair kp;
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
    if (!pctx) throw std::runtime_error("Failed to create X25519 context");

    EVP_PKEY *pkey = nullptr;
    if (EVP_PKEY_keygen_init(pctx) <= 0 || EVP_PKEY_keygen(pctx, &pkey) <= 0) {
        PrintLastError("X25519 keygen");
        EVP_PKEY_CTX_free(pctx);
        throw std::runtime_error("X25519 keygen failed");
    }

    size_t priv_len = 0, pub_len = 0;
    EVP_PKEY_get_raw_private_key(pkey, nullptr, &priv_len);
    EVP_PKEY_get_raw_public_key(pkey, nullptr, &pub_len);

    kp.priv.resize(priv_len);
    kp.pub.resize(pub_len);
    EVP_PKEY_get_raw_private_key(pkey, kp.priv.data(), &priv_len);
    EVP_PKEY_get_raw_public_key(pkey, kp.pub.data(), &pub_len);

    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(pctx);
    return kp;
}

// --------------------
// Sign / Verify
// --------------------
ByteVec OpenSSLBackend::SignEd25519(const ByteVec &privKey, const ByteVec &message) {
    ByteVec sig(64);
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, privKey.data(), privKey.size());
    EVP_MD_CTX *mdctx = EVP_MD_CTX_new();

    if (!EVP_DigestSignInit(mdctx, nullptr, nullptr, nullptr, pkey)) {
        PrintLastError("Sign init");
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw std::runtime_error("SignEd25519 init failed");
    }

    size_t siglen = sig.size();
    if (!EVP_DigestSign(mdctx, sig.data(), &siglen, message.data(), message.size())) {
        PrintLastError("Sign");
        EVP_MD_CTX_free(mdctx);
        EVP_PKEY_free(pkey);
        throw std::runtime_error("SignEd25519 failed");
    }

    sig.resize(siglen);
    EVP_MD_CTX_free(mdctx);
    EVP_PKEY_free(pkey);
    return sig;
}

bool OpenSSLBackend::VerifyEd25519(const ByteVec &pubKey, const ByteVec &message, const ByteVec &signature) {
    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, pubKey.data(), pubKey.size());
    EVP_MD_CTX *mdctx = EVP_MD_CTX_new();

    bool ok = EVP_DigestVerifyInit(mdctx, nullptr, nullptr, nullptr, pkey)
           && EVP_DigestVerify(mdctx, signature.data(), signature.size(), message.data(), message.size()) == 1;

    EVP_MD_CTX_free(mdctx);
    EVP_PKEY_free(pkey);
    return ok;
}

// --------------------
// ECDH (X25519)
// --------------------
ByteVec OpenSSLBackend::EcdhX25519(const ByteVec &privKey, const ByteVec &peerPubKey) {
    ByteVec shared(32);
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, privKey.data(), privKey.size());
    EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, peerPubKey.data(), peerPubKey.size());

    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(pkey, nullptr);
    if (!ctx || EVP_PKEY_derive_init(ctx) <= 0 || EVP_PKEY_derive_set_peer(ctx, peer) <= 0) {
        PrintLastError("ECDH init");
        return {};
    }

    size_t len = shared.size();
    if (EVP_PKEY_derive(ctx, shared.data(), &len) <= 0) {
        PrintLastError("ECDH derive");
        shared.clear();
    }
    shared.resize(len);

    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(pkey);
    EVP_PKEY_free(peer);
    return shared;
}

// --------------------
// HKDF-SHA256
// --------------------
ByteVec OpenSSLBackend::HkdfSha256(const ByteVec &ikm, const ByteVec &salt, const ByteVec &info, size_t outLen) {
    ByteVec out(outLen);
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr);
    if (!pctx) throw std::runtime_error("HKDF context creation failed");

    if (EVP_PKEY_derive_init(pctx) <= 0 ||
        EVP_PKEY_CTX_set_hkdf_md(pctx, EVP_sha256()) <= 0 ||
        EVP_PKEY_CTX_set1_hkdf_salt(pctx, salt.data(), salt.size()) <= 0 ||
        EVP_PKEY_CTX_set1_hkdf_key(pctx, ikm.data(), ikm.size()) <= 0 ||
        EVP_PKEY_CTX_add1_hkdf_info(pctx, info.data(), info.size()) <= 0 ||
        EVP_PKEY_derive(pctx, out.data(), &outLen) <= 0) {
        PrintLastError("HKDF derive");
        EVP_PKEY_CTX_free(pctx);
        throw std::runtime_error("HKDF failed");
    }

    EVP_PKEY_CTX_free(pctx);
    return out;
}

// --------------------
// AES-256-GCM
// --------------------
bool OpenSSLBackend::AeadEncrypt(const ByteVec &key,
                                 const ByteVec &nonce,
                                 const ByteVec &ad,
                                 const ByteVec &plaintext,
                                 ByteVec &ciphertext,
                                 ByteVec &tag) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1) return false;
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, nonce.size(), nullptr);
    EVP_EncryptInit_ex(ctx, nullptr, nullptr, key.data(), nonce.data());

    int len;
    if (!ad.empty()) EVP_EncryptUpdate(ctx, nullptr, &len, ad.data(), ad.size());

    ciphertext.resize(plaintext.size());
    if (EVP_EncryptUpdate(ctx, ciphertext.data(), &len, plaintext.data(), plaintext.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    int ciphertext_len = len;

    if (EVP_EncryptFinal_ex(ctx, ciphertext.data() + len, &len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    ciphertext_len += len;
    ciphertext.resize(ciphertext_len);

    tag.resize(16);
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag.data());
    EVP_CIPHER_CTX_free(ctx);
    return true;
}

bool OpenSSLBackend::AeadDecrypt(const ByteVec &key,
                                 const ByteVec &nonce,
                                 const ByteVec &ad,
                                 const ByteVec &ciphertext,
                                 const ByteVec &tag,
                                 ByteVec &plaintext) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1) return false;
    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, nonce.size(), nullptr);
    EVP_DecryptInit_ex(ctx, nullptr, nullptr, key.data(), nonce.data());

    int len;
    if (!ad.empty()) EVP_DecryptUpdate(ctx, nullptr, &len, ad.data(), ad.size());

    plaintext.resize(ciphertext.size());
    if (EVP_DecryptUpdate(ctx, plaintext.data(), &len, ciphertext.data(), ciphertext.size()) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    int plaintext_len = len;

    EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, tag.size(), (void*)tag.data());
    int ret = EVP_DecryptFinal_ex(ctx, plaintext.data() + len, &len);
    EVP_CIPHER_CTX_free(ctx);

    if (ret <= 0) return false;
    plaintext_len += len;
    plaintext.resize(plaintext_len);
    return true;
}
