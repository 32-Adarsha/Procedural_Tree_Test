#include "Report.h"

#include "common/BenchCommon.h"

void writeCsvHeader(std::ostream &csv) {
  csv << "tier,iteration,variant,vertices,triangles,file_bytes,"
         "gen_ms_mean,gen_ms_std,gpu_upload_ms_mean,gpu_upload_ms_std,"
         "allocation_ms_mean,allocation_ms_std,"
         "cold_read_ms_mean,cold_read_ms_std,"
         "warm_read_ms_mean,warm_read_ms_std,"
         "nocache_read_ms_mean,nocache_read_ms_std,"
         "cold_total_load_ms_mean,warm_total_load_ms_mean,"
         "nocache_total_load_ms_mean,cold_verified\n";
}

void writeCsvRow(std::ostream &csv, const std::string &tier, int iteration,
                 int variant, const VariantResult &r) {
  // cold_verified stays empty when the mode did no cold reads.
  std::string coldVerified;
  if (r.coldChecks > 0)
    coldVerified = r.coldVerified ? "1" : "0";

  csv << tier << "," << iteration << "," << variant << "," << r.vertices
      << "," << r.triangles << "," << r.fileBytes << ","
      << r.gen.mean << "," << r.gen.stddev << ","
      << r.gpuUpload.mean << "," << r.gpuUpload.stddev << ","
      << r.alloc.mean << "," << r.alloc.stddev << ","
      << r.coldRead.mean << "," << r.coldRead.stddev << ","
      << r.warmRead.mean << "," << r.warmRead.stddev << ","
      << r.nocacheRead.mean << "," << r.nocacheRead.stddev << ","
      << r.coldTotal.mean << "," << r.warmTotal.mean << ","
      << r.nocacheTotal.mean << "," << coldVerified << "\n";
}

void TierSummary::add(const VariantResult &r) {
  ++count_;
  vertices_ += r.vertices;
  triangles_ += r.triangles;
  bytes_ += r.fileBytes;
  gen_.push_back(r.gen.mean);
  gpuUpload_.push_back(r.gpuUpload.mean);
  alloc_.push_back(r.alloc.mean);
  coldRead_.push_back(r.coldRead.mean);
  warmRead_.push_back(r.warmRead.mean);
  nocacheRead_.push_back(r.nocacheRead.mean);
  coldTotal_.push_back(r.coldTotal.mean);
  warmTotal_.push_back(r.warmTotal.mean);
  nocacheTotal_.push_back(r.nocacheTotal.mean);
}

namespace {

void printLine(std::ostream &out, const char *label, const Stats &s) {
  out << "  " << label << " : " << s.mean << " +/- " << s.stddev << " ms\n";
}

} // namespace

void TierSummary::print(std::ostream &out, const std::string &tier,
                        int iteration) const {
  out << "Tier [" << tier << ", iter=" << iteration
      << "] avg verts=" << static_cast<size_t>(vertices_ / count_)
      << " avg tris=" << static_cast<size_t>(triangles_ / count_)
      << " avg size=" << (bytes_ / count_ / 1024.0) << " KB\n";
  printLine(out, "Gen CPU     ", computeStats(gen_));
  printLine(out, "Alloc Only  ", computeStats(alloc_));
  printLine(out, "Read Cold   ", computeStats(coldRead_));
  printLine(out, "Read Warm   ", computeStats(warmRead_));
  printLine(out, "Read NoCache", computeStats(nocacheRead_));
  out << "  Total Load (Cold/Warm/NoCache): " << computeStats(coldTotal_).mean
      << " / " << computeStats(warmTotal_).mean << " / "
      << computeStats(nocacheTotal_).mean << " ms\n";
  printLine(out, "GPU Upload  ", computeStats(gpuUpload_));
  out << "\n";
}

void printColdCheck(std::ostream &out, int verified, int checked) {
  out << "Cold check: " << verified << "/" << checked
      << " variants started with <= " << kColdResidencyMax * 100
      << "% of the file in the page cache";
  if (verified == checked)
    out << "\n";
  else
    out << " -- cold/no-cache numbers are NOT cold; run `sudo purge` right "
           "before this mode\n";
}
