#pragma once
/**
 * energy_helper.h
 *
 * Utilities to install simple energy models on ns-3 nodes and record
 * synthetic CPU / crypto energy consumption (ns-3.46 compatible).
 *
 * This version intentionally uses only the concrete documented ns-3.46
 * energy APIs:
 *   - ns3::EnergySourceContainer (helper return type)
 *   - ns3::energy::BasicEnergySource
 *   - ns3::energy::SimpleDeviceEnergyModel
 *
 * No use of a generic ns3::EnergySource type.
 */

#include "ns3/core-module.h"
#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simulator.h"
#include "ns3/energy-module.h"

#include <map>
#include <mutex>

namespace uav {

class EnergyHelper {
public:
    /** Install BasicEnergySource + SimpleDeviceEnergyModel on node. */
    static void Install(ns3::Ptr<ns3::Node> node,
                        double initialEnergyJ = 10000.0,
                        double txCurrentA = 0.38,
                        double rxCurrentA = 0.21,
                        double idleCurrentA = 0.05);

    /** Record CPU energy in joules. If reflectInEnergyFramework==true, attempt to have the attached
     *  SimpleDeviceEnergyModel draw equivalent energy so BasicEnergySource is updated.
     */
    static void RecordCpuEnergy(ns3::Ptr<ns3::Node> node, double joules, bool reflectInEnergyFramework = false);

    static double GetRemainingEnergy(ns3::Ptr<ns3::Node> node);
    static double GetTotalEnergyConsumed(ns3::Ptr<ns3::Node> node);
    static void PrintSummary();

private:
    struct EnergyStats {
        ns3::Ptr<ns3::energy::BasicEnergySource> basicSource;   // concrete BasicEnergySource (ns3::energy)
        ns3::Ptr<ns3::energy::SimpleDeviceEnergyModel> device;  // device energy model attached (ns3::energy)
        double cpuEnergyJ = 0.0;
    };

    // Temporarily increase device current for a short interval to consume `joules` via the energy framework.
    static void ApplyTemporaryDeviceEnergyDrain(const EnergyStats &st, double joules);

    static std::mutex s_mutex;
    static std::map<uint32_t, EnergyStats> s_stats;

    // duration used when converting joules into a temporary current draw (seconds)
    static constexpr double s_tempDrainSeconds = 0.1;
};

} // namespace uav
