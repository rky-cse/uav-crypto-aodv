#include "aodv_helper_ext.h"

namespace aodv_int {

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("AodvHelperExt");

// Helper object that holds nodeId + user callback and exposes a member function
// that matches the trace signature: void(Ptr<const Packet>).
// We aggregate an instance of this onto the node so lifetime is managed by the node.
class TraceBinder : public Object {
public:
    static TypeId GetTypeId() {
        static TypeId tid = TypeId("aodv_int::TraceBinder")
            .SetParent<Object>()
            .SetGroupName("Tutorial")
            .AddConstructor<TraceBinder>();
        return tid;
    }

    TraceBinder() = default;

    // initialize with node id and the user's callback (copied into a shared_ptr)
    void Init(uint32_t nodeId, std::shared_ptr<AodvHelperExt::ForwardTraceCb> cb) {
        m_nodeId = nodeId;
        m_cb = cb;
    }

    // trace handler — signature exactly what NetDevice trace sources provide
    void TraceHandler(Ptr<const Packet> pkt) {
        if (!m_cb || !(*m_cb)) return;
        // create a writable copy for the user's callback
        Ptr<Packet> copy = pkt->Copy();
        try {
            (*m_cb)(m_nodeId, copy);
        } catch (...) {
            NS_LOG_WARN("ForwardTraceCb threw an exception for node " << m_nodeId);
        }
    }

private:
    uint32_t m_nodeId{0};
    std::shared_ptr<AodvHelperExt::ForwardTraceCb> m_cb;
};

AodvHelperExt::AodvHelperExt() {
    // Default constructor
}

AodvHelperExt::~AodvHelperExt() = default;

void AodvHelperExt::ConfigureAodv(const AodvHelper &helper) {
    m_aodvHelper = helper;
}

InternetStackHelper AodvHelperExt::Install(NodeContainer &nodes) {
    m_inetHelper.SetRoutingHelper(m_aodvHelper);
    m_inetHelper.Install(nodes);
    return m_inetHelper;
}

void AodvHelperExt::ConnectForwardTrace(ForwardTraceCb cb) {
    m_forwardCb = cb;
    if (!cb) return;

    // create a shared_ptr copy once (we will copy per node into the TraceBinder)
    auto cbShared = std::make_shared<ForwardTraceCb>(m_forwardCb);

    // iterate existing nodes and attach per-node binder+trace
    for (NodeList::Iterator it = NodeList::Begin(); it != NodeList::End(); ++it) {
        Ptr<Node> node = *it;
        if (!node) continue;

        // create and aggregate binder object on the node so it lives as long as the node
        Ptr<TraceBinder> binder = CreateObject<TraceBinder>();
        binder->Init(node->GetId(), cbShared);
        node->AggregateObject(binder);

        // build the callback which will call TraceBinder::TraceHandler
        Callback<void, Ptr<const Packet>> traceCb = MakeCallback(&TraceBinder::TraceHandler, binder);

        // Connect to a few common trace source names to maximize device compatibility.
        // If a device doesn't provide the trace source, TraceConnectWithoutContext will simply not call us.
        for (uint32_t i = 0; i < node->GetNDevices(); ++i) {
            Ptr<NetDevice> dev = node->GetDevice(i);
            // PHY-level trace used by many WiFi models
            dev->TraceConnectWithoutContext("PhyTxBegin", traceCb);
            // MAC-level TX traces (device dependent)
            dev->TraceConnectWithoutContext("MacTx", traceCb);
            dev->TraceConnectWithoutContext("Tx", traceCb);
        }
    }
}

void AodvHelperExt::ConnectPerNodeForwardTrace(Ptr<Node> node) {
    // kept for API compatibility — this implementation uses ConnectForwardTrace which aggregates binders for all nodes.
    if (!node) return;
    // If needed, user can call ConnectForwardTrace() instead which covers all nodes,
    // or we can implement a per-node create+attach here similarly to ConnectForwardTrace body.
    // For simplicity just invoke ConnectForwardTrace to ensure consistent behavior.
    ConnectForwardTrace(m_forwardCb);
}

void AodvHelperExt::AttachUavMobility(NodeContainer &nodes,
                                      double speedMin,
                                      double speedMax,
                                      double areaX,
                                      double areaY) {
    MobilityHelper mobility;
    mobility.SetMobilityModel(
        "ns3::RandomWalk2dMobilityModel",
        "Bounds", RectangleValue(Rectangle(0, areaX, 0, areaY)),
        "Speed", StringValue("ns3::UniformRandomVariable[Min=" + std::to_string(speedMin) +
                             "|Max=" + std::to_string(speedMax) + "]")
    );

    mobility.Install(nodes);
}

const AodvHelper& AodvHelperExt::GetAodvHelper() const {
    return m_aodvHelper;
}

} // namespace aodv_int
