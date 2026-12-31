# E5: frame and input handoff without WPEPlatform (option 2), started for real

Date: 2026-12-31. Clone: `NextBSD/wave-reads` at `/build/wave/reads`. The tree is `/build/wave/reads/debian/build/webkit-engine/src/WebKit`, pinned at c0c58400b7 plus libav. Paths below are relative to `Source/WebKit/` unless noted.

## Method

The harness (`cc.sh`, `filter.py`, `batch.sh`, `mkcmd.py` here; on the XPS in `/build/wave/reads/debian/build/e5/`) works like this:
- It takes the real compile command of a WebKit unified source from the `freebsd15-amd64-nogst-rt6` build (`ninja -t compdb`).
- It removes the GLib, gio, libsoup, WPEPlatform and JavaScriptCoreGLib include paths.
- It adds poison headers (`glib.h`, `glib-object.h`, `gio/gio.h`, `wpe/wpe-platform.h`, `libsoup/soup.h`, ...) that `#error` when included.
- It uses a copied `cmakeconfig.h` with `USE_ATSPI 0` and `ENABLE_2022_GLIB_API 0`, plus WebCore's curl network headers (the PrivateHeaders are the soup ones).
- It compiles with `-DUSE_GLIB=0 -DUSE_SOUP=0 -DUSE_CURL=1 -fsyntax-only`.
- gnustep mode (`GS=1`) also sets `-DUSE_GNUSTEP_BACKEND=1 -DUSE_INSPECTOR_SOCKET_SERVER=1`, puts `UIProcess/gnustep` first, and drops `UIProcess/wpe`, `UIProcess/API/wpe` and `Shared/wpe` from the include path.
- `ENABLE_WPE_PLATFORM` stays 1, as option 2 requires.
- The G0.1 guard (`WTF/wtf/PlatformUse.h`, `!defined(USE_GLIB)`) is applied in the clone.
- Example: `GS=1 /build/e5/cc.sh /build/webkit-engine/src/WebKit/Source/WebKit/UIProcess/gnustep/ViewGNUstep.cpp`, run in the clone's chroot (`/build/wave/reads-tools/in.sh`, mounts via `mounts.sh` / `umounts.sh`).

Limits:
- This is a syntax check, so headers and declarations are proven, not linking or behaviour.
- The WebKit DerivedSources (message headers) are the GLib build's. They are preprocessor-conditional, so this is fine for the experiment.

## What was built (new gnustep files; all compile GLib-off)

`src/` and `gnustep-new-files.patch` hold 1,909 lines:

| file | lines | what |
|---|---|---|
| UIProcess/API/C/gnustep/WKGNUstepView.h | 171 | public C contract: `WKGNUstepBuffer` struct, `WKGNUstepViewClientV0` callbacks (renderBuffer, buffersChanged, bufferDestroyed, cursor, pointer lock, fullscreen, IME state, caret, theme colour), input structs, setters (size, scale, focus, visible, active, in-window, DRM device, preferred formats), `BufferRendered` / `ReleaseBuffer` |
| UIProcess/API/C/gnustep/WKGNUstepView.cpp | 114 | C glue |
| UIProcess/gnustep/AcceleratedBackingStore.{h,cpp} | 92 + 272 | same IPC receiver as UIProcess/wpe; buffers as structs; the embedder decides FrameDone and release; SHM snapshot |
| UIProcess/gnustep/FenceMonitorGNUstep.{h,cpp} | 37 + 58 | sync_file wait on a WorkQueue, callback on main; becomes a RunLoop fd watch once E3/G1.2 lands |
| UIProcess/gnustep/ViewGNUstep.{h,cpp} | 112 + 208 | replaces WKWPE::View + ViewPlatform: setters in, callbacks out |
| UIProcess/gnustep/PageClientImplGNUstep.{h,cpp} | 195 + 457 | copy of PageClientImpl with all WPE/GObject removed (about 120 lines changed) |
| Shared/gnustep/WebEventFactoryGNUstep.{h,cpp} | 22 + 171 | mouse, wheel and key from C structs; key tables reused from WebKeyboardEventWPE.cpp |

Also compile GLib-off with the patches below: `WebPageProxy.cpp`, `WebProcessPool.cpp`, `WebProcessProxy.cpp`, `WebProcess.cpp`, `WebPage.cpp`, `AcceleratedSurface.cpp`, `ThreadedCompositor.cpp`, `LayerTreeHost.cpp`, `DrawingAreaProxy.cpp`, `DrawingAreaProxyCoordinatedGraphics.cpp`, `WebInspectorUIProxy.cpp`, `WebKeyboardEventWPE.cpp`, `ConnectionUnix.cpp`.

**Naming finding:** the generated receiver (`AcceleratedBackingStoreMessageReceiver.cpp`) defines `WebKit::AcceleratedBackingStore::didReceiveMessage` from `UIProcess/glib/AcceleratedBackingStore.messages.in`. The gnustep class must therefore keep the name `AcceleratedBackingStore` and live in `UIProcess/gnustep/AcceleratedBackingStore.h`, with the wpe folder off the include path. That needs no header patch and no copied messages.in.

## Upstream changes the experiment needed

All of them are in `shared-edits.patch`: 14 files, +32/-13 lines in total.

**E5 / G4.5 (frame and input):**

| file | +/- | why |
|---|---|---|
| Platform/IPC/ArgumentCoders.h:51-56 | +2 | `RendererBufferFormat.h` was included only under `USE(GLIB)`; `AcceleratedBackingStoreMessages.h` needs it on the *web-process* side (AcceleratedSurface.cpp failed) |
| Shared/NativeWebTouchEvent.h:45,77,108 | +3/-3 | the WPE native touch event is a `GRefPtr<WPEEvent>`; guard with `USE(GLIB)` (touch dropped for gnustep) |
| Shared/NativeWeb{Mouse,Wheel,Keyboard}Event.h | +3 each | the `explicit NativeWebXEvent(Init&&)` constructors are private; add `create(Init&&)` under `USE(GNUSTEP_BACKEND)`. Alternative: zero patches if our code defines its own `struct _WPEEvent`, but that is confusing |
| UIProcess/Inspector/WebInspectorUIProxy.h:68,378 | +2/-2 | the WPE local inspector pulls `WPEWebView.h` → `InputMethodFilter.h` (GRefPtr) and a `GRefPtr<WPEToplevel>` member |
| Shared/wpe/WebKeyboardEventWPE.cpp:32 | +5 | include `WPEKeysyms.h` (2,279 plain macros) instead of `wpe-platform.h`, and declare `wpe_keyval_to_unicode`. The 1,330-line key-mapping file is then reused as is |

**Found on the way, belonging to other stories:**
- PlatformUse.h (G0.1)
- AXCoreObject.h:85,1539 (G0.8): with ATSPI off on WPE, `m_wrapper` is undeclared but used at :1410-1415. Fixed by adding `PLATFORM(WPE) && !USE(ATSPI)` to the PlayStation branch.
- WebProcess.cpp:340 `g_error` (G0.4)
- WebPageProxy.cpp:913 and ThreadedCompositor.cpp:103 `setPriority` (G1.1)
- WebProcess/glib/UserMediaCaptureManager.{h,cpp} guarded `USE(GLIB)` though GLib-free; it is the camera capture supplement (libav media)

**Still needed, found but not done:**
- `UIProcess/glib/ScreenManager.h:59` (`PlatformScreen = GRefPtr<WPEScreen>`), about 6 lines
- `UIProcess/glib/DisplayVBlankMonitor.cpp` (factory includes `DisplayVBlankMonitorWPE.h`, GRefPtr), about 4 lines
- `DisplayVBlankMonitorThreaded.cpp:40` setPriority, 2 lines
- UserMessage IPC retag (`WebPageProxy.messages.in:647-648`, `WebPageProxy.h:3656`), about 20 lines
- `WebProcess/glib/WebProcessGLib.cpp` display init split, about 20 lines
- cmake source lists (G0.2/G0.3)
- WK* symbol export (G6.1)

**Not needed, though option2.md listed them:**
- `FenceMonitor.h` and `AcceleratedBackingStore.h`: same-name files in the gnustep folder win
- `NativeWeb{Mouse,Wheel,Keyboard}Event.h` native-type patches: only `create()` is needed
- `InputMethodFilter.h`: only reached via WPEWebView.h
- `WKView.h`
- `WebPageProxy.h` `wpeView()`: an opaque `typedef struct _WPEView` that compiles fine
- `LayerTreeHost.cpp:58`: the include is GLib-free, and the file compiles

**Total for G4.5:** 7 files and about 26 lines done, plus about 6 files and about 55 lines known: **about 13 files, about 80-100 lines**, against the estimate of 15-20 files and 150-300 lines. The estimate was high.

## Ledger: which existing UI/shared platform files compile GLib-off

55 files from SourcesWPE.txt were checked in gnustep mode; see `ledger-raw.txt` and `logs/ledger-logs/`. 29 compile, though some only because they are `#if USE(GLIB)`'d to nothing (CoreIPCG*, Bubblewrap, Flatpak).

Reusable as is:
- WebKeyboardEventWPE (with the patch), NativeWeb{Mouse,Wheel,Keyboard}EventWPE (empty)
- WebContextMenuProxyWPE, WebPreferencesWPE
- DisplayLinkGLib, DisplayVBlankMonitorDRM
- SystemSettingsManagerProxy, TouchActionPanFilter, InputMethodState
- WebProcess/glib/SystemSettingsManager

26 fail. Each needs a gnustep twin or a guard:
- UIProcess/wpe: AcceleratedBackingStore, ScreenManagerWPE, SystemSettingsManagerProxyWPE, WebPasteboardProxyWPE, DisplayVBlankMonitorWPE, WebPageProxyWPE, WPEUtilities
- UIProcess/glib: FenceMonitor, ScreenManager, DisplayVBlankMonitor{,Timer,Threaded}, WebPageProxyGLib (700 errors), WebProcessPoolGLib, WebProcessProxyGLib, ProcessLauncherGLib
- Shared: WebEventFactoryWPE, NativeWebTouchEventWPE, UserMessage, ArgumentCodersGLib, WebContextMenuItemGlib, ProcessExecutablePathGLib
- WebProcess: WebProcessGLib, WebProcessMainWPE
- C API: WKView, WKPagePrivateWPE

**Correction to option2.md:** "Timer/DRM vblank monitors exist, no GLib". Only the DRM one compiles. Timer fails through `ScreenManager.h`, and the shared `DisplayVBlankMonitor.cpp` factory fails through `DisplayVBlankMonitorWPE.h`.

## webkit-framework today and the struct it needs

webkit-framework main, b1d4b78:
- `Sources/WebView.m:224-246` wraps the WPEView class's `render_buffer` vfunc to capture damage rectangles into qdata.
- `:552-556` takes `buffer-rendered`; `:1570-1635` copies SHM or wraps the dmabuf.
- `:1374-1375` creates `wpe_display_headless_new()`; `:1384` sets input devices.
- `Sources/GSWebDMABuf.m:76-95` overrides the headless display's `get_drm_device` / `get_preferred_buffer_formats` with linear XRGB8888/ARGB8888 only.
- `:115-170` imports a dmabuf as a DRI3 pixmap, cached in WPEBuffer qdata.

`WKGNUstepBuffer` covers all of that:
- id, type, width/height, fourcc, planes (fds, offsets, strides), modifier, usage, SHM data/size/stride, and an `embedderData` slot that replaces the qdata cache
- damage arrives as an argument of `renderBuffer`, so no vfunc wrapping is needed
- `bufferDestroyed` frees the DRI3 import

**Behaviour change the plan does not mention (G4.6):**
- The headless WPEView today sends FrameDone and releases buffers by itself.
- With the C view, the framework must call `WKGNUstepViewBufferRendered` once a frame is shown, and `WKGNUstepViewReleaseBuffer` only when X or WindowServer no longer reads the buffer.
- Today the buffer can go back to WebKit while the X pixmap is still on screen, which can tear.
- The rendering fence is also handed over (`renderingFence` fd, or -1 when WebKit already waited).

**GBM finding (affects G4.8/G4.9):**
- Every target builds with `-DUSE_GBM=OFF` (`webkit-engine/targets/*/cmake.options:22-24`; rt6 cmakeconfig.h:221).
- With GBM off, `WebPageProxy::preferredBufferFormats()` and `PreferredBufferFormatsDidChange` are compiled out (`UIProcess/wpe/WebPageProxyWPE.cpp:129-197`, `UIProcess/WebPageProxy.h:751,3119,3379`). The web process cannot allocate in a modifier the embedder asks for; it exports whatever Mesa's surfaceless path gives (`AcceleratedSurface.cpp` RenderTargetTexture).
- So G4.9's "ask WebKit for dmabufs on WindowServer's render node with its modifier list (tiled UIF on the Pi 5)" needs a **new story: turn USE_GBM on**. libgbm is already in the sysroot (`/usr/local/include/gbm.h`). The runtime and Software.app packaging must carry it, and the GBM allocation path has to be tested on the XPS (amd64) and the Pi.

## Sizes for G4 against what was found

| story | plan | now | change |
|---|---|---|---|
| G4.1 backing store + fence | M, ~350 | M, ~460 (364 store incl. SHM snapshot + 95 fence); dmabuf snapshot needs an EGL readback, +80 | grows slightly |
| G4.2 view + page client | L, ~1,300 | L, ~970 written (view 320 + page client 652) + C API 285 (overlaps G6.2) + WebPageProxyGNUstep ~180 → ~1,400 | holds |
| G4.3 input | M, ~500 + ~40 shared | S/M, ~200 + 9 shared + vendored WPEKeyUnicode.cpp (1,704-line table, guint→uint32_t) | shrinks |
| G4.4 screens/settings/clipboard/cursor/IME/vblank | L, ~700-900 | holds, plus ScreenManager.h and DisplayVBlankMonitor factory patches (~12 lines) and WebInspectorUIProxy platform stubs (~120, otherwise link fails) | holds / slight growth |
| G4.5 header patches | M, 150-300 lines, 15-20 files | S/M, ~80-100 lines, ~13 files (7 done) | **shrinks** |
| G4.6 framework | M, 600-900 | M, holds; add the FrameDone/release responsibility and the fence wait | holds, scope note |
| **G4.10 (new) USE_GBM on, preferred formats live** | — | S/M: cmake + runtime packaging of libgbm + XPS/Pi test of the GBM swapchain | **missing**; G4.9 depends on it |
| **(new) process-platform twins** | — | see E3 G2.5 (~650, incl. WebProcessGLib display split) | missing |

## Left in place

- ZFS clone `NextBSD/wave-reads` (mount `/build/wave/reads`): the gnustep files, the shared edits uncommitted in `src/WebKit`, the harness in `debian/build/e5`, and the E3 prototype in `/build/wave/reads-tools/e3`.
- The chroot mounts are unmounted; run `/build/wave/reads-tools/mounts.sh` to resume.
- Nothing was pushed, installed or built in full. Only syntax checks ran, without the build lock (single files).
