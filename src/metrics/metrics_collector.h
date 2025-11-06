#pragma once
/**
 * metrics_collector.h
 *
 * Collects and aggregates simulation metrics:
 *  - FlowMonitor stats (PDR, throughput, delay)
 *  - Energy consumption (via EnergyHelper or direct EnergySource pointers)
 *  - Crypto operation timings (user-provided probes)
 *
 * This component depends on ns-3 FlowMonitor and the Energy framework.
 *
 * Usage:
 *   MetricsCollector mc;
 *   mc.Install(nodes);                     // attaches FlowMonitor, energy samplers
 *   mc.ObserveCryptoTiming(nodeId, ms);    // called by crypto wrappers to report op duration
 *   mc.DumpCsv("outdir")                   // write aggregated CSVs at the end
 */

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/flow-monitor-helper.h"
#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/energy-module.h"

#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <fstream>

namespace metrics {

using namespace ns3;

struct FlowStatsSummary {
    uint64_t txPackets = 0;
    uint64_t rxPackets = 0;
    uint64_t txBytes = 0;
    uint64_t rxBytes = 0;
    double   delaySum = 0.0;   // seconds
    double   throughput = 0.0; // bps
};

struct CryptoTiming {
    // aggregated crypto timing per node (milliseconds)
    uint64_t ops = 0;
    double totalMs = 0.0;
    double maxMs = 0.0;
};

class MetricsCollector {
public:
    MetricsCollector();
    ~MetricsCollector();

    /** Install FlowMonitor on given nodes (and prepare energy sampling). */
    void Install(NodeContainer &nodes);

    /** Run collection and populate internal summaries (call at end of sim). */
    void Collect();

    /** Get aggregated flow stats (keyed by flowId). */
    std::map<uint32_t, FlowStatsSummary> GetFlowSummaries() const;

    /** Register a node-level energy source for querying (optional). */
    void RegisterEnergySource(Ptr<Node> node, Ptr<ns3::energy::BasicEnergySource> src);

    /** Record crypto operation timing (called from crypto wrapper). */
    void ObserveCryptoTiming(uint32_t nodeId, double ms);

    /** Dump CSVs and a human-readable summary to disk. */
    void DumpCsv(const std::string &outDir) const;

    /** Print a brief summary to stdout. */
    void PrintSummary() const;

private:
    FlowMonitorHelper m_flowHelper;
    Ptr<FlowMonitor> m_flowMonitor;

    // flowId -> aggregated summary
    std::map<uint32_t, FlowStatsSummary> m_flowSummaries;

    // nodeId -> energy source pointer
    std::map<uint32_t, Ptr<ns3::energy::BasicEnergySource>> m_energySources;

    // nodeId -> crypto timing aggregates
    std::map<uint32_t, CryptoTiming> m_cryptoTimings;

    mutable std::mutex m_mutex;

    // helper to write CSVs
    void WriteFlowCsv(const std::string &path) const;
    void WriteEnergyCsv(const std::string &path) const;
    void WriteCryptoCsv(const std::string &path) const;
};

} // namespace metrics
