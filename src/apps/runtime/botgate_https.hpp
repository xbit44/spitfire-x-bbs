#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace sfx::apps::runtime::https {
inline constexpr char feed_url[]="https://raw.githubusercontent.com/borestad/blocklist-abuseipdb/refs/heads/main/abuseipdb-s100-30d.ipv4";
inline constexpr char bundle_hash[]="e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12";
inline constexpr char bundle_date[]="2026-12-03";
struct Result {
    std::optional<std::string> bytes;
    std::string error;
    long certificate_result{};
    long http_status{};
    int transport_result{};
    std::string certificate_summary;
};
struct RequestLimits {
    std::size_t maximum_bytes{16u*1024u*1024u};
    long timeout_ms{30000};
    const char* user_agent{};
};
// Runtime passes only feed_url. URL/CA overrides are not configurable or IPC
// inputs; the diagnostic harness uses them for local certificate fixtures.
// The call is synchronous. On FreeBSD progress runs on its download thread.
Result get(const char* url,const std::atomic<bool>& stop,
    const std::function<void(std::uint64_t)>& progress,
    const std::string* fixture_ca=nullptr,RequestLimits limits={});
std::string implementation();
}
