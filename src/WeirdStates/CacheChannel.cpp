//========================================================================
// FILE:
//    CacheChannel.cpp
//
// DESCRIPTION:
//    Manage the cache residency side-channel.
//
// License: MIT
//========================================================================
#include "WeirdStates/CacheChannel.h"
#include "WeirdStates/CacheThresholds.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace WM {

static std::string cpuModel() {
  std::ifstream f("/proc/cpuinfo");
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("model name", 0) != 0) continue;
    auto v = line.find(':');
    if (v == std::string::npos) break;
    v = line.find_first_not_of(" \t", v + 1);
    return v == std::string::npos ? "" : line.substr(v);
  }
  return "unknown";
}

uint64_t loadCacheThreshold() {
  std::string cpu = cpuModel();
  for (const auto& t : cacheThresholds)
    if (t.cpu && cpu == t.cpu) return t.cycles;

  std::fprintf(stderr,
               "error: no cache threshold for CPU \"%s\" in CacheThresholds.h\n"
               "       run tools/calibrate.py on this machine, then rebuild\n",
               cpu.c_str());
  std::exit(1);
}

}
