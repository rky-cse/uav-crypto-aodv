#include "energy_helper.h"
#include "ns3/log.h"

#include "ns3/basic-energy-source-helper.h"
#include "ns3/energy-module.h"
#include "ns3/simple-device-energy-model.h"
#include "ns3/simulator.h"

#include <iostream>
#include <iomanip>
#include <algorithm>

NS_LOG_COMPONENT_DEFINE("EnergyHelper");

namespace uav {

std::mutex EnergyHelper::s_mutex;
std::map<uint32_t, EnergyHelper::EnergyStats> EnergyHelper::s_stats;

void EnergyHelper::Install(ns3::Ptr<ns3::Node> node,
                           double initialEnergyJ,
                           double txCurrentA,
                           double rxCurrentA,
                           double idleCurrentA) {
    NS_ASSERT(node != nullptr);
    uint32_t nodeId = node->GetId();
    NS_LOG_INFO("Installing energy model for Node " << nodeId);

    // Install BasicEnergySource using helper; helper returns EnergySourceContainer.
    ns3::BasicEnergySourceHelper sourceHelper;
    sourceHelper.Set("BasicEnergySourceInitialEnergyJ", ns3::DoubleValue(initialEnergyJ));
    ns3::energy::EnergySourceContainer esc = sourceHelper.Install(node);

    ns3::Ptr<ns3::energy::BasicEnergySource> basic_src = nullptr;

    if (esc.GetN() > 0) {
        // esc.Get(0) returns a Ptr<EnergySource>-like object; dynamic cast to concrete BasicEnergySource in ns3::energy
        ns3::Ptr<ns3::Object> obj = esc.Get(0);
        if (obj) {
            basic_src = ns3::DynamicCast<ns3::energy::BasicEnergySource>(obj);
            if (!basic_src) {
                // If that fails, it's unexpected on ns-3.46; try casting directly from esc.Get(0) as Ptr<Object>
                NS_LOG_DEBUG("EnergyHelper::Install: esc.Get(0) not castable to ns3::energy::BasicEnergySource");
            }
        }
    }

    // If not found in container, try to read aggregated BasicEnergySource on node directly
    if (!basic_src) {
        basic_src = node->GetObject<ns3::energy::BasicEnergySource>();
    }

    // Create and attach SimpleDeviceEnergyModel (ns3::energy)
    ns3::Ptr<ns3::energy::SimpleDeviceEnergyModel> device = ns3::CreateObject<ns3::energy::SimpleDeviceEnergyModel>();
    device->SetCurrentA(idleCurrentA);

    bool attached = false;
    if (basic_src) {
        device->SetEnergySource(basic_src);
        device->SetNode(node);
        basic_src->AppendDeviceEnergyModel(device);
        attached = true;
    } else {
        NS_LOG_WARN("EnergyHelper::Install: BasicEnergySource not found for node " << nodeId
                    << " — created device but not attached to a source.");
    }

    EnergyStats st;
    st.basicSource = basic_src;
    st.device = device;
    st.cpuEnergyJ = 0.0;

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_stats[nodeId] = st;
    }

    NS_LOG_INFO("Energy installed on node " << nodeId
                << " initialJ=" << initialEnergyJ
                << " idleCurrentA=" << idleCurrentA
                << (attached ? " (device attached)" : " (device NOT attached)"));
}

void EnergyHelper::ApplyTemporaryDeviceEnergyDrain(const EnergyStats &st, double joules) {
    if (joules <= 0.0) return;
    if (!st.device) {
        NS_LOG_WARN("ApplyTemporaryDeviceEnergyDrain: no SimpleDeviceEnergyModel attached.");
        return;
    }

    double duration = s_tempDrainSeconds;

    // Use an approximate voltage to compute current: I = E / (V * t)
    // BasicEnergySourceTypical nominal is often ~3.0 V for Li-ion cells. This is an approximation.
    double nominalV = 3.0;
    double requiredCurrentA = joules / (nominalV * duration);
    if (requiredCurrentA <= 0.0) return;

    double oldCurrent = st.device->GetCurrentA();
    double newCurrent = oldCurrent + requiredCurrentA;
    st.device->SetCurrentA(newCurrent);

    // Schedule restore of old current after duration
    ns3::Simulator::Schedule(ns3::Seconds(duration), [dev = st.device, old = oldCurrent]() {
        dev->SetCurrentA(old);
    });

    NS_LOG_INFO("ApplyTemporaryDeviceEnergyDrain: increased device current by " << requiredCurrentA
                << "A for " << duration << "s to consume ~" << joules << " J");
}

void EnergyHelper::RecordCpuEnergy(ns3::Ptr<ns3::Node> node, double joules, bool reflectInEnergyFramework) {
    if (!node || joules <= 0.0) return;
    uint32_t nodeId = node->GetId();

    EnergyStats stSnapshot;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_stats.find(nodeId);
        if (it != s_stats.end()) {
            it->second.cpuEnergyJ += joules;
            stSnapshot = it->second;
        } else {
            // create a minimal record so PrintSummary can show CPU energy later
            EnergyStats s;
            s.basicSource = node->GetObject<ns3::energy::BasicEnergySource>();
            s.device = nullptr;
            s.cpuEnergyJ = joules;
            s_stats[nodeId] = s;
            stSnapshot = s;
        }
    }

    if (reflectInEnergyFramework && stSnapshot.device) {
        ApplyTemporaryDeviceEnergyDrain(stSnapshot, joules);
    } else {
        NS_LOG_INFO("RecordCpuEnergy: recorded " << joules << " J for node " << nodeId
                    << (reflectInEnergyFramework ? " but no device attached to reflect it." : " (local bookkeeping)."));
    }
}

double EnergyHelper::GetRemainingEnergy(ns3::Ptr<ns3::Node> node) {
    if (!node) return 0.0;
    uint32_t nodeId = node->GetId();

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_stats.find(nodeId);
        if (it != s_stats.end() && it->second.basicSource) {
            return it->second.basicSource->GetRemainingEnergy();
        }
    }

    // fallback: try to get BasicEnergySource aggregated on node
    ns3::Ptr<ns3::energy::BasicEnergySource> maybe = node->GetObject<ns3::energy::BasicEnergySource>();
    if (maybe) return maybe->GetRemainingEnergy();

    return 0.0;
}

double EnergyHelper::GetTotalEnergyConsumed(ns3::Ptr<ns3::Node> node) {
    if (!node) return 0.0;
    uint32_t nodeId = node->GetId();

    double initial = 0.0;
    double remaining = 0.0;
    double cpu = 0.0;

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_stats.find(nodeId);
        if (it != s_stats.end()) {
            cpu = it->second.cpuEnergyJ;
            if (it->second.basicSource) {
                initial = it->second.basicSource->GetInitialEnergy();
                remaining = it->second.basicSource->GetRemainingEnergy();
            }
        }
    }

    // fallback: query node aggregated BasicEnergySource
    if (initial <= 0.0) {
        ns3::Ptr<ns3::energy::BasicEnergySource> maybe = node->GetObject<ns3::energy::BasicEnergySource>();
        if (maybe) {
            initial = maybe->GetInitialEnergy();
            remaining = maybe->GetRemainingEnergy();
        }
    }

    if (initial <= 0.0) return cpu; // can't compute consumed from source; return recorded CPU energy

    double consumed = (initial - remaining) + cpu;
    return consumed;
}

void EnergyHelper::PrintSummary() {
    std::lock_guard<std::mutex> lock(s_mutex);
    std::cout << "\n========== UAV Energy Summary ==========\n";
    std::cout << std::setw(10) << "NodeID"
              << std::setw(15) << "Remaining(J)"
              << std::setw(15) << "Consumed(J)"
              << std::setw(15) << "CPU(J)"
              << "\n";

    for (const auto &kv : s_stats) {
        uint32_t nodeId = kv.first;
        const EnergyStats &st = kv.second;
        double rem = 0.0;
        double init = 0.0;
        if (st.basicSource) {
            rem = st.basicSource->GetRemainingEnergy();
            init = st.basicSource->GetInitialEnergy();
        }
        double consumed = (init > 0.0) ? (init - rem + st.cpuEnergyJ) : st.cpuEnergyJ;

        std::cout << std::setw(10) << nodeId
                  << std::setw(15) << std::fixed << std::setprecision(3) << rem
                  << std::setw(15) << consumed
                  << std::setw(15) << st.cpuEnergyJ
                  << "\n";
    }
    std::cout << "========================================\n";
}

} // namespace uav
