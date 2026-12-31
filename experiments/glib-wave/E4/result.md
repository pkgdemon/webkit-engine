# E4: the WK* C API beside the GObject API

Clone: ZFS `NextBSD/wave-curl` (/build/wave/curl), WebKit branch `wave-curl`, commit
"E4: export WK*/JS* symbols, add webkit_web_view_get_wk_page bridge". Built on top of
E2's curl preset (`freebsd15-amd64-curl`), SDK staged at /build/wave/sdk-freebsd15-amd64-curl.
Patch: `e4-webkit-wkapi.patch` (2 files, +12 lines). Test: `wkc-test.c`.

## Result: works. A gradual framework move is feasible.

One process, one headless WPEDisplay:
- Page 1 built only with the C API: `WKContextCreateWithConfiguration`, `WKPageConfiguration`
  (+ context, default website data store), `WKViewCreate(WPEDisplay*, cfg)`,
  `WKPageNavigationClientV0`. Got `didFinishNavigation`, `WKPageCopyTitle`, and
  `WKPageEvaluateJavaScriptInMainFrame` returned "Example Domain | 102".
- Page 2 a `WebKitWebView` (GObject API) in the same process: `load-changed FINISHED`,
  title "Example Domain".
- Bridge: `webkit_web_view_get_wk_page(view)` returned the WKPageRef of the GObject page;
  `WKPageCopyActiveURL` = https://example.com/, `WKPageGetEstimatedProgress` = 1.00.

Output:
```
wkc-test: C API: didFinishNavigation, title: Example Domain
wkc-test: C API: evaluateJavaScript -> Example Domain | 102
wkc-test: GObject API: load-finished http://127.0.0.1:8765/landing.html ...
wkc-test: bridge: webkit_web_view_get_wk_page -> 0xf42a070730, WKPageCopyActiveURL https://example.com/, progress 1.00
wkc-test: ok
```
(The title read at the exact finish callback is sometimes empty in either API; it is a
timing race with the title notification, the JS read always shows it.)

## What was needed

1. Symbol map: `Source/WebKit/webkitglib-symbols.map` hides everything but jsc_/webkit_/wpe_.
   Adding `WK*;` and `JS*;` exports 1,661 WK* + 167 JS* functions (exported " T " total
   3,239 vs 1,410 in the main SDK). One relink of libWPEWebKit, no compile.
2. Bridge (10 lines in WebKitWebView.cpp): `webkit_web_view_get_wk_page()` = `toAPI(&getPage(view))`.
   The reverse (WKPage -> WebKitWebView) is not needed for a gradual move.
3. Headers: the SDK installs none of the C headers. They exist as forwarding headers in the
   build tree (`DerivedSources/ForwardingHeaders/WebKit/*.h`, 112 files) that include
   `WebKit/UIProcess/API/C/...` relative to `Source/`. To compile a C client today:
   - `-DBUILDING_WPE__` (WKBase.h picks WKBaseWPE.h only with it; otherwise WKViewRef is undefined),
   - `-include stdbool.h` (headers use `bool` without including it; fine in C++/ObjC),
   - `-D'ENABLE(X)=ENABLE_##X' -DENABLE_WPE_PLATFORM=1 -D'USE(X)=USE_##X'` because
     `wpe/WKView.h` (only public header that does) uses `#if ENABLE(WPE_PLATFORM)` / `USE(LIBWPE)`,
   - include `WKType.h` for WKRelease/WKGetTypeID.
   - `WKSerializedScriptValue.h` is not forwarded for WPE (not needed: evaluate returns WKTypeRef).
   Fix for the SDK: install the forwarding headers + the API/C tree (or a flattened copy)
   under include/wpe-webkit-2.0/WebKit, and generate a WKView.h with the macros resolved
   (WPE_PLATFORM=1, LIBWPE=0). Size: small (an install rule + one sed), ~0.5 day.

## Plan impact (G6)

- G6.1 holds: the framework can move call by call from WebKitWebView to WKPage while both
  live in one process. Cost of enabling it: map change + 10-line bridge + header install.
- The symbol map change widens the ABI surface (WK* is not a stable API upstream); keep it
  behind our own SDK version, as the plan already assumes.
- Objective-C callers (the GNUstep framework) avoid the bool and macro problems except WKView.h.
