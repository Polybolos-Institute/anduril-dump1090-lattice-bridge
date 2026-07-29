#include "anduril_lattice_rest/client.hpp"
#include "dump1090_client.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

namespace {

const char* EnvOrEmpty(const char* key) {
  const char* v = std::getenv(key);
  return v ? v : "";
}

}  // namespace

int main(int argc, char** argv) {
  bool auth_only = false;
  bool sim = false;
  bool once = false;
  int max_tracks = 25;
  double poll_sec = 10.0;
  std::string aircraft_url =
      EnvOrEmpty("DUMP1090_AIRCRAFT_JSON");
  if (aircraft_url.empty()) {
    aircraft_url = "http://127.0.0.1:8080/data/aircraft.json";
  }

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--auth-only") {
      auth_only = true;
    } else if (a == "--sim") {
      sim = true;
    } else if (a == "--once") {
      once = true;
    } else if (a == "--url" && i + 1 < argc) {
      aircraft_url = argv[++i];
    } else if (a == "--poll" && i + 1 < argc) {
      poll_sec = std::atof(argv[++i]);
    } else if (a == "--max-tracks" && i + 1 < argc) {
      max_tracks = std::atoi(argv[++i]);
    } else if (a == "--help" || a == "-h") {
      std::cerr
          << "anduril_dump1090_lattice_bridge - dump1090/readsb -> Lattice\n"
          << "  --auth-only | --sim [--once] | --url URL [--once] [--poll SEC]\n"
          << "Default URL: http://127.0.0.1:8080/data/aircraft.json\n"
          << "Lattice env: LATTICE_ENDPOINT CLIENT_ID CLIENT_SECRET ENV_TOKEN\n"
          << "No dump1090 account needed - local receiver HTTP only.\n";
      return 0;
    }
  }

  anduril_lattice_rest::Client client;
  client.SetEndpoint(EnvOrEmpty("LATTICE_ENDPOINT"));
  client.SetCredentials(EnvOrEmpty("LATTICE_CLIENT_ID"),
                        EnvOrEmpty("LATTICE_CLIENT_SECRET"),
                        EnvOrEmpty("LATTICE_ENV_TOKEN"));
  const auto missing = client.MissingConfig();
  if (!missing.empty()) {
    std::cerr << "[d1090] missing env:";
    for (const auto& m : missing) {
      std::cerr << " " << m;
    }
    std::cerr << "\n";
    return 1;
  }

  if (auth_only) {
    if (!client.FetchToken()) {
      std::cerr << "[d1090] auth FAILED\n";
      return 1;
    }
    std::cerr << "[d1090] auth OK\n";
    return 0;
  }

  do {
    std::vector<d1090::Aircraft> acs;
    if (sim) {
      acs = d1090::MakeSim(max_tracks > 3 ? 3 : max_tracks);
    } else {
      std::string err;
      acs = d1090::FetchAircraftJson(aircraft_url, &err);
      if (!err.empty()) {
        std::cerr << "[d1090] " << err << "\n";
        if (once) {
          return 1;
        }
        std::this_thread::sleep_for(
            std::chrono::milliseconds(static_cast<int>(poll_sec * 1000)));
        continue;
      }
      if (static_cast<int>(acs.size()) > max_tracks) {
        acs.resize(static_cast<size_t>(max_tracks));
      }
    }

    int ok = 0;
    int fail = 0;
    for (const auto& ac : acs) {
      if (!ac.valid) {
        continue;
      }
      const std::string json = d1090::ToLatticeEntityJson(ac);
      const auto r = client.PutEntityJson(json);
      if (r.ok) {
        ++ok;
        std::cerr << "[d1090] HTTP " << r.status_code << " ok hex=" << ac.hex
                  << " flight=" << (ac.flight.empty() ? "-" : ac.flight)
                  << "\n";
      } else {
        ++fail;
        std::cerr << "[d1090] HTTP " << r.status_code << " FAIL "
                  << r.body.substr(0, 120) << "\n";
      }
    }
    std::cerr << "[d1090] cycle source=" << (sim ? "sim" : "dump1090")
              << " n=" << acs.size() << " ok=" << ok << " fail=" << fail
              << "\n";
    if (once) {
      return ok > 0 ? 0 : 1;
    }
    std::this_thread::sleep_for(
        std::chrono::milliseconds(static_cast<int>(poll_sec * 1000)));
  } while (true);
}
