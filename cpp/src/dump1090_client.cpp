#include "dump1090_client.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

namespace d1090 {
namespace {

std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) {
    return {};
  }
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(),
                                    static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) {
    return {};
  }
  std::wstring w(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()),
                      w.data(), n);
  return w;
}

bool ReadBody(HINTERNET hRequest, std::string* out) {
  out->clear();
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
      return false;
    }
    if (avail == 0) {
      break;
    }
    std::vector<char> buf(static_cast<size_t>(avail));
    DWORD read = 0;
    if (!WinHttpReadData(hRequest, buf.data(),
                         static_cast<DWORD>(buf.size()), &read)) {
      return false;
    }
    out->append(buf.data(), read);
  }
  return true;
}

std::string JsonEscape(const std::string& s) {
  std::ostringstream o;
  for (unsigned char c : s) {
    if (c == '"') {
      o << "\\\"";
    } else if (c == '\\') {
      o << "\\\\";
    } else {
      o << static_cast<char>(c);
    }
  }
  return o.str();
}

std::string Rfc3339Utc(std::time_t t) {
  std::tm tm{};
  gmtime_s(&tm, &t);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec);
  return buf;
}

bool ParseUrl(const std::string& url, std::string* host, INTERNET_PORT* port,
              std::wstring* path, bool* https) {
  *https = true;
  *port = INTERNET_DEFAULT_HTTPS_PORT;
  std::string u = url;
  if (u.rfind("http://", 0) == 0) {
    *https = false;
    *port = INTERNET_DEFAULT_HTTP_PORT;
    u = u.substr(7);
  } else if (u.rfind("https://", 0) == 0) {
    u = u.substr(8);
  }
  const auto slash = u.find('/');
  std::string hostport = (slash == std::string::npos) ? u : u.substr(0, slash);
  std::string pth = (slash == std::string::npos) ? "/" : u.substr(slash);
  const auto colon = hostport.rfind(':');
  if (colon != std::string::npos) {
    *host = hostport.substr(0, colon);
    *port = static_cast<INTERNET_PORT>(std::atoi(hostport.c_str() + colon + 1));
  } else {
    *host = hostport;
  }
  *path = Utf8ToWide(pth);
  return !host->empty();
}

// Minimal aircraft.json walker: find objects with "hex" and lat/lon.
std::vector<Aircraft> ParseAircraftJson(const std::string& json) {
  std::vector<Aircraft> out;
  std::size_t pos = 0;
  while ((pos = json.find("\"hex\"", pos)) != std::string::npos) {
    Aircraft ac;
    const auto q1 = json.find('"', pos + 5);
    if (q1 == std::string::npos) {
      break;
    }
    const auto q2 = json.find('"', q1 + 1);
    if (q2 == std::string::npos) {
      break;
    }
    ac.hex = json.substr(q1 + 1, q2 - q1 - 1);
    for (char& c : ac.hex) {
      if (c >= 'A' && c <= 'Z') {
        c = static_cast<char>(c - 'A' + 'a');
      }
    }

    auto find_num = [&](const char* key, double* v) -> bool {
      const std::string pat = std::string("\"") + key + "\":";
      const auto p = json.find(pat, pos);
      if (p == std::string::npos || p > pos + 800) {
        return false;
      }
      std::size_t i = p + pat.size();
      while (i < json.size() && (json[i] == ' ' || json[i] == '\t')) {
        ++i;
      }
      if (json.compare(i, 4, "null") == 0) {
        return false;
      }
      char* end = nullptr;
      *v = std::strtod(json.c_str() + i, &end);
      return end != json.c_str() + i;
    };
    auto find_str = [&](const char* key, std::string* v) {
      const std::string pat = std::string("\"") + key + "\":\"";
      const auto p = json.find(pat, pos);
      if (p == std::string::npos || p > pos + 800) {
        return;
      }
      std::size_t i = p + pat.size();
      while (i < json.size() && json[i] != '"') {
        v->push_back(json[i++]);
      }
    };

    double lat = 0, lon = 0, alt = 0, track = 0, gs = 0;
    if (!find_num("lat", &lat) || !find_num("lon", &lon)) {
      pos = q2 + 1;
      continue;
    }
    ac.lat = lat;
    ac.lon = lon;
    if (find_num("alt_baro", &alt) || find_num("alt_geom", &alt)) {
      // dump1090 often reports feet
      ac.alt_m = alt * 0.3048;
    }
    find_num("track", &track);
    ac.track = track;
    if (find_num("gs", &gs)) {
      ac.gs_mps = gs * 0.514444;  // knots -> m/s (common)
    }
    find_str("flight", &ac.flight);
    while (!ac.flight.empty() && ac.flight.back() == ' ') {
      ac.flight.pop_back();
    }
    ac.valid = true;
    out.push_back(std::move(ac));
    pos = q2 + 1;
  }
  return out;
}

}  // namespace

std::vector<Aircraft> FetchAircraftJson(const std::string& url,
                                        std::string* error) {
  if (error) {
    error->clear();
  }
  std::string host;
  INTERNET_PORT port = 80;
  std::wstring path;
  bool https = false;
  if (!ParseUrl(url, &host, &port, &path, &https)) {
    if (error) {
      *error = "bad URL";
    }
    return {};
  }

  HINTERNET hSession =
      WinHttpOpen(L"anduril-dump1090-lattice-bridge/0.1",
                  WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                  WINHTTP_NO_PROXY_BYPASS, 0);
  if (!hSession) {
    if (error) {
      *error = "WinHttpOpen failed";
    }
    return {};
  }
  HINTERNET hConnect =
      WinHttpConnect(hSession, Utf8ToWide(host).c_str(), port, 0);
  if (!hConnect) {
    if (error) {
      *error = "WinHttpConnect failed";
    }
    WinHttpCloseHandle(hSession);
    return {};
  }
  DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
  HINTERNET hRequest =
      WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
                         WINHTTP_NO_REFERER, nullptr, flags);
  if (!hRequest) {
    if (error) {
      *error = "WinHttpOpenRequest failed";
    }
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return {};
  }
  if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                          WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(hRequest, nullptr)) {
    if (error) {
      *error = "dump1090 HTTP request failed";
    }
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return {};
  }
  DWORD status = 0;
  DWORD sz = sizeof(status);
  WinHttpQueryHeaders(hRequest,
                      WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz,
                      WINHTTP_NO_HEADER_INDEX);
  std::string body;
  ReadBody(hRequest, &body);
  WinHttpCloseHandle(hRequest);
  WinHttpCloseHandle(hConnect);
  WinHttpCloseHandle(hSession);
  if (status != 200) {
    if (error) {
      *error = "dump1090 HTTP " + std::to_string(status);
    }
    return {};
  }
  return ParseAircraftJson(body);
}

std::vector<Aircraft> MakeSim(int n) {
  if (n < 1) {
    n = 1;
  }
  if (n > 10) {
    n = 10;
  }
  const double t = static_cast<double>(std::time(nullptr));
  std::vector<Aircraft> out;
  for (int i = 0; i < n; ++i) {
    Aircraft ac;
    char hex[16];
    std::snprintf(hex, sizeof(hex), "adf%03d", i);
    ac.hex = hex;
    char fl[16];
    std::snprintf(fl, sizeof(fl), "D109%d", i + 1);
    ac.flight = fl;
    const double ang = t / 50.0 + i;
    ac.lat = 32.90 + 0.05 * std::cos(ang);
    ac.lon = -97.04 + 0.05 * std::sin(ang);
    ac.alt_m = 2500.0 + 100.0 * i;
    ac.track = std::fmod(ang * 57.3, 360.0);
    ac.gs_mps = 80.0;
    ac.valid = true;
    out.push_back(std::move(ac));
  }
  return out;
}

std::string ToLatticeEntityJson(const Aircraft& ac) {
  const std::time_t now = std::time(nullptr);
  const std::string created = Rfc3339Utc(now);
  const std::string expiry = Rfc3339Utc(now + 120);
  const std::string name = ac.flight.empty() ? ac.hex : ac.flight;
  const std::string entity_id = "polybolos-dump1090-" + ac.hex;
  char lat[64], lon[64], alt[64];
  std::snprintf(lat, sizeof(lat), "%.8f", ac.lat);
  std::snprintf(lon, sizeof(lon), "%.8f", ac.lon);
  std::snprintf(alt, sizeof(alt), "%.3f", ac.alt_m.value_or(0.0));

  std::ostringstream o;
  o << "{"
    << "\"entityId\":\"" << JsonEscape(entity_id) << "\","
    << "\"description\":\"dump1090/readsb ADS-B " << JsonEscape(name) << "\","
    << "\"isLive\":true,"
    << "\"createdTime\":\"" << created << "\","
    << "\"expiryTime\":\"" << expiry << "\","
    << "\"aliases\":{\"name\":\"" << JsonEscape(name) << "\"},"
    << "\"milView\":{"
    << "\"disposition\":\"DISPOSITION_UNKNOWN\","
    << "\"environment\":\"ENVIRONMENT_AIR\"},"
    << "\"location\":{\"position\":{"
    << "\"latitudeDegrees\":" << lat << ","
    << "\"longitudeDegrees\":" << lon << ","
    << "\"altitudeHaeMeters\":" << alt << "}},"
    << "\"ontology\":{"
    << "\"template\":\"TEMPLATE_TRACK\","
    << "\"platformType\":\"ADS-B AIRPLANE\"},"
    << "\"provenance\":{"
    << "\"dataType\":\"adsb\","
    << "\"integrationName\":\"polybolos-dump1090-lattice-bridge\","
    << "\"sourceUpdateTime\":\"" << created << "\"},"
    << "\"dataClassification\":{"
    << "\"default\":{\"level\":\"CLASSIFICATION_LEVELS_UNCLASSIFIED\"}}"
    << "}";
  return o.str();
}

}  // namespace d1090
