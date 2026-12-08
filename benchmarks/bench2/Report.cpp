#include "Report.h"

ConfigSummary summarize(const std::vector<RunMetrics> &runs) {
  std::vector<double> wait, avgFrame, p95Frame, stalls, peakMem, requested;
  for (const RunMetrics &m : runs) {
    wait.push_back(m.waitMs);
    avgFrame.push_back(m.avgFrameMs);
    p95Frame.push_back(m.p95FrameMs);
    stalls.push_back(m.stalls);
    peakMem.push_back(m.peakMemMB);
    requested.push_back(m.requestedMB);
  }
  return {computeStats(wait),    computeStats(avgFrame),
          computeStats(p95Frame), computeStats(stalls),
          computeStats(peakMem), computeStats(requested)};
}

void writeCsvHeader(std::ostream &csv) {
  csv << "cache_mode,movement,method,wait_ms_mean,wait_ms_std,"
         "avg_frame_ms_mean,avg_frame_ms_std,p95_frame_ms_mean,p95_frame_ms_std,"
         "stalls_gt33ms_mean,stalls_gt33ms_std,peak_mem_mb_mean,bytes_requested_mb_mean,"
         "budget_mb,cold_verified\n";
}

void writeCsvRow(std::ostream &csv, const BenchConfig &config,
                 const ConfigSummary &s, double budgetMB, bool coldVerified) {
  std::string verified;
  if (config.cold)
    verified = coldVerified ? "1" : "0";

  csv << config.cacheMode() << "," << config.movementName << ","
      << config.methodName << ","
      << s.wait.mean << "," << s.wait.stddev << ","
      << s.avgFrame.mean << "," << s.avgFrame.stddev << ","
      << s.p95Frame.mean << "," << s.p95Frame.stddev << ","
      << s.stalls.mean << "," << s.stalls.stddev << ","
      << s.peakMem.mean << "," << s.requested.mean << "," << budgetMB << ","
      << verified << "\n";
}

void printSummary(std::ostream &out, const BenchConfig &config,
                  const ConfigSummary &s) {
  out << "[" << config.cacheMode() << " | " << config.movementName << " | "
      << config.methodName << "]\n"
      << "  Wait Time    : " << s.wait.mean << " +/- " << s.wait.stddev << " ms\n"
      << "  Avg Frame    : " << s.avgFrame.mean << " +/- " << s.avgFrame.stddev << " ms\n"
      << "  P95 Frame    : " << s.p95Frame.mean << " +/- " << s.p95Frame.stddev << " ms\n"
      << "  Stalls >33ms : " << s.stalls.mean << " +/- " << s.stalls.stddev << "\n"
      << "  Peak Memory  : " << s.peakMem.mean
      << " MB (cache + prefetched) | Requested: " << s.requested.mean
      << " MB\n\n";
}
