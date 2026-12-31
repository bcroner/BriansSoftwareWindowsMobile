// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/http.hpp"
#include "core/version.hpp"

#include <cstdlib>
#include <curl/curl.h>

namespace bswm::core {

namespace {
struct Sink { std::string* out; size_t max; bool full{false}; };

size_t on_data(char* p, size_t s, size_t n, void* u) {
    auto* k = static_cast<Sink*>(u);
    if (k->out->size() + s * n > k->max) { k->full = true; return 0; }
    k->out->append(p, s * n);
    return s * n;
}
int on_progress(void* u, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* c = static_cast<const std::atomic<bool>*>(u);
    return c && c->load() ? 1 : 0;
}
} // namespace

void trust_custom_ca(void* c) { if (const char* f = std::getenv("SSL_CERT_FILE"); f && *f) curl_easy_setopt(static_cast<CURL*>(c), CURLOPT_CAINFO, f); }

const char* user_agent() { return "BriansWeb/" BSWM_VERSION " (BriansSoftwareWindowsMobile; +https://github.com/bcroner/BriansSoftwareWindowsMobile)"; }

HttpResponse http_get(const std::string& url, const std::atomic<bool>* cancel, size_t max_bytes) {
    HttpResponse r;
    r.url = url;
    CURL* c = curl_easy_init();
    if (!c) { r.error = "Could not start the network"; return r; }
    Sink sink{&r.body, max_bytes};
    char err[CURL_ERROR_SIZE] = "";
    trust_custom_ca(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_USERAGENT, user_agent());
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, (void*)cancel);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
    char* s = nullptr;
    if (curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &s) == CURLE_OK && s) r.url = s;
    s = nullptr;
    if (curl_easy_getinfo(c, CURLINFO_CONTENT_TYPE, &s) == CURLE_OK && s) r.type = s;
    r.ok = rc == CURLE_OK;
    if (sink.full) r.error = "This page is too large to open";
    else if (!r.ok) r.error = err[0] ? err : curl_easy_strerror(rc);
    curl_easy_cleanup(c);
    return r;
}

} // namespace bswm::core
