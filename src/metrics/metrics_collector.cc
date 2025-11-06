#include "metrics_collector.h"
#include "ns3/basic-energy-source.h"
#include "ns3/simulator.h"
#include "ns3/log.h"
#include "ns3/energy-module.h"

namespace metrics {

NS_LOG_COMPONENT_DEFINE("MetricsCollector");

MetricsCollector::MetricsCollector() {
    NS_LOG_INFO("MetricsCollector initialized");
}

MetricsCollector::~MetricsCollector() = default;

void MetricsCollector::Install(NodeContainer &nodes) {
    m_flowMonitor = m_flowHelper.InstallAll();
    for (auto it = nodes.Begin(); it != nodes.End(); ++it) {
        Ptr<Node> node = *it;
        // Optionally could attach energy sampling timer here
    }
}

void MetricsCollector::Collect() {
    if (!m_flowMonitor)
        return;

    m_flowMonitor->CheckForLostPackets();
    auto stats = m_flowMonitor->GetFlowStats();
    auto classifier = DynamicCast<Ipv4FlowClassifier>(m_flowHelper.GetClassifier());

    for (const auto &flow : stats) {
        const auto &st = flow.second;
        FlowStatsSummary s;
        s.txPackets = st.txPackets;
        s.rxPackets = st.rxPackets;
        s.txBytes = st.txBytes;
        s.rxBytes = st.rxBytes;
        s.delaySum = st.delaySum.GetSeconds();

        if (st.timeLastRxPacket.GetSeconds() > 0) {
            s.throughput = (st.rxBytes * 8.0) /
                           (st.timeLastRxPacket.GetSeconds() - st.timeFirstTxPacket.GetSeconds());
        }

        m_flowSummaries[flow.first] = s;
    }
}

std::map<uint32_t, FlowStatsSummary> MetricsCollector::GetFlowSummaries() const {
    return m_flowSummaries;
}

void MetricsCollector::RegisterEnergySource(Ptr<Node> node, Ptr<ns3::energy::BasicEnergySource> src) {
    if (node && src) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_energySources[node->GetId()] = src;
    }
}

void MetricsCollector::ObserveCryptoTiming(uint32_t nodeId, double ms) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto &t = m_cryptoTimings[nodeId];
    t.ops++;
    t.totalMs += ms;
    t.maxMs = std::max(t.maxMs, ms);
}

void MetricsCollector::DumpCsv(const std::string &outDir) const {
    WriteFlowCsv(outDir + "/flows.csv");
    WriteEnergyCsv(outDir + "/energy.csv");
    WriteCryptoCsv(outDir + "/crypto.csv");
}

void MetricsCollector::PrintSummary() const {
    NS_LOG_UNCOND("===== Metrics Summary =====");

    // Compute PDR, Throughput, Delay
    for (const auto &[id, s] : m_flowSummaries) {
        double pdr = (s.txPackets == 0) ? 0.0 : (double)s.rxPackets / s.txPackets;
        NS_LOG_UNCOND("Flow " << id << ": PDR=" << pdr
                              << " Throughput=" << s.throughput
                              << "bps DelaySum=" << s.delaySum);
    }

    for (const auto &[nid, eSrc] : m_energySources) {
        double rem = eSrc->GetRemainingEnergy();
        NS_LOG_UNCOND("Node " << nid << ": Remaining Energy=" << rem << " J");
    }

    for (const auto &[nid, c] : m_cryptoTimings) {
        NS_LOG_UNCOND("Node " << nid << ": Crypto ops=" << c.ops
                              << " total=" << c.totalMs
                              << "ms avg=" << (c.ops ? c.totalMs / c.ops : 0)
                              << "ms max=" << c.maxMs << "ms");
    }
}

void MetricsCollector::WriteFlowCsv(const std::string &path) const {
    std::ofstream f(path);
    f << "FlowId,TxPackets,RxPackets,TxBytes,RxBytes,DelaySum,Throughput\n";
    for (const auto &[id, s] : m_flowSummaries) {
        f << id << "," << s.txPackets << "," << s.rxPackets << ","
          << s.txBytes << "," << s.rxBytes << "," << s.delaySum << ","
          << s.throughput << "\n";
    }
}

void MetricsCollector::WriteEnergyCsv(const std::string &path) const {
    std::ofstream f(path);
    f << "NodeId,RemainingEnergy\n";
    for (const auto &[nid, src] : m_energySources) {
        f << nid << "," << src->GetRemainingEnergy() << "\n";
    }
}

void MetricsCollector::WriteCryptoCsv(const std::string &path) const {
    std::ofstream f(path);
    f << "NodeId,Ops,TotalMs,AvgMs,MaxMs\n";
    for (const auto &[nid, c] : m_cryptoTimings) {
        double avg = c.ops ? c.totalMs / c.ops : 0.0;
        f << nid << "," << c.ops << "," << c.totalMs << "," << avg << "," << c.maxMs << "\n";
    }
}

} // namespace metrics
