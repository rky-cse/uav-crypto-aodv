// auth_protocol.cc
#include "auth_protocol.h"

#include "ns3/log.h"        // <-- logging macros
#include <iostream>
#include <cstring>
#include <type_traits>

NS_LOG_COMPONENT_DEFINE("AuthProtocol");

namespace auth {

namespace {

/*
  Helper adapters that try multiple possible ICryptoBackend method names via C++20
  requires-expressions. Each adapter returns bool (success) except where the
  underlying API returns the value directly, in which case we capture it.

  The pattern for each operation:
    - Try bool-returning method with output parameter (preferred)
    - Try value-returning method (returns ByteVec)
    - Try alternate method names
    - If none match, return false / empty
*/

// Aliases for clarity
using ByteVec = ::ByteVec;
using ICrypto = ICryptoBackend;

// -------- Sign helpers --------
template <typename C>
concept sign_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &msg, ByteVec &out) {
    { c->Sign(priv, msg, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept sign_msg_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &msg, ByteVec &out) {
    { c->SignMessage(priv, msg, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept ed_sign_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &msg, ByteVec &out) {
    { c->EdSign(priv, msg, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept sign_returns_vec = requires(C* c, const ByteVec &priv, const ByteVec &msg) {
    { c->Sign(priv, msg) } -> std::convertible_to<ByteVec>;
};

template <typename C>
concept signmsg_returns_vec = requires(C* c, const ByteVec &priv, const ByteVec &msg) {
    { c->SignMessage(priv, msg) } -> std::convertible_to<ByteVec>;
};

template <typename C>
bool CryptoSignImpl(C* c, const ByteVec &priv, const ByteVec &msg, ByteVec &out, int) {
    if constexpr (sign_with_outparam<C>) {
        return c->Sign(priv, msg, out);
    } else if constexpr (sign_msg_with_outparam<C>) {
        return c->SignMessage(priv, msg, out);
    } else if constexpr (ed_sign_with_outparam<C>) {
        return c->EdSign(priv, msg, out);
    } else if constexpr (sign_returns_vec<C>) {
        out = c->Sign(priv, msg);
        return !out.empty();
    } else if constexpr (signmsg_returns_vec<C>) {
        out = c->SignMessage(priv, msg);
        return !out.empty();
    } else {
        return false;
    }
}

bool CryptoSign(ICrypto *backend, const ByteVec &priv, const ByteVec &msg, ByteVec &out) {
    if (!backend) return false;
    return CryptoSignImpl(backend, priv, msg, out, 0);
}

// -------- Verify helpers --------
template <typename C>
concept verify_with_outparam = requires(C* c, const ByteVec &pub, const ByteVec &msg, const ByteVec &sig) {
    { c->Verify(pub, msg, sig) } -> std::convertible_to<bool>;
};

template <typename C>
concept verify_signature = requires(C* c, const ByteVec &pub, const ByteVec &msg, const ByteVec &sig) {
    { c->VerifySignature(pub, msg, sig) } -> std::convertible_to<bool>;
};

template <typename C>
concept verify_returns_bool_alt = requires(C* c, const ByteVec &pub, const ByteVec &msg, const ByteVec &sig) {
    { c->EdVerify(pub, msg, sig) } -> std::convertible_to<bool>;
};

template <typename C>
bool CryptoVerifyImpl(C* c, const ByteVec &pub, const ByteVec &msg, const ByteVec &sig, int) {
    if constexpr (verify_with_outparam<C>) {
        return c->Verify(pub, msg, sig);
    } else if constexpr (verify_signature<C>) {
        return c->VerifySignature(pub, msg, sig);
    } else if constexpr (verify_returns_bool_alt<C>) {
        return c->EdVerify(pub, msg, sig);
    } else {
        return false;
    }
}

bool CryptoVerify(ICrypto *backend, const ByteVec &pub, const ByteVec &msg, const ByteVec &sig) {
    if (!backend) return false;
    return CryptoVerifyImpl(backend, pub, msg, sig, 0);
}

// -------- ECDH helpers --------
// Common forms: bool Ecdh(priv, peerPub, out) OR ByteVec Ecdh(priv, peerPub)
template <typename C>
concept ecdh_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &peer, ByteVec &out) {
    { c->Ecdh(priv, peer, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept x25519_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &peer, ByteVec &out) {
    { c->X25519(priv, peer, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept derive_shared_with_outparam = requires(C* c, const ByteVec &priv, const ByteVec &peer, ByteVec &out) {
    { c->DeriveSharedSecret(priv, peer, out) } -> std::convertible_to<bool>;
};

template <typename C>
concept ecdh_returns_vec = requires(C* c, const ByteVec &priv, const ByteVec &peer) {
    { c->Ecdh(priv, peer) } -> std::convertible_to<ByteVec>;
};

template <typename C>
concept x25519_returns_vec = requires(C* c, const ByteVec &priv, const ByteVec &peer) {
    { c->X25519(priv, peer) } -> std::convertible_to<ByteVec>;
};

template <typename C>
bool CryptoEcdhImpl(C* c, const ByteVec &priv, const ByteVec &peerPub, ByteVec &out, int) {
    if constexpr (ecdh_with_outparam<C>) {
        return c->Ecdh(priv, peerPub, out);
    } else if constexpr (x25519_with_outparam<C>) {
        return c->X25519(priv, peerPub, out);
    } else if constexpr (derive_shared_with_outparam<C>) {
        return c->DeriveSharedSecret(priv, peerPub, out);
    } else if constexpr (ecdh_returns_vec<C>) {
        out = c->Ecdh(priv, peerPub);
        return !out.empty();
    } else if constexpr (x25519_returns_vec<C>) {
        out = c->X25519(priv, peerPub);
        return !out.empty();
    } else {
        return false;
    }
}

bool CryptoEcdh(ICrypto *backend, const ByteVec &priv, const ByteVec &peerPub, ByteVec &out) {
    if (!backend) return false;
    return CryptoEcdhImpl(backend, priv, peerPub, out, 0);
}

// -------- HKDF helpers --------
// Variants: HkdfSha256(shared, info, out, len) OR Hkdf(shared, info, out, len)
template <typename C>
concept hkdf_sha256_with_outparam = requires(C* c, const ByteVec &ikm, const ByteVec &info, ByteVec &out, size_t len) {
    { c->HkdfSha256(ikm, info, out, len) } -> std::convertible_to<bool>;
};

template <typename C>
concept hkdf_with_outparam = requires(C* c, const ByteVec &ikm, const ByteVec &info, ByteVec &out, size_t len) {
    { c->Hkdf(ikm, info, out, len) } -> std::convertible_to<bool>;
};

template <typename C>
bool CryptoHkdfImpl(C* c, const ByteVec &ikm, const ByteVec &info, ByteVec &out, size_t len, int) {
    if constexpr (hkdf_sha256_with_outparam<C>) {
        return c->HkdfSha256(ikm, info, out, len);
    } else if constexpr (hkdf_with_outparam<C>) {
        return c->Hkdf(ikm, info, out, len);
    } else {
        return false;
    }
}

bool CryptoHkdf(ICrypto *backend, const ByteVec &ikm, const ByteVec &info, ByteVec &out, size_t len) {
    if (!backend) return false;
    return CryptoHkdfImpl(backend, ikm, info, out, len, 0);
}

} // anonymous namespace

/* ---------- AuthProtocol implementation (unchanged logic, swapped calls to helpers) ---------- */

AuthProtocol::AuthProtocol(ICryptoBackend *cryptoBackend, uint32_t localNodeId)
    : m_crypto(cryptoBackend), m_localNodeId(localNodeId) {}

AuthProtocol::~AuthProtocol() = default;

void AuthProtocol::SetSendCallback(SendCallback cb) {
    m_sendCb = std::move(cb);
}

bool AuthProtocol::SendAuthRequest(const ByteVec &localEdPubKey,
                                   const ByteVec &localEdPrivKey,
                                   const ByteVec &optionalCert) {
    if (!m_crypto || !m_sendCb) return false;

    AuthRequest req;
    req.nodeId = m_localNodeId;
    req.pubKey = localEdPubKey;
    req.extra = optionalCert;

    // Sign request: msg = nodeId || pubKey || extra
    ByteVec msg;
    msg.insert(msg.end(), reinterpret_cast<const uint8_t*>(&req.nodeId),
               reinterpret_cast<const uint8_t*>(&req.nodeId) + sizeof(req.nodeId));
    msg.insert(msg.end(), req.pubKey.begin(), req.pubKey.end());
    msg.insert(msg.end(), req.extra.begin(), req.extra.end());
    req.signature.clear();
    if (!CryptoSign(m_crypto, localEdPrivKey, msg, req.signature)) {
        NS_LOG_WARN("AuthProtocol::SendAuthRequest: signing failed");
        return false;
    }

    ByteVec blob = SerializeAuthRequest(req);
    m_sendCb(blob);
    return true;
}

bool AuthProtocol::SendAuthAck(uint32_t destNodeId,
                               const ByteVec &bsEdPrivKey,
                               const ByteVec &bsEdPubKey,
                               const ByteVec &optionalData) {
    if (!m_crypto || !m_sendCb) return false;

    AuthAck ack;
    ack.bsNodeId = m_localNodeId;
    ack.pubKey = bsEdPubKey;
    ack.extra = optionalData;

    // Sign ack
    ByteVec msg;
    msg.insert(msg.end(), reinterpret_cast<const uint8_t*>(&ack.bsNodeId),
               reinterpret_cast<const uint8_t*>(&ack.bsNodeId) + sizeof(ack.bsNodeId));
    msg.insert(msg.end(), ack.pubKey.begin(), ack.pubKey.end());
    msg.insert(msg.end(), ack.extra.begin(), ack.extra.end());
    ack.signature.clear();
    if (!CryptoSign(m_crypto, bsEdPrivKey, msg, ack.signature)) {
        NS_LOG_WARN("AuthProtocol::SendAuthAck: signing failed");
        return false;
    }

    ByteVec blob = SerializeAuthAck(ack);
    m_sendCb(blob);
    return true;
}

bool AuthProtocol::OnReceiveRawMessage(const ByteVec &payload) {
    if (payload.empty()) return false;
    uint8_t type = payload[0];

    if (type == static_cast<uint8_t>(MsgType::AUTH_REQ)) {
        AuthRequest req;
        if (!ParseAuthRequest(payload, req)) {
            if (onAuthFailure) onAuthFailure(payload);
            return true;
        }

        // Verify signature
        ByteVec msg;
        msg.insert(msg.end(), reinterpret_cast<const uint8_t*>(&req.nodeId),
                   reinterpret_cast<const uint8_t*>(&req.nodeId) + sizeof(req.nodeId));
        msg.insert(msg.end(), req.pubKey.begin(), req.pubKey.end());
        msg.insert(msg.end(), req.extra.begin(), req.extra.end());
        if (!CryptoVerify(m_crypto, req.pubKey, msg, req.signature)) {
            if (onAuthFailure) onAuthFailure(payload);
            return true;
        }

        if (onAuthRequestReceived) onAuthRequestReceived(req);
        return true;

    } else if (type == static_cast<uint8_t>(MsgType::AUTH_ACK)) {
        AuthAck ack;
        if (!ParseAuthAck(payload, ack)) {
            if (onAuthFailure) onAuthFailure(payload);
            return true;
        }

        // Verify ack
        ByteVec msg;
        msg.insert(msg.end(), reinterpret_cast<const uint8_t*>(&ack.bsNodeId),
                   reinterpret_cast<const uint8_t*>(&ack.bsNodeId) + sizeof(ack.bsNodeId));
        msg.insert(msg.end(), ack.pubKey.begin(), ack.pubKey.end());
        msg.insert(msg.end(), ack.extra.begin(), ack.extra.end());
        if (!CryptoVerify(m_crypto, ack.pubKey, msg, ack.signature)) {
            if (onAuthFailure) onAuthFailure(payload);
            return true;
        }

        if (onAuthAckReceived) onAuthAckReceived(ack);
        return true;
    }

    return false; // unknown type
}

ByteVec AuthProtocol::SignWithEdPriv(const ByteVec &privKey, const ByteVec &msg) {
    ByteVec sig;
    if (!m_crypto) return sig;
    if (!CryptoSign(m_crypto, privKey, msg, sig)) {
        // signing failed; return empty
        sig.clear();
    }
    return sig;
}

bool AuthProtocol::VerifyWithEdPub(const ByteVec &pubKey, const ByteVec &msg, const ByteVec &sig) {
    if (!m_crypto) return false;
    return CryptoVerify(m_crypto, pubKey, msg, sig);
}

ByteVec AuthProtocol::DeriveSessionKeyX25519(const ByteVec &privKey,
                                             const ByteVec &peerPubKey,
                                             const ByteVec &info,
                                             size_t keyLen) {
    if (!m_crypto) return {};
    ByteVec shared;
    if (!CryptoEcdh(m_crypto, privKey, peerPubKey, shared)) {
        NS_LOG_WARN("AuthProtocol::DeriveSessionKeyX25519: ECDH failed");
        return {};
    }
    ByteVec derived;
    if (!CryptoHkdf(m_crypto, shared, info, derived, keyLen)) {
        NS_LOG_WARN("AuthProtocol::DeriveSessionKeyX25519: HKDF failed");
        return {};
    }
    return derived;
}

/* ---------- Serialization Helpers (unchanged) ---------- */

ByteVec AuthProtocol::SerializeAuthRequest(const AuthRequest &req) {
    ByteVec blob;
    blob.push_back(static_cast<uint8_t>(MsgType::AUTH_REQ));

    auto append_u32 = [&](uint32_t val) {
        for (int i = 0; i < 4; ++i) blob.push_back((val >> (i * 8)) & 0xFF);
    };
    auto append_u16 = [&](uint16_t val) {
        blob.push_back(val & 0xFF);
        blob.push_back((val >> 8) & 0xFF);
    };

    append_u32(req.nodeId);
    append_u16(static_cast<uint16_t>(req.pubKey.size()));
    blob.insert(blob.end(), req.pubKey.begin(), req.pubKey.end());
    append_u16(static_cast<uint16_t>(req.signature.size()));
    blob.insert(blob.end(), req.signature.begin(), req.signature.end());
    blob.insert(blob.end(), req.extra.begin(), req.extra.end());
    return blob;
}

bool AuthProtocol::ParseAuthRequest(const ByteVec &blob, AuthRequest &out) {
    if (blob.size() < 1 + 4 + 2) return false;
    size_t pos = 1;
    out.nodeId = uint32_t(blob[pos]) | (uint32_t(blob[pos+1]) << 8) | (uint32_t(blob[pos+2]) << 16) | (uint32_t(blob[pos+3]) << 24);
    pos += 4;
    uint16_t publen = uint16_t(blob[pos]) | (uint16_t(blob[pos+1]) << 8); pos += 2;
    if (pos + publen + 2 > blob.size()) return false;
    out.pubKey.assign(blob.begin() + pos, blob.begin() + pos + publen);
    pos += publen;
    uint16_t siglen = uint16_t(blob[pos]) | (uint16_t(blob[pos+1]) << 8); pos += 2;
    if (pos + siglen > blob.size()) return false;
    out.signature.assign(blob.begin() + pos, blob.begin() + pos + siglen);
    pos += siglen;
    if (pos < blob.size()) out.extra.assign(blob.begin() + pos, blob.end());
    return true;
}

ByteVec AuthProtocol::SerializeAuthAck(const AuthAck &ack) {
    ByteVec blob;
    blob.push_back(static_cast<uint8_t>(MsgType::AUTH_ACK));

    auto append_u32 = [&](uint32_t val) {
        for (int i = 0; i < 4; ++i) blob.push_back((val >> (i * 8)) & 0xFF);
    };
    auto append_u16 = [&](uint16_t val) {
        blob.push_back(val & 0xFF);
        blob.push_back((val >> 8) & 0xFF);
    };

    append_u32(ack.bsNodeId);
    append_u16(static_cast<uint16_t>(ack.pubKey.size()));
    blob.insert(blob.end(), ack.pubKey.begin(), ack.pubKey.end());
    append_u16(static_cast<uint16_t>(ack.signature.size()));
    blob.insert(blob.end(), ack.signature.begin(), ack.signature.end());
    blob.insert(blob.end(), ack.extra.begin(), ack.extra.end());
    return blob;
}

bool AuthProtocol::ParseAuthAck(const ByteVec &blob, AuthAck &out) {
    if (blob.size() < 1 + 4 + 2) return false;
    size_t pos = 1;
    out.bsNodeId = uint32_t(blob[pos]) | (uint32_t(blob[pos+1]) << 8) | (uint32_t(blob[pos+2]) << 16) | (uint32_t(blob[pos+3]) << 24);
    pos += 4;
    uint16_t publen = uint16_t(blob[pos]) | (uint16_t(blob[pos+1]) << 8); pos += 2;
    if (pos + publen + 2 > blob.size()) return false;
    out.pubKey.assign(blob.begin() + pos, blob.begin() + pos + publen);
    pos += publen;
    uint16_t siglen = uint16_t(blob[pos]) | (uint16_t(blob[pos+1]) << 8); pos += 2;
    if (pos + siglen > blob.size()) return false;
    out.signature.assign(blob.begin() + pos, blob.begin() + pos + siglen);
    pos += siglen;
    if (pos < blob.size()) out.extra.assign(blob.begin() + pos, blob.end());
    return true;
}

} // namespace auth
