#pragma once
/**
 * aodv_helper_ext.h
 *
 * Small helper utilities to integrate AODV routing into ns-3 UAV nodes,
 * and to expose tracing hooks useful for the secure-auth simulation.
 *
 * This header is compatible with ns-3.46 APIs.
 */

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/aodv-module.h"

#include <functional>
#include <memory>

namespace aodv_int {

/**
 * AodvHelperExt
 *
 * Lightweight class to encapsulate AODV installation and tracing helpers.
 */
class AodvHelperExt {
public:
    using ForwardTraceCb = std::function<void(uint32_t nodeId, ns3::Ptr<ns3::Packet> packet)>;

    AodvHelperExt();
    ~AodvHelperExt();

    /** Configure AODV parameters before installation (optional). */
    void ConfigureAodv(const ns3::AodvHelper &helper = ns3::AodvHelper());

    /**
     * Install AODV (Internet stack with AODV routing) on a container of nodes.
     * Returns an InternetStackHelper used (for further customization).
     */
    ns3::InternetStackHelper Install(ns3::NodeContainer &nodes);

    /**
     * Connect a callback that will be invoked when nodes forward packets.
     * The class will connect to a set of NetDevice trace sources to detect forwarded packets.
     * The callback will be invoked with nodeId and a writable Ptr<Packet> copy.
     */
    void ConnectForwardTrace(ForwardTraceCb cb);

    /** Utility: attach a mobility model (e.g., RandomWalk2dMobilityModel) to nodes with given speed/area */
    static void AttachUavMobility(ns3::NodeContainer &nodes,
                                  double speedMin = 5.0,
                                  double speedMax = 15.0,
                                  double areaX = 500.0,
                                  double areaY = 500.0);

    /** Get underlying AODV helper (read-only) */
    const ns3::AodvHelper& GetAodvHelper() const;

private:
    ns3::AodvHelper m_aodvHelper;
    ns3::InternetStackHelper m_inetHelper;
    ForwardTraceCb m_forwardCb;

    // internal hook to connect per-node netdevice tx trace for forwarding detection
    void ConnectPerNodeForwardTrace(ns3::Ptr<ns3::Node> node);
};

} // namespace aodv_int
