# E2: curl network stack under WPE, GLib still on

ZFS clone: `NextBSD/wave-curl` at /build/wave/curl (from NextBSD/build@wave-base).
Chroot helpers: /build/wave/wmount.sh NAME, /build/wave/win.sh NAME "cmd" (shares the main ccache via nullfs).
WebKit branch in the clone: `wave-curl` (src/WebKit, base ed099f18f9 = pin c0c58400b7 + libav).
Preset: targets/freebsd15-amd64-curl = freebsd15-amd64-nogst + `-DUSE_CURL=ON`
(RUNTIME_RELEASES=file:///build/runtime-rel, the phase-6 no-GStreamer runtime).

## libcurl
The engine is cross-built for FreeBSD against webkit-runtime, so Debian's libcurl
(Linux) cannot link. Built a runtime recipe instead (recipes/curl.env, = G3.1):
curl 8.24.0 (2026-12-09), static, CMake, OpenSSL 3.5.0, nghttp2 1.71.0,
libpsl 0.23.3, brotli, zstd, zlib, threaded resolver, no CA bundle built in.
features: alt-svc AsynchDNS brotli HSTS HTTP2 HTTPS-proxy IPv6 Largefile libz PSL SSL
threadsafe UnixSockets zstd. Built in ~1 min with `scripts/build-recipe.sh freebsd15-amd64 curl`;
copied into the engine toolchain's sysroot/opt/webkit-runtime. fetch-runtime's
--exclude-libs glob picks libcurl.a up automatically (hidden). G3.1 holds as sized (S, ~30 lines: 15).

## CMake wiring (first pass, before any compile)
- PlatformUse.h: USE_SOUP guarded with !defined(USE_SOUP) (G0.1 hunk).
- OptionsWPE.cmake: new USE_CURL option; finds CURL 7.87+ and LibPSL; SET_AND_EXPOSE_TO_BUILD(USE_SOUP FALSE).
  libsoup is still found and linked as a types library for the GObject API.
- WebCore/PlatformWPE.cmake: include(platform/Curl.cmake) + new platform/network/unix/CurlSSLHandleUnix.cpp (C6) instead of Soup.cmake.
- WebKit: 14 soup-network entries moved from SourcesWPE.txt to SourcesWPESoup.txt (listed only without curl);
  include(Platform/Curl.cmake) minus NetworkCacheData/IOChannelCurl (GLib cache files stay, as curlfirst.md predicted);
  new UIProcess/curl/WebProcessPoolCurl.cpp (C7); serialization .in soup->curl; forwarding headers --platform curl.
- Configure: passed first time (CURL found through its CURLConfig.cmake, 8.24.0).

## Build log
Round 1 (`ninja -k 0`, 11,268 edges; cold except third-party, the toolchain path differs from the
nogst preset so ccache missed most): all of JavaScriptCore and all of WebCore except 2 units compiled.
Errors (every one, round 1):
1. `WebCore/platform/network/curl/OpenSSLHelper.cpp:219` and `:308`: use of undeclared identifier 'toString'.
   `toString(const ASN1_STRING*)` sits inside `#if OS(WINDOWS)` (line 187-199) but is used unconditionally:
   an upstream bug at this pin (PlayStation would hit it too). Fix: drop the guard (2 lines).
2. `WebCore/loader/soup/ResourceLoaderSoup.cpp:76`: out-of-line definition of 'loadGResource' does not match.
   = curlfirst C3, exactly as predicted. Fix: retag USE(SOUP) -> USE(GLIB) at ResourceLoader.h:239,
   ResourceLoader.cpp:263, CachedResource.cpp:425, WebProcess/Network/WebLoaderStrategy.cpp:270 (4 lines).
3. Link of bin/jsc: duplicate symbol `WTF::URL::hostIsIPAddress(StringView)` in URL.cpp and glib/URLGLib.cpp.
   URL.cpp:1253 is `#if !PLATFORM(COCOA) && !USE(SOUP)`, really meaning GLib. Not in curlfirst's list (new C11).
   Fix: retag to !USE(GLIB) (1 line).
WebKit (UIProcess/NetworkProcess/...) did not start compiling in round 1: its edges wait for WebCore.
Pre-emptively added (before WebKit compiled): Shared/API/glib/WebKitSoupTypesCurl.h (SoupMessageHeaders <->
HTTPHeaderMap, SoupCookie <-> WebCore::Cookie, lifted from WebCore soup files, ~90 lines) and used it in
WebKitURIRequest.cpp / WebKitURIResponse.cpp.

Round 2 (WebKit compiles):
4. `WebKit/NetworkProcess/cache/NetworkCacheData.h:110` duplicate member `m_buffer` (GLib and curl
   branches both active) = curlfirst C1. Fix: `#elif USE(CURL)` (1 line).
5. NetworkCacheFileSystem.cpp:48/71 USE(SOUP) guards around GLib file calls = C4. Retag to USE(GLIB) (2 lines).
6. WebErrors.h:58, APIError.h:84, APIError.cpp:71 = C5 retags to USE(GLIB) (3 lines).
7. API/glib (the GObject layer, 17 files): every libsoup type crossing into WebCore failed
   (SoupMessageHeaders, SoupCookie, GTlsCertificate/flags from soup paths, proxy settings, cookie
   persistent storage, TLS errors signal, client certificate credentials, PrefetchDNS, ignore-TLS,
   memory pressure). The helper functions first sat in namespace WebKit and failed to resolve from
   the C files; moved to global static inlines. Fixed with `#if USE(SOUP) ... #else ... #endif`
   blocks plus the helper header (now ~170 lines: headers, cookies, proxy, PEM chain <-> GTlsCertificate,
   X509 error -> GTlsCertificateFlags).
Round 3:
8. CurlProxySettings constructor takes `String&&` (const String passed): local + WTF::move.
9. `createBodyStream` (URISchemeRequest body) is soup-only: replaced with a GMemoryInputStream of the flattened FormData.
Round 4 (link):
10. undefined `NetworkStorageSession::start/stopListeningForCookieChangeNotifications` (HAVE(COOKIE_CHANGE_LISTENER_API)
    is on for GLib in PlatformHave.h:590 but only Soup implements it) = C2. Stubbed in NetworkStorageSessionCurl.cpp
    (14 lines). Proper fix: gate the HAVE on USE(SOUP) (full rebuild, deferred). See the cookie bug below:
    the WebProcess cookie cache must also be off when the listener is not real.

It linked after round 4. check-sdk: all passed.

### Error totals
| where | sites | lines | curlfirst |
|---|---|---|---|
| shared non-API code | 8 sites (OpenSSLHelper, C3 x4, C11, C1, C4 x2, C5 x3, C2) | ~40 | predicted except OpenSSLHelper (upstream bug) and C11 |
| new files | CurlSSLHandleUnix.cpp, WebProcessPoolCurl.cpp | 47 + 25 | C6, C7 predicted |
| API/glib shims | 17 files + helper header | ~400 | predicted (G3.4) |
| cmake | OptionsWPE, 2 PlatformWPE, SourcesWPESoup.txt | ~60 | predicted |
Patch: `e2-webkit-curl.patch` (35 files, +542/-32).

### Packaging finding (new)
The first staged SDK failed to start: `Shared object "libbrotlidec.so.1" not found`. curl's CMake
package (CURLConfig) resolves brotli/zstd/nghttp2/psl by name and the linker found the sysroot's
/usr/local/lib .so files before the runtime's .a. libWPEWebKit then NEEDED libbrotlidec/
libbrotlicommon/libzstd. Fix in engine scripts/fetch-runtime.sh: symlink the runtime's
libbrotlidec/libbrotlicommon/libzstd/libnghttp2/libpsl .a into the static-libs dir
(`e2-engine-fetch-runtime.patch`). NEEDED went 26 -> 23; no curl symbol is exported. Belongs in G3.1.

## Tests (headless, WEBKIT_LIBAV_AUDIO_OUTPUT=null, WKMEDIA_MOCK=1)
SDK: /build/wave/sdk-freebsd15-amd64-curl. Probe: net-probe.c. Local server: netserver.py (127.0.0.1:8765 http, :8766 ws).
Comparison runs use the same probe against the soup SDK (/build/sdk).

| test | curl build | soup build |
|---|---|---|
| https public (example.com) | PASS, TLS info: certificate + flags 0 via the PEM bridge | PASS |
| local http | PASS | PASS |
| redirect 302 (fetch) + 301 navigation | PASS | PASS |
| gzip body | PASS | PASS |
| HTTP/2 (nextHopProtocol on example.com) | PASS h2 | PASS h2 |
| WebSocket local ws:// echo | PASS | PASS |
| WebSocket public wss://echo.websocket.org | PASS | PASS |
| HTTP Basic auth (authenticate signal, scheme 2) | PASS | PASS |
| request headers (UA, Accept-Language, Sec-Fetch-*) | FAIL before bug-1 fix; PASS after rebuild | PASS |
| cookies set + read back after reload (HttpOnly kept from JS) | PASS after bug-1 fix, but only with a cookie jar path (CURL_COOKIE_JAR_PATH) or an ephemeral session; default persistent session stores nothing (gap below) | PASS |
| persistent cookie survives a new process (Max-Age), session cookies dropped | PASS (with jar path) | PASS |
| TLS error page expired/self-signed/wrong.host | FAIL: no load-failed-with-tls-errors; a server-trust *challenge* (authenticate scheme 8) or a silent hang until the time limit | PASS (flags 0x8 / 0x2) |
| proceed anyway (trust) | 1 of 3: self-signed loaded (flags 0x1, every subresource re-challenges); expired + wrong.host timed out (CURLE 28) after the restart | PASS (ignore-TLS policy) |
| 19 media tests (run-tests.sh copy) | 19/19 PASS (before and after the fix rebuild) | 19/19 (baseline) |
| JS result types | `typeof document.cookie`, JSON of nav entry: "Unsupported result type" in some runs; plain strings fine | fine |

### Bug 1 (found, fixed, verified after rebuild): only the first request header is sent
`CurlHandle::appendRequestHeader` (WebCore/platform/network/curl/CurlContext.cpp:460) sets
CURLOPT_HTTPHEADER once, on the first append, then keeps `curl_slist_append`-ing to the same list.
Proved with a 15-line C program against the same libcurl 8.24.0: entries appended after the setopt
are not sent unless the option is set again. So curl sent only `Accept` (no User-Agent, Cookie,
Accept-Language, Sec-Fetch-*, Origin, Range!). Cookies were stored (sqlite jar has srv/hsrv/keep)
but never sent back. Fix: set the option after every append (`fix_slist.py`, 4 lines). Likely an
upstream bug with newer libcurl; WebKit's own PlayStation/Windows curl may be older.
Bug 1b: WebCookieCache::isSupported() is true whenever HAVE(COOKIE_CHANGE_LISTENER_API), but the curl
listener is a stub (C2), so document.cookie would read a stale cache. Fixed: also require COCOA or SOUP.

### Gaps and their size (curl build)
| gap | state | size |
|---|---|---|
| request headers (bug 1) | fixed + verified | done (4 lines), `e2-webkit-curl-fixes.patch`, repro `curl-slist-repro.c` |
| TLS error -> load-failed-with-tls-errors + error page | missing; curl reports a ServerTrust challenge, the GObject layer has no mapping, unanswered = hang | M, 1-2 days (map challenge -> signal in WebKitWebView/NavigationClient, cancel with the TLS error) |
| per-session ignore-TLS policy | no-op | S-M, 1 day (CurlSSLHandle::setIgnoreSSLErrors is global; needs per-session) |
| allow certificate for host (allowSpecificHTTPSCertificateForHost) | notImplemented in NetworkProcessCurl.cpp:45 | M, 1-2 days (host -> cert-digest table checked in CurlSSLVerifier) |
| proceed-anyway restart (CURLE 28 timeouts) | flaky | needs a look, 1 day |
| HSTS | none: no CURLOPT_HSTS use in WebKit curl code; libcurl has HSTS built in | S, 0.5-1 day (CURLOPT_HSTS file per session + clear on website-data removal) |
| cookie persistence | default persistent session: NO cookies at all (jar path is relative "cookie.jar.db", its parent "" can't be created, DB stays closed). Works with CURL_COOKIE_JAR_PATH; cookieStorageFile is only filled on Cocoa | S, 0.5 day (fill cookieStorageFile = <data dir>/cookies.db for WPE) - must-fix before any switch |
| cookie change listener (C2) | stub | S (gate HAVE on SOUP) |
| proxy | Default/NoProxy/Custom ok; per-scheme proxies, PAC, SOCKS-only: lost | S for env/single proxy; PAC = M |
| client certificates | NULL + warning | M |
| PrefetchDNS | notImplemented in DNSResolveQueueCurl | S (optional) |
| persistent credential storage | no-op (was libsecret path anyway) | n/a for us |
| memory pressure / setCookiePersistentStorage(sqlite/text) | no-op / warning | S |

## Verdict for plan step 3 (G3)
- The curl stack builds under WPE with GLib on after 4 rounds; almost every error was predicted by
  curlfirst.md. New: OpenSSLHelper upstream bug, C11 (URL.cpp), the fetch-runtime static-libs fix,
  and two runtime bugs only a test run shows (request headers, cookie jar path).
- Everyday browsing works: https, h2, redirects, gzip/br, WebSockets (ws/wss), Basic auth, cookies
  (once the jar path is set), 19/19 media tests, TLS info via the PEM bridge.
- Must be written before switching (security/UX regressions): TLS error -> load-failed-with-tls-errors
  (today a challenge or a hang), the per-host certificate allowance (notImplemented), per-session
  ignore-TLS, HSTS (libcurl has it; WebKit never sets CURLOPT_HSTS), cookie jar path. ~5-7 days total.
  The proceed-anyway restart timing out (CURLE 28) needs a look.
- G3 size: G3.1 holds (S + fetch-runtime fix). G3.2 holds (cmake + ~10 shared sites). G3.3 grows from
  a parity *check* to ~1.5 weeks of parity *work* (table above). G3.4 holds.
