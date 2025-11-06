/* scenario_p2p_encrypted.cc
 *
 * Minimal peer-to-peer encrypted example — NS-3.46 compatible fixes.
 */

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/wifi-module.h"
#include "ns3/yans-wifi-helper.h"
#include "ns3/mobility-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"

#include "aodv_integration/aodv_helper_ext.h"
#include "energy/energy_helper.h"
#include "metrics/metrics_collector.h"
#include "crypto/backend_libsodium.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ScenarioP2PEncrypted");

static ByteVec PacketToVec(Ptr<Packet> p) {
    ByteVec v;
    v.resize(p->GetSize());
    p->CopyData(v.data(), v.size());
    return v;
}

static Ptr<Packet> VecToPacket(const ByteVec &v) {
    return Create<Packet>(v.data(), v.size());
}

int main(int argc, char* argv[]) {
    LogComponentEnable("ScenarioP2PEncrypted", LOG_LEVEL_INFO);

    uint32_t nNodes = 4; // node0: A (sender), node1: B (receiver), others: relays
    double simTime = 8.0;

    CommandLine cmd;
    cmd.AddValue("nNodes", "Number of nodes in MANET (>=2)", nNodes);
    cmd.AddValue("simTime", "Simulation time (s)", simTime);
    cmd.Parse(argc, argv);

    NodeContainer nodes;
    nodes.Create(nNodes);

    // Mobility: place nodes in a line so multi-hop may be needed
    MobilityHelper mobility;
    mobility.SetPositionAllocator("ns3::GridPositionAllocator",
                                  "MinX", DoubleValue(0.0),
                                  "MinY", DoubleValue(0.0),
                                  "DeltaX", DoubleValue(80.0),
                                  "DeltaY", DoubleValue(0.0),
                                  "GridWidth", UintegerValue(nNodes),
                                  "LayoutType", StringValue("RowFirst"));
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    // WiFi ad-hoc (ns-3.46 compatible)
    YansWifiPhyHelper phy; // use constructor, not Default()
    YansWifiChannelHelper ch = YansWifiChannelHelper::Default();
    phy.SetChannel(ch.Create());
    WifiHelper wifi;
    WifiMacHelper mac; // use constructor, not Default()
    mac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(phy, mac, nodes);

    // AODV + internet
    aodv_int::AodvHelperExt aodvExt;
    aodvExt.ConfigureAodv();
    InternetStackHelper internet = aodvExt.Install(nodes);

    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.2.0.0", "255.255.0.0");
    Ipv4InterfaceContainer ifaces = ipv4.Assign(devices);

    // Energy models
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        uav::EnergyHelper::Install(nodes.Get(i));
    }

    // Libsodium backend
    LibsodiumBackend libsodium;
    if (!libsodium.Init()) {
        NS_LOG_ERROR("libsodium init failed");
        return 1;
    }

    // Generate X25519 keypairs for node A (0) and node B (1)
    KeyPair aX = libsodium.GenerateX25519KeyPair();
    KeyPair bX = libsodium.GenerateX25519KeyPair();

    // Derive shared secrets and session keys
    ByteVec aShared = libsodium.EcdhX25519(aX.priv, bX.pub);
    ByteVec bShared = libsodium.EcdhX25519(bX.priv, aX.pub);
    if (aShared.empty() || bShared.empty() || aShared != bShared) {
        NS_LOG_ERROR("ECDH failed or shared secrets mismatch");
        return 1;
    }
    // Derive AES-256 (32 bytes) session key via HKDF-SHA256
    ByteVec salt; // empty salt
    ByteVec info(reinterpret_cast<const uint8_t*>("uav-session-v1"),
                 reinterpret_cast<const uint8_t*>("uav-session-v1") + strlen("uav-session-v1"));
    ByteVec sessionKey = libsodium.HkdfSha256(aShared, salt, info, 32);
    if (sessionKey.size() != 32) {
        NS_LOG_ERROR("HKDF failed to derive 32-byte key");
        return 1;
    }

    // Create UDP sockets on all nodes
    const uint16_t PORT = 45000;
    std::vector<Ptr<Socket>> socks(nodes.GetN());
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        socks[i] = Socket::CreateSocket(nodes.Get(i), UdpSocketFactory::GetTypeId());
        socks[i]->Bind(InetSocketAddress(Ipv4Address::GetAny(), PORT));
    }

    // Receiver (node 1) callback: attempt AEAD decrypt and log plaintext
    uint32_t receiver = 1;
    socks[receiver]->SetRecvCallback([&](Ptr<Socket> s) {
        Ptr<Packet> p;
        Address from;
        while ((p = s->RecvFrom(from))) {
            if (p->GetSize() == 0) continue;
            ByteVec blob = PacketToVec(p);
            if (blob.size() < 12) {
                NS_LOG_WARN("Received blob too small");
                continue;
            }
            ByteVec nonce(blob.begin(), blob.begin() + 12);
            ByteVec body(blob.begin() + 12, blob.end());

            ByteVec plaintext;
            bool ok = libsodium.AeadDecrypt(sessionKey, nonce, ByteVec(), body, ByteVec(), plaintext);
            if (!ok) {
                if (body.size() > 16) {
                    ByteVec ct(body.begin(), body.end() - 16);
                    ByteVec tag(body.end() - 16, body.end());
                    ok = libsodium.AeadDecrypt(sessionKey, nonce, ByteVec(), ct, tag, plaintext);
                }
            }
            if (ok) {
                std::string splt(plaintext.begin(), plaintext.end());
                NS_LOG_INFO("Node " << receiver << " decrypted payload: \"" << splt << "\"");
            } else {
                NS_LOG_WARN("Node " << receiver << ": Decryption failed");
            }
        }
    });

    // Sender (node 0) will encrypt and send to receiver via UDP (using receiver's IP)
    uint32_t sender = 0;
    Ipv4Address recvAddr = ifaces.GetAddress(receiver);
    NS_LOG_INFO("Receiver IP: " << recvAddr);

    Simulator::Schedule(Seconds(1.0), [=, &libsodium, &sessionKey]() {
        std::string msg = "Hello from node 0 (encrypted)";
        ByteVec plaintext(msg.begin(), msg.end());

        // Create nonce
        ByteVec nonce(12);
        randombytes_buf(nonce.data(), nonce.size());

        ByteVec ciphertext;
        ByteVec tag;
        bool encOk = libsodium.AeadEncrypt(sessionKey, nonce, ByteVec(), plaintext, ciphertext, tag);
        if (!encOk) {
            NS_LOG_ERROR("Encryption failed");
            return;
        }

        // Package: nonce || ciphertext || (optional tag)
        ByteVec packet;
        packet.insert(packet.end(), nonce.begin(), nonce.end());
        packet.insert(packet.end(), ciphertext.begin(), ciphertext.end());
        if (!tag.empty()) packet.insert(packet.end(), tag.begin(), tag.end());

        Ptr<Packet> p = VecToPacket(packet);
        InetSocketAddress dest = InetSocketAddress(recvAddr, PORT);
        socks[sender]->SendTo(p, 0, dest);
        NS_LOG_INFO("Node " << sender << " sent encrypted packet (" << packet.size() << " bytes) to " << recvAddr);
    });

    // Install FlowMonitor and MetricsCollector
    metrics::MetricsCollector collector;
    NodeContainer all = nodes;
    collector.Install(all);

    // Register energy sources — NOTE: use ns3::energy::BasicEnergySource
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        Ptr<Node> n = nodes.Get(i);
        Ptr<ns3::energy::BasicEnergySource> src = n->GetObject<ns3::energy::BasicEnergySource>();
        if (src) {
            collector.RegisterEnergySource(n, src);
        }
    }

    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    collector.Collect();
    collector.PrintSummary();
    uav::EnergyHelper::PrintSummary();

    Simulator::Destroy();
    return 0;
}
