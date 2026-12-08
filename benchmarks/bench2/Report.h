#pragma once

#include "Configs.h"
#include "Simulation.h"
#include "common/Stats.h"

#include <ostream>
#include <vector>

// Mean and spread of the metrics over all runs of one configuration.
struct ConfigSummary {
  Stats wait, avgFrame, p95Frame, stalls, peakMem, requested;
};
ConfigSummary summarize(const std::vector<RunMetrics> &runs);

// One CSV row per configuration (columns are described in README.md).
// coldVerified is only written for cold configurations.
void writeCsvHeader(std::ostream &csv);
void writeCsvRow(std::ostream &csv, const BenchConfig &config,
                 const ConfigSummary &s, double budgetMB, bool coldVerified);

void printSummary(std::ostream &out, const BenchConfig &config,
                  const ConfigSummary &s);
