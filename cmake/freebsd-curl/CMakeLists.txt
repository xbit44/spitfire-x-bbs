# Keep imported curl targets local so a failed probe can fall back safely.
find_package(CURL 7.87 QUIET COMPONENTS HTTPS)
if(CURL_FOUND)
    include(CheckCXXSourceRuns)
    include(CMakePushCheckState)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_LIBRARIES CURL::libcurl)
    unset(SFX_CURL_HTTPS_OK CACHE)
    check_cxx_source_runs([=[
        #include <curl/curl.h>
        #include <cstring>
        int main() {
            const auto* v=curl_version_info(CURLVERSION_NOW);
            if (!v || !v->ssl_version || std::strncmp(v->ssl_version,"OpenSSL/",8) ||
                !(v->features&CURL_VERSION_ASYNCHDNS) || !(v->features&CURL_VERSION_THREADSAFE)) return 1;
            auto* c=curl_easy_init();
            // A null CA blob is invalid even on supported versions.
            char sample[]="SFX feature probe";
            curl_blob b{sample,sizeof(sample)-1,CURL_BLOB_NOCOPY};
            if (!c || curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https") ||
                curl_easy_setopt(c,CURLOPT_CAINFO_BLOB,&b) ||
                curl_easy_setopt(c,CURLOPT_CERTINFO,1L)) return 1;
            curl_easy_cleanup(c); return 0;
        }
    ]=] SFX_CURL_HTTPS_OK)
    cmake_pop_check_state()
    if(SFX_CURL_HTTPS_OK)
        add_library(sfx_freebsd_curl INTERFACE)
        target_compile_definitions(sfx_freebsd_curl INTERFACE SFX_SYSTEM_CURL=1)
        target_link_libraries(sfx_freebsd_curl INTERFACE CURL::libcurl)
        set(SFX_USE_PORTS_CURL ON PARENT_SCOPE)
        message(STATUS "SFX: FreeBSD system curl ${CURL_VERSION_STRING} (HTTPS check passed)")
    endif()
endif()
