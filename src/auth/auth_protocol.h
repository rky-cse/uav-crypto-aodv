#pragma once
/**
 * auth_protocol.h
 *
 * Lightweight authentication protocol helper for the UAV secure AODV project.
 *
 * Responsibilities:
 *  - Build and parse AUTH_REQ and AUTH_ACK messages (binary-friendly).
 *  - Use an ICryptoBackend instance to sign/verify and perform ECDH/HKDF as needed.
 *  - Expose a small callback-based API so the ns-3 scenario code can:
 *       * register how to send a raw payload onto the network
 *       * receive incoming raw payloads and pass them to the protocol
 *  - Keep the header dependency-free from ns-3 (use std types and ByteVec).
 *
 * Message formats (simple, compact binary):
 *  - AUTH_REQ:
 *     [1 byte msg_type=0x01] [4 byte node_id] [publen(2)] [pub bytes] [siglen(2)] [sig bytes] [optional payload...]
 *
 *  - AUTH_ACK:
 *     [1 byte msg_type=0x02] [4 byte bs_node_id] [publen(2)] [pub bytes] [siglen(2)] [sig bytes]
 *
 * This file only declares the class. Implementation is in auth_protocol.cc.
 */

#include "../crypto/ICryptoBackend.h"
#include <functional>
#include <cstdint>
#include <vector>
#include <string>
#include <memory>

using ByteVec = std::vector<uint8_t>;

namespace auth {

/** Message types */
enum class MsgType : uint8_t {
    AUTH_REQ = 0x01,
    AUTH_ACK = 0x02
};

/** Simple POD representing a parsed AUTH_REQ */
struct AuthRequest {
    uint32_t nodeId = 0;
    ByteVec pubKey;     // public key of requester (e.g., X25519 or Ed25519, as per protocol)
    ByteVec signature;  // signature over the request (Ed25519)
    ByteVec extra;      // optional extra authenticated data (e.g., cert)
};

/** Simple POD representing a parsed AUTH_ACK */
struct AuthAck {
    uint32_t bsNodeId = 0;
    ByteVec pubKey;     // BS public key (or session info)
    ByteVec signature;  // signature by BS over the ack
    ByteVec extra;
};


/**
 * AuthProtocol
 *
 * The AuthProtocol class encapsulates the logic to:
 *  - construct auth request/ack messages (signed)
 *  - parse and verify incoming messages
 *  - perform key derivation (ECDH -> HKDF) for session keys after successful auth
 *
 * Usage:
 *   - create with a pointer to an ICryptoBackend (must outlive AuthProtocol)
 *   - register a send callback (function taking ByteVec & payload) that the ns-3 code uses to actually send bytes
 *   - call SendAuthRequest(...) to produce and send an AUTH_REQ
 *   - on packet receive in ns-3, forward the raw payload to OnReceiveRawMessage()
 */
class AuthProtocol {
public:
    using SendCallback = std::function<void(const ByteVec &payload)>;

    AuthProtocol(ICryptoBackend *cryptoBackend, uint32_t localNodeId);
    ~AuthProtocol();

    /** Set the callback the protocol will call to send raw payloads into the network. */
    void SetSendCallback(SendCallback cb);

    /** Build and send an AUTH_REQ to the network (via SendCallback). */
    bool SendAuthRequest(const ByteVec &localEdPubKey,
                         const ByteVec &localEdPrivKey,
                         const ByteVec &optionalCert = ByteVec());

    /** Build and send an AUTH_ACK (used by BS) */
    bool SendAuthAck(uint32_t destNodeId,
                     const ByteVec &bsEdPrivKey,
                     const ByteVec &bsEdPubKey,
                     const ByteVec &optionalData = ByteVec());

    /**
     * Called by surrounding network code when a raw payload arrives that may be an auth message.
     * This will parse, verify signatures, and, on success, invoke the provided handlers.
     *
     * Returns true if message was recognized (auth msg) and processed (valid or invalid).
     */
    bool OnReceiveRawMessage(const ByteVec &payload);

    /** Handlers to be set by the user (ns-3 scenario) to react to auth events */
    std::function<void(const AuthRequest&)> onAuthRequestReceived; // invoked on a valid auth request (at BS)
    std::function<void(const AuthAck&)> onAuthAckReceived;         // invoked on a valid auth ack (at requester)
    std::function<void(const ByteVec&)> onAuthFailure;            // invoked on auth failure (bad signature, parse error)

    /**
     * After successful ECDH -> HKDF, derive a session key:
     *  - privKey: local X25519 private
     *  - peerPubKey: peer X25519 public
     *  - info: optional context (e.g., 'uav-session-v1')
     * Returns derived key bytes, or empty on failure.
     */
    ByteVec DeriveSessionKeyX25519(const ByteVec &privKey, const ByteVec &peerPubKey, const ByteVec &info, size_t keyLen = 32);

    /** Utility: simple serialization helpers (exposed for tests) */
    static ByteVec SerializeAuthRequest(const AuthRequest &req);
    static bool ParseAuthRequest(const ByteVec &blob, AuthRequest &out);

    static ByteVec SerializeAuthAck(const AuthAck &ack);
    static bool ParseAuthAck(const ByteVec &blob, AuthAck &out);

private:
    ICryptoBackend *m_crypto; // non-owning
    uint32_t m_localNodeId;
    SendCallback m_sendCb;

    // Internal helpers
    ByteVec SignWithEdPriv(const ByteVec &privKey, const ByteVec &msg);
    bool VerifyWithEdPub(const ByteVec &pubKey, const ByteVec &msg, const ByteVec &sig);
};

} // namespace auth
