/* scenario_auth_to_bs.cc
 *
 * Complete, ns-3.46-compatible scenario demonstrating UAVs authenticating
 * to a Base Station (BS). This file replaces the previous version and
 * includes the fixes discussed:
 *  - use YansWifiPhyHelper phy; (no Default())
 *  - use WifiMacHelper (not NqosWifiMacHelper)
 *  - avoid wifi.SetStandard(...) (not necessary here)
 *  - use ns3::energy::BasicEnergySource when querying node-aggregated energy sources
 *  - correct use of auth::AuthRequest (it's in namespace auth, not nested in AuthProtocol)
 *
 * Build with your existing CMake setup that links to ns-3.46.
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
#include "auth/auth_protocol.h"
#include "crypto/backend_libsodium.h"

#include <memory>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ScenarioAuthToBS");

// Small helpers to convert between ns-3 Packet and ByteVec (vector<uint8_t>)
static ByteVec PacketToVec(Ptr<Packet> p) {
    ByteVec v;
    v.resize(p->GetSize());
    p->CopyData(v.data(), v.size());
    return v;
}
static Ptr<Packet> VecToPacket(const ByteVec &v) {
    return Create<Packet>(v.data(), v.size());
}

int main(int argc, char *argv[]) {
    LogComponentEnable("ScenarioAuthToBS", LOG_LEVEL_INFO);

    uint32_t nNodes = 6;       // a few UAVs + 1 BS (node 0)
    double simTime = 12.0;

    CommandLine cmd;
    cmd.AddValue("nNodes", "Number of nodes in MANET (>=2)", nNodes);
    cmd.AddValue("simTime", "Simulation time (s)", simTime);
    cmd.Parse(argc, argv);

    // Create nodes
    NodeContainer nodes;
    nodes.Create(nNodes);

    // Mobility: simple grid positions
    MobilityHelper mobility;
    mobility.SetPositionAllocator("ns3::GridPositionAllocator",
                                  "MinX", DoubleValue(0.0),
                                  "MinY", DoubleValue(0.0),
                                  "DeltaX", DoubleValue(60.0),
                                  "DeltaY", DoubleValue(60.0),
                                  "GridWidth", UintegerValue(3),
                                  "LayoutType", StringValue("RowFirst"));
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    // WiFi ad-hoc (ns-3.46 compatible)
    YansWifiPhyHelper phy; // no Default() in ns-3.46
    YansWifiChannelHelper ch = YansWifiChannelHelper::Default();
    phy.SetChannel(ch.Create());
    WifiHelper wifi;
    WifiMacHelper mac;
    mac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(phy, mac, nodes);

    // AODV + Internet stack
    aodv_int::AodvHelperExt aodvExt;
    aodvExt.ConfigureAodv();
    InternetStackHelper internet = aodvExt.Install(nodes);

    // IPv4 addressing
    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.1.0.0", "255.255.0.0");
    Ipv4InterfaceContainer ifaces = ipv4.Assign(devices);

    // Install basic energy helpers on each node
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        uav::EnergyHelper::Install(nodes.Get(i));
    }

    // Metrics collector
    metrics::MetricsCollector collector;
    collector.Install(nodes);

    // Register energy sources with collector (use ns3::energy namespace)
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        Ptr<Node> n = nodes.Get(i);
        Ptr<ns3::energy::BasicEnergySource> src = n->GetObject<ns3::energy::BasicEnergySource>();
        if (src) {
            collector.RegisterEnergySource(n, src);
        }
    }

    // Initialize libsodium backend
    LibsodiumBackend libsodium;
    if (!libsodium.Init()) {
        NS_LOG_ERROR("libsodium init failed");
        return 1;
    }

    // Prepare AuthProtocol instances (one per node)
    std::vector<std::unique_ptr<auth::AuthProtocol>> auths;
    auths.reserve(nodes.GetN());
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        auths.emplace_back(std::make_unique<auth::AuthProtocol>(&libsodium, i));
    }

    // Create UDP sockets on nodes (each node binds to a unique recv port)
    const uint16_t BASE_PORT = 46000;
    std::vector<Ptr<Socket>> socks(nodes.GetN());
    for (uint32_t i = 0; i < nodes.GetN(); ++i) {
        socks[i] = Socket::CreateSocket(nodes.Get(i), UdpSocketFactory::GetTypeId());
        // Bind to a per-node port so replies can be targeted easily in demo
        socks[i]->Bind(InetSocketAddress(Ipv4Address::GetAny(), BASE_PORT + i));
    }

    // Persistent BS Ed25519 keypair (so BS uses same key for all ACKs)
    KeyPair bsEd = libsodium.GenerateEd25519KeyPair();

    // Setup BS (node 0) receive handler to forward bytes into BS AuthProtocol instance
    const uint32_t bsNode = 0;
    socks[bsNode]->SetRecvCallback([&](Ptr<Socket> s) {
        Ptr<Packet> p;
        Address from;
        while ((p = s->RecvFrom(from))) {
            ByteVec blob = PacketToVec(p);
            // Let BS AuthProtocol process this raw payload
            // auths[bsNode]->OnReceiveRawMessage will call onAuthRequestReceived/onAuthAckReceived/onAuthFailure as needed
            if (auths[bsNode]->OnReceiveRawMessage(blob)) {
                NS_LOG_INFO("BS processed an incoming auth-related message");
            } else {
                NS_LOG_WARN("BS received unknown payload");
            }
        }
    });

    // Each UAV (nodes 1..nNodes-1) will:
    //  - generate an Ed25519 keypair (ephemeral in this demo)
    //  - configure its AuthProtocol send-callback to send to BS via UDP
    //  - schedule a SendAuthRequest() event
    for (uint32_t i = 1; i < nodes.GetN(); ++i) {
        KeyPair ed = libsodium.GenerateEd25519KeyPair();

        // Set the send callback so AuthProtocol sends raw bytes over UDP to BS
        auths[i]->SetSendCallback([i, &socks, &ifaces, BASE_PORT](const ByteVec &payload) {
            Ptr<Packet> p = VecToPacket(payload);
            // Target BS (node 0)
            Ipv4Address bsAddr = ifaces.GetAddress(0);
            InetSocketAddress dest(bsAddr, BASE_PORT); // BS listens on BASE_PORT + bsNode (bsNode==0)
            socks[i]->SendTo(p, 0, dest);
            NS_LOG_INFO("Node " << i << " sent auth payload to BS at " << bsAddr);
        });

        // Each node also needs a receive handler to accept ACKs from BS and feed them to their AuthProtocol
        socks[i]->SetRecvCallback([i, &auths](Ptr<Socket> s) {
            Ptr<Packet> p;
            Address from;
            while ((p = s->RecvFrom(from))) {
                ByteVec blob = PacketToVec(p);
                if (auths[i]->OnReceiveRawMessage(blob)) {
                    NS_LOG_INFO("Node " << i << " processed an incoming auth message");
                } else {
                    NS_LOG_WARN("Node " << i << " received unknown payload");
                }
            }
        });

        // Schedule sending an auth request a little later (staggered)
        Simulator::Schedule(Seconds(1.0 + 0.2 * i), [&, i, ed]() {
            // Compose and send AUTH_REQ using this node's ed keypair
            bool ok = auths[i]->SendAuthRequest(ed.pub, ed.priv, ByteVec()); // optional cert empty
            if (ok) {
                NS_LOG_INFO("Node " << i << " issued SendAuthRequest()");
            } else {
                NS_LOG_WARN("Node " << i << " failed to issue SendAuthRequest()");
            }
        });
    }

    // Configure BS AuthProtocol handler: when BS receives a valid AuthRequest, it replies with AuthAck
    auths[bsNode]->onAuthRequestReceived = [&](const auth::AuthRequest &req) {
        NS_LOG_INFO("BS: AuthRequest from node " << req.nodeId << " verified, sending ACK");

        // Set BS send callback to send the ACK to requester node's UDP port
        auths[bsNode]->SetSendCallback([&, requester = req.nodeId](const ByteVec &payload) {
            Ptr<Packet> p = VecToPacket(payload);
            Ipv4Address dst = ifaces.GetAddress(requester);
            InetSocketAddress dest(dst, BASE_PORT + requester);
            socks[bsNode]->SendTo(p, 0, dest);
            NS_LOG_INFO("BS sent ACK to node " << requester << " at " << dst);
        });

        // Send the ACK signed by BS's persistent Ed key
        bool sent = auths[bsNode]->SendAuthAck(req.nodeId, bsEd.priv, bsEd.pub, ByteVec());
        if (!sent) {
            NS_LOG_WARN("BS failed to send AuthAck to node " << req.nodeId);
        }
    };

    // Optionally handle ACKs or failures on UAVs
    for (uint32_t i = 1; i < nodes.GetN(); ++i) {
        auths[i]->onAuthAckReceived = [i](const auth::AuthAck &ack) {
            NS_LOG_INFO("Node " << i << " received AuthAck from BS " << ack.bsNodeId);
        };
        auths[i]->onAuthFailure = [i](const ByteVec &b) {
            NS_LOG_WARN("Node " << i << " auth failure or malformed message");
        };
    }

    // Stop/Run
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    // Collect metrics & print summaries
    collector.Collect();
    collector.PrintSummary();
    uav::EnergyHelper::PrintSummary();

    Simulator::Destroy();
    return 0;
}
