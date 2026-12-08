#pragma once

#include "Options.h"
#include "common/Stats.h"
#include "core/TreeParams.h"

#include <cstddef>
#include <cstdint>
#include <string>

// All measurements for one tree, each as mean and standard deviation over
// the runs. Measurements the mode did not run stay {0, 0}.
struct VariantResult {
  size_t vertices = 0;
  size_t triangles = 0;
  uint64_t fileBytes = 0;

  Stats gen;       // generate on the CPU
  Stats gpuUpload; // create GPU buffers and upload (NaN without OpenGL)
  Stats alloc;     // allocate the mesh buffers
  Stats coldRead, warmRead, nocacheRead;    // reading only
  Stats coldTotal, warmTotal, nocacheTotal; // full load

  // How many cold/no-cache reads were checked against the page cache, and
  // whether every one of them really started cold.
  int coldChecks = 0;
  bool coldVerified = true;
};

// Makes sure the tree's file exists (writes it unless --skip-save), then
// runs the measurements of the chosen mode `options.runs` times.
// Returns false (after printing why) if a file cannot be written or read.
bool measureVariant(const TreeParams &params, const std::string &path,
                    const Options &options, bool hasGL, VariantResult &result);
