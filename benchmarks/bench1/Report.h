#pragma once

#include "Measure.h"

#include <ostream>
#include <string>
#include <vector>

// One CSV row per tree (columns are described in README.md).
void writeCsvHeader(std::ostream &csv);
void writeCsvRow(std::ostream &csv, const std::string &tier, int iteration,
                 int variant, const VariantResult &r);

// Collects the results of one size tier and prints the console summary:
// the mean and spread of the per-tree means.
class TierSummary {
public:
  void add(const VariantResult &r);
  void print(std::ostream &out, const std::string &tier, int iteration) const;

private:
  int count_ = 0;
  double vertices_ = 0, triangles_ = 0, bytes_ = 0;
  std::vector<double> gen_, gpuUpload_, alloc_;
  std::vector<double> coldRead_, warmRead_, nocacheRead_;
  std::vector<double> coldTotal_, warmTotal_, nocacheTotal_;
};

// The "Cold check: ..." line that run_benchmarks.sh shows for every trial.
void printColdCheck(std::ostream &out, int verified, int checked);
