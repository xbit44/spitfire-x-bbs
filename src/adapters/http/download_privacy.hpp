#pragma once
#include <curl/curl.h>
#include <cstdlib>

namespace sfx::adapters::http {
// SFX uses direct downloads. Do not acquire credentials or proxies from
// the URL or process environment when a host-provided curl is used.
inline bool private_download(CURL* handle) noexcept {
    if (!handle || curl_easy_setopt(handle, CURLOPT_DISALLOW_USERNAME_IN_URL, 1L) != CURLE_OK)
        return false;
#ifdef SFX_SYSTEM_CURL
    // The system build does not contain SFX's build-local key logging patch.
    const auto* log = std::getenv("SSLKEYLOGFILE");
    if (log && *log)
        return false;
    const auto proxy = curl_easy_setopt(handle, CURLOPT_PROXY, "");
    if (proxy != CURLE_OK && proxy != CURLE_UNKNOWN_OPTION && proxy != CURLE_NOT_BUILT_IN)
        return false;
#endif
    return true;
}
} // namespace sfx::adapters::http
