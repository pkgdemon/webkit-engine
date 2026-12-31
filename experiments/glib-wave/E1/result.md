# E1: GLib-off error ledger

Clone: ZFS `NextBSD/wave-noglib` at /build/wave/noglib, WebKit branch `wave-noglib`
(base commit = E2's cmake wiring; E1 edits uncommitted, saved as `e1-webkit-noglib.patch`).
Preset `freebsd15-amd64-noglib` = curl preset + `-DWAVE_NO_GLIB=ON` + `-ferror-limit=0`.
Config measured is OUR config: ENABLE_WPE_PLATFORM=1, USE_LIBWPE=0 (the census assumed
WPE_PLATFORM=0 + LIBWPE=1, PlayStation-style).

## Method
1. Configure with USE_GLIB/USE_SOUP off, curl on. GLib/GIO/Soup CMake targets are empty
   stand-ins: no GLib header on any include path.
2. `ninja -k 0` (4 rounds; rounds 2-4 only unblocked WTF/PAL and fixed stand-in artifacts so
   JSC and WebCore could compile at all).
3. Every failed unified bundle split into its member .cpp files, each re-checked alone with
   `-fsyntax-only` (573 WebCore/JSC members), so a fatal error in one file doesn't hide the rest.
4. WebKit never starts under ninja (it waits on the WebCore/JSC/WPEPlatform libraries), so its 108
   generator commands were run by hand and all 1,417 WebKit/WPEPlatform/generated translation units
   syntax-checked one by one.
Limits: a fatal "file not found" stops a file, so port-folder files show only their first error.
Shared files mostly fail on non-fatal errors, so their lists are complete. Linking was not measured.

## Configure level
- Passed first time once the stand-ins existed. Needed: the PlatformUse.h `!defined(USE_GLIB)` guard
  (G0.1), skip JavaScriptCore/GLib.cmake (JSC GLib API), USE_ATSPI off, USE_GLIB exposed from CMake.
- cmakeconfig.h: USE_GLIB 0, USE_SOUP 0, USE_CURL 1, USE_ATSPI 0, ENABLE_WPE_PLATFORM 1,
  ENABLE_2022_GLIB_API 1, USE_XDGMIME 1.
- **New finding (G0.2):** png.h, fontconfig, expat and epoxy (sysroot /usr/local/include) reach Skia
  and WebCore ONLY through GLib's raw pkg-config cflags. CMake drops sysroot/usr/local/include from
  include dirs as "implicit", but clang's FreeBSD target doesn't search it. Without GLib: 7 Skia +
  20 WebCore files fail. Fix: one -isystem in the toolchain file or the find modules (S). (Skia's 7
  files still fail in this experiment's stand-in setup; they are not counted as GLib work.)
- Source lists name glib/ and soup/ files unconditionally: WTF 9 (round 1, 132 errors),
  PAL 1, JSC remote inspector 3, WebCore ~15, WebKit glib/wpe folders. That work is the list split (G0.2/G0.3).

## Totals
| stage | units | failing | errors |
|---|---|---|---|
| round 1 ninja (WTF, PAL, Skia, WPEPlatform headless) | 11,245 edges, stopped at 9,689 | 20 edges | 143 |
| round 4 ninja (JSC, WebCore compiled) | 1,647 edges | 83 edges (68 WebCore, 5 JSC, 7 Skia, 3 headless) | 389 |
| WebCore/JSC members, one by one | 573 | 144 (115 shared, 29 port folder) | |
| WebKit + WPEPlatform + generated, one by one | 1,417 | 229 (195 port folder, 34 shared) | |

Shared-code failures come from **14 root-cause sites**, almost all one header each:

| # | site | TUs failing | census | epic |
|---|---|---|---|---|
| 1 | WebCore accessibility/AXCoreObject.h:1535: no `m_wrapper` member for WPE without ATSPI (#if chain ends in USE(ATSPI)) | 106 WebCore + 8 WebKit | AccessibilityObject listed as c-feature; really **c-build** (1-line #else, as PlayStation) | G0.8 |
| 2 | JSC inspector/remote/RemoteInspector.h:45-65: no TargetListing without GLib (needs INSPECTOR_SOCKET_SERVER) | 9 JSC/WebCore + 3 WebKit | not in census (JSC) | G5.5 - required, not optional |
| 3 | UIProcess/API/glib/InputMethodFilter.h pulled into shared WebPageProxy.h, WKPage.cpp, WebInspectorUIProxy, automation (GRefPtr) | 10 | missed (header in a port folder, included by shared code under PLATFORM(WPE)) | G0.4 retag |
| 4 | UIProcess/Inspector/WebInspectorUIProxy.h:380 GRefPtr<WPEToplevel> | same TUs | c-build, as predicted | G4.5 |
| 5 | Shared/glib/UserMessage in WebPageProxy/WebProcess/WebPage .messages.in + generated serializers (PLATFORM(GTK)\|\|PLATFORM(WPE)) | 6 generated | missed (.in files) | G0.4 retag / G6.7 |
| 6 | NetworkProcess/cache/NetworkCache.cpp GLibExtras.h (touch-dump trigger) | 1 | c-build, as predicted | G0.4 |
| 7 | WebProcess/WebProcess.cpp:340 g_error watchdog | 1 | c-build, as predicted | G0.4 |
| 8 | WebProcess.h / generated receiver: UserMediaCaptureManager lives in WebProcess/glib (not GLib code) - our libav capture needs it | 2 | missed (glib folder) | new: move out of glib/ (G0.3, G9.3) |
| 9 | RunLoop::Timer::setPriority: ThreadedCompositor.cpp:103, DisplayVBlankMonitorThreaded.cpp | 2 | missed | G1.1 (generic RunLoop has no priorities) |
| 10 | AcceleratedSurface.cpp: RendererBufferFormat incomplete (AcceleratedBackingStore messages) | 1 | missed | G4.1 |
| 11 | 4 generated GResource bundles: WebKitResources, ModernMediaControls, PdfJS (+Extras) | 4 | missed (generated) | G5.1 grows |
| 12 | NetworkCacheIOChannelGLib.cpp still listed; APIContentRuleListStore.cpp:341 NetworkCache::Data(span) ambiguous (curl data without GLib) | 2 | missed (curl variant of C1) | G3.2 |
| 13 | WebCore/platform/network/curl/OpenSSLHelper.cpp:219 (upstream bug, Windows-only guard) | 1 | - | G3.2 (same as E2) |
| 14 | png/fontconfig/expat/epoxy include path via GLib flags | 27 before fix | - | G0.2 |

Port folders (expected; the plan replaces them): API/glib+wpe 108 TUs, WPEPlatform 35 (all GObject),
UIProcess glib/wpe/geoclue 27, WebProcess glib/wpe 5, Shared glib/wpe/libwpe/soup 11, NetworkProcess glib 3,
Platform glib 1, generated GObject enum/receiver files 5, WebCore glib/soup 15, JSC remote/glib 3, WTF glib 9.

## Census check (445 files / 2,048 hits; 56 need work: 13 c-build, 43 c-feature)
- Of the 13 c-build files: 6 failed exactly as predicted (PlatformUse.h, WebProcess.cpp,
  WebInspectorUIProxy.h, NetworkCache.cpp, GeoclueGeolocationProvider.cpp/.h). 6 are not compiled in
  our config (MediaRecorder GStreamer x2, Spiel, Internals.cpp, WebExtensionContext.h,
  MediaStreamAudioSourceGStreamer). PlatformScreen.cpp compiles because WPE_PLATFORM is on.
- The census missed 8 shared sites (rows 2, 3, 5, 8, 9, 10, 11, 12) and under-rated one (row 1,
  AXCoreObject.h, c-feature -> c-build; it alone blocks 114 TUs).
  All are small (1-20 lines each) except row 2 (inspector socket server, already G5.5) and row 11 (resources).
- "Only ~10 shared files still contain live GLib calls" holds: shared code is cleanly guarded.
  The census missed sites mostly where shared code includes port-folder headers (InputMethodFilter.h,
  UserMessage, UserMediaCaptureManager) or in generated/.in files, which it did not scan.

## Plan impact
- G0.6 (first GLib-off compile + ledger) is mostly done by E1: shared code needs ~14 small sites,
  not 56 files. Real effort sits in the port-folder replacements G1/G2/G4/G5/G6 already plan.
- G0.8 grows: AXCoreObject.h is a must-fix c-build blocker (114 TUs), one line.
- G5.5 is required for JSC to compile without GLib (or ENABLE_REMOTE_INSPECTOR=OFF as a stopgap).
- G0.4 grows by: InputMethodFilter/WebInspectorUIProxy include chain, UserMessage messages.in retags.
- New small items: Skia/WebCore sysroot include path (G0.2), RunLoop timer priority (G1.1),
  UserMediaCaptureManager out of WebProcess/glib (G0.3 / libav capture), GResource bundles to files
  (G5.1), curl NetworkCacheData without GLib (G3.2).
- WTF: dropping wtf/glib/*.cpp was the only WTF change needed to compile; generic RunLoop compiled
  as-is. Link-time replacements (FileSystemGlib, Application id, TimeZone, Sandbox) were not measured
  (G0.5 as planned).

Files: ledger-r1..r4.json (ninja rounds), members.log(.json) (WebCore/JSC per member),
webkit.log(.json) + webkit-rows.json (WebKit per TU), scripts ledger.py, e1_members.py,
e1_plan.py, e1_expand.py, e1_run.py, members_an.py.
