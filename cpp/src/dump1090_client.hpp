#pragma once

#include <optional>
#include <string>
#include <vector>

namespace d1090 {

struct Aircraft {
  std::string hex;
  std::string flight;
  double lat = 0;
  double lon = 0;
  std::optional<double> alt_m;
  double track = 0;
  double gs_mps = 0;
  bool valid = false;
};

/// Poll dump1090-fa / readsb style aircraft.json (HTTP).
std::vector<Aircraft> FetchAircraftJson(const std::string& url,
                                        std::string* error);

std::vector<Aircraft> MakeSim(int n = 3);

std::string ToLatticeEntityJson(const Aircraft& ac);

}  // namespace d1090
