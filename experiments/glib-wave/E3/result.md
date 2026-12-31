# E3: event loop, IPC and process launching without GLib

Date: 2026-12-31. Tree: XPS clone `NextBSD/wave-reads` (snapshot `NextBSD/build@wave-base`), mounted at `/build/wave/reads`. WebKit is pinned at c0c58400b7 plus libav (HEAD ed099f18f9). Paths below are relative to `Source/` unless noted.

Prototype: `proto/` here and on the XPS at `/build/wave/reads-tools/e3/`. Raw output is in `e3-test.txt` and `e3-nest.txt`.

The XPS ran at load average 22 the whole time (another agent's full build), so the timing figures are worst-case.

## 1. What the code does today (read)

**Generic RunLoop**
- `WTF/wtf/generic/RunLoopGeneric.cpp` (363 lines) waits on a `Condition` with a deadline (`populateTasks`, :144-152). It has no fd sources.
- `setWakeUpCallback` (:240) is called from `wakeUpWithLock` (:265-271). `cycle()` (:279-283) runs one non-blocking Iterate pass.
- Nothing tells an outside driver when the next timer is due.

**WorkQueue and main thread already use the generic code on WPE**
- `WTF/wtf/PlatformWPE.cmake:5-6` already compiles `generic/MainThreadGeneric.cpp` and `generic/WorkQueueGeneric.cpp`.
- Main-thread detection (`pthread_equal`, MainThreadGeneric.cpp) has no GLib, so it needs no work.
- Memory pressure is `unix/MemoryPressureHandlerUnix.cpp` on FreeBSD (`PlatformWPE.cmake:50-54`), also GLib-free.

**IPC fd watching**
- `Platform/IPC/unix/ConnectionUnix.cpp` no longer touches GSocketMonitor; the GLib socket code moved to `Platform/IPC/glib/ConnectionGLib.cpp` (655 lines, `m_readSocketMonitor` at :356).
- ConnectionUnix watches its socket only on PlayStation: a `select()` thread per connection (:338-356) that calls `readyReadHandler()` on the monitor thread itself.
- Every other non-GLib build gets a single `dispatch(readyReadHandler)` (:359-362) and never reads again. **There is no generic non-Sony fd-watch path.** Only PlayStation compiles ConnectionUnix (`PlatformPlayStation.cmake:42`).
- Sending blocks in `poll(POLLOUT)` on EAGAIN (:472-480), so no write monitor is needed. The flags are `MSG_NOSIGNAL` only (:469); the FreeBSD `MSG_EOR` from patch 0006 has to move here.
- ConnectionUnix already compiles with GLib off (§4).

**Child process main**
- `Shared/AuxiliaryProcessMain.h:84` already runs `RunLoop::run()`.
- `Shared/unix/AuxiliaryProcessMain.cpp` uses GLib only for the LLVM-profile `g_unix_signal_add` (:107-117), which is guarded.
- `NetworkProcess/curl/NetworkProcessMainCurl.cpp` (53 lines) and `GPUProcess/glib/GPUProcessMainGLib.cpp` (62 lines, sysprof only) have no GLib.
- Only `WebProcess/wpe/WebProcessMainWPE.cpp` (98 lines) uses GLib: `g_getenv` (:74) and `g_set_prgname` (:80).
- The PlayStation mains (`WebProcessMainPlayStation.cpp`, 54 lines) show the shape.

**Process launching**
- `UIProcess/Launcher/glib/ProcessLauncherGLib.cpp` (357 lines): roughly 120 lines are the non-sandbox path, and the rest is Android, libwpe, Flatpak and bubblewrap.
- IPC socket: `IPC::createPlatformConnection(SOCK_SEQPACKET, ...)` (:96).
- The child end goes through `g_subprocess_launcher_take_fd` (:203) and its number travels as argv[2] (`AuxiliaryProcessMain.cpp:79-80` parses it).
- The pid comes from `g_subprocess_get_identifier` (:285).
- GSubprocess also reaps the child through GLib's child watch. **A posix_spawn launcher has to reap children itself** (EVFILT_PROC / pidfd / SIGCHLD); the plan does not mention this. Crash detection itself comes from the socket closing.
- `ProcessLauncherPlayStation.cpp` (122 lines) uses Sony's `PlayStation::launchProcess`. It also sets 32 KB SO_SNDBUF/SO_RCVBUF (:63-69), which is worth copying.
- `sendCredentials` / `remoteProcessID(GSocket*)` (`ConnectionGLib.cpp:545-575`) exist only for Flatpak/bwrap pid discovery (`AuxiliaryProcess.cpp:144` guards it with `OS(LINUX) && USE(GLIB)`), so they are not needed.

## 2. GLib in the process plumbing that the plan has no story for

1. **RunLoopObserver is a no-op on the generic loop.** This blocks rendering.
   - `WebCore/platform/RunLoopObserver.cpp:53-68` gives empty `schedule()` / `isScheduled()==false` when neither CF nor GLIB_EVENT_LOOP is on.
   - `WebKit/WebProcess/WebPage/CoordinatedGraphics/FrameRenderer.cpp:39,52-61` schedules every rendering update through a RunLoopObserver. `LayerTreeHost.cpp:144-152` and `ThreadedCompositor.cpp:88,496,517` use it for didComposite.
   - With the generic loop as it is, WPE's LayerTreeHost would never render a frame.
   - PlayStation avoids this only because it forks the whole compositor (`LayerTreeHostPlayStation.cpp:69,139`, a 0 s timer; `PlatformPlayStation.cmake:147-151`).
   - `WebCore/page/OpportunisticTaskScheduler.cpp:45,247` also relies on it.
   - Fix: the `ActivityObserver` class in `WTF/wtf/RunLoop.h:430-516` is GLib-free but guarded by `USE(GLIB_EVENT_LOOP)`, and `WebCore/platform/glib/RunLoopObserverGLib.cpp` (65 lines) has no GLib calls either. Widen those guards to the generic loop, move `observeActivity` / `unobserveActivity` / `notifyActivity` (`RunLoopGLib.cpp:287-330`, about 70 lines) into shared RunLoop code, and call `notifyActivity(Entry/BeforeWaiting/AfterWaiting/Exit)` from `RunLoopGeneric::runImpl` / `populateTasks`.
   - Size: about 150 shared lines in WTF and WebCore, upstreamable.
2. **Unguarded `setPriority(RunLoopSourcePriority::...)` calls.** These are compile failures with GLib off (§4):
   - `WebProcess/WebPage/CoordinatedGraphics/ThreadedCompositor.cpp:103` (option2.md said it was guarded; it is not)
   - `UIProcess/WebPageProxy.cpp:913`
   - `UIProcess/glib/DisplayVBlankMonitorThreaded.cpp:40`
   - Fix: 2 lines each. `LayerTreeHost.cpp:58`'s unguarded include is harmless: the header is GLib-free and the file compiles.
3. **Process-platform files.** No G1/G2/G4/G6 story replaces these:
   - `UIProcess/glib/WebProcessPoolGLib.cpp` (407 lines: drmDevice, rendererBufferTransportMode, memory-pressure settings, input devices)
   - `UIProcess/glib/WebProcessProxyGLib.cpp` (102, UserMessage)
   - `UIProcess/glib/WebPageProxyGLib.cpp` (107: user agent, recent searches, resource-load hooks into `WebKitWebView`; 700 errors GLib-off)
   - `WebProcess/glib/WebProcessGLib.cpp` (351: the web process's platform init *and* the GBM/surfaceless display setup)
   - These need gnustep twins, about 650 lines in total.
   - option2.md's "WebProcessGLib.cpp (display part): keep" is wrong as a whole-file statement: the file includes `UserMessage.h` / GObject headers and does not compile GLib-off (102 errors). Its display part has to move out or be guarded.
4. **UserMessage IPC.**
   - Uses: `UIProcess/WebPageProxy.messages.in:647-648`, `UIProcess/WebPageProxy.h:3656-3657`, `UIProcess/API/wpe/APIViewClient.h:28`.
   - `Shared/glib/UserMessage.h` is GVariant-based.
   - G6.7 replaces the framework side with injected-bundle messages, but the engine-side retag to `USE(GLIB)` (about 20 lines) is not in any story.
5. Already covered elsewhere and confirmed:
   - FenceMonitor GSource (`UIProcess/glib/FenceMonitor.cpp:54-92`): G4.1
   - GSocketMonitor: ConnectionGLib, the Flatpak pid path and Android only
   - FilePathWatcher: G5.2
   - glib/SocketConnection (remote inspector): G5.5
   - `g_timeout_add` in the launcher only under LLVM_PROFILE_GENERATION (`ProcessLauncherGLib.cpp:334`)
   - `g_unix_signal_add` (guarded)
   - **No** GMainContext-per-thread or g_idle use in IPC/WorkQueue outside `RunLoopGLib.cpp` itself.

## 3. Prototype: kqueue/epoll pump, measured

`proto/EventPump.{h,cpp}` is 318 lines covering kqueue and epoll. It provides:
- fd watches with callbacks
- one timer: EVFILT_TIMER / timerfd, armed with the owner's earliest deadline
- cross-thread wake-up through EVFILT_USER / eventfd, coalesced
- `pollable()`: the queue fd itself becomes readable when anything is pending

That last point is how Chromium nests MessagePumpKqueue under CFRunLoop. `RunLoopGeneric` would keep its RedBlackTree of timers and its task queue, and replace `m_readyToRun.waitUntil(lock, sleepUntil)` with `pump.setTimer(sleepUntil); pump.dispatch(-1)`.

**Unit tests** (`proto/test_pump.cpp`, 295 lines; XPS native, `c++ -std=c++20 -O2`): ALL OK on 5 of 5 runs after one fix.
- fd watch is level-triggered, and removing a watch inside its own callback is safe.
- Timer: asked for 30 ms, fired at 30.03 ms (32-77 ms when the load peaked). Re-arm, disarm and past-deadline all work.
- 100,000 cross-thread tasks from 4 threads ran in 56-205 ms.
- Idle wake-up latency, median: kqueue 55-57 µs, against the `Condition` RunLoopGeneric uses today at 11.7 µs. p99 is load-dominated for both (18-86 ms against 23-72 ms).
- SOCK_SEQPACKET + MSG_EOR watched on a queue thread delivered 1000 messages back to the main loop.
- **Found:** an EVFILT_TIMER armed with `data = 0` (a deadline already past) could stall for more than 50 ms under load. It now clamps to 1 ns.
- **Found:** the kqueue fd can look readable once more after a watched fd was drained, because the knote is re-checked only at the next `kevent()`. A nested driver therefore runs some empty passes: 46-50 of about 317 in the NSRunLoop test. This is harmless. Using EV_CLEAR for IPC sockets (readyReadHandler already drains to EAGAIN) would remove it.
- The epoll build also compiles and runs in the Debian chroot, but under FreeBSD's linuxulator two readiness checks differ: the epoll fd stays readable. That is emulation, not Linux. The Linux check belongs on the CI host or a distro VM.

**NSRunLoop nesting** (`proto/nest_nsrunloop.mm`, built with gnustep-make on NextBSD): NEST OK on 3 of 3 runs.
- Setup: one `-[NSRunLoop addEvent:(kqueue fd) type:ET_RDESC watcher:forMode:]` in Default, ModalPanel and EventTracking modes. The watcher runs `dispatch(0)`. The loop alternates modes the way menus and panels do.
- Timers: 20 of 20 at 25 ms, lateness median 0.03-0.04 ms, max 0.05-0.78 ms. There is **no NSTimer and no 120 Hz poll** (today's `GSWebRunLoop.m:126-139` polls at 1/120 s).
- Tasks: 200 of 200 cross-thread tasks with latency median 21-26 µs, max 218 µs.
- Pipe: 50 of 50 bytes from the watched pipe.
- A mode without the watcher stays silent; work resumes in the default mode.
- This removes the G1 risk that "the generic loop does not expose the next timer deadline", because the timer lives inside the watched fd.
- Gotcha: a GNUstep `main` in an ObjC++ file must be `extern "C"` (GS_FAKE_MAIN). This is irrelevant to the framework.

## 4. GLib-off compile checks, IPC/launch side (harness from E5)

`USE_GLIB=0 USE_SOUP=0 USE_CURL=1`, `-fsyntax-only`, flags taken from the rt6 build:
- Compile as-is: `Platform/IPC/unix/ConnectionUnix.cpp`, `ArgumentCodersUnix.cpp`, `IPCSemaphoreUnix.cpp`, `IPCUtilitiesUnix.cpp`, `UIProcess/Launcher/ProcessLauncher.cpp`, `UIProcess/CoordinatedGraphics/DrawingAreaProxyCoordinatedGraphics.cpp`, `LayerTreeHost.cpp`.
- Need the one-line guard from §2.2: `ThreadedCompositor.cpp`, `WebPageProxy.cpp`, `DisplayVBlankMonitorThreaded.cpp`.
- Need replacing: `ProcessLauncherGLib.cpp`, `ProcessExecutablePathGLib.cpp` (`g_getenv`, 99 lines; G0.5 covers it), `WebProcessMainWPE.cpp`.

## 5. Story sizes for G1 and G2

| story | plan | measured / now | change |
|---|---|---|---|
| G1.1 select generic loop | S, ~30 | S, ~30: 3 setPriority guards plus PlatformUse | holds |
| **G1.4 (new) RunLoop activity observers on the generic loop** | — | M, ~150 shared WTF+WebCore, 1-2 w | **missing; blocks rendering** |
| G1.2 fd monitor | M, ~300 new + ~10 shared | M: ~250 new (pump) + ~60 RunLoop.h/RunLoopGeneric.cpp + ~30 ConnectionUnix/Connection.h | holds in size. The shared edit is bigger than 10 lines: a RunLoop fd-watch API instead of a monitor thread. ConnectionUnix needs a *new* `#elif USE(GENERIC_EVENT_LOOP)` branch, not a retag of PlayStation's (whose callback runs on the wrong thread) |
| G1.3 NSRunLoop driver | M, ~250 engine + ~150 framework | S, ~50 engine (`WKRunLoopGetPollableFD`, `WKRunLoopDispatchPending`) + ~60 framework (GSWebRunLoop.m 146 lines down to ~60) | **shrinks**; the next-deadline query and NSTimer go away |
| G2.1 ConnectionUnix + MSG_EOR | S, ~40 | S, ~10 (compiles as-is; sendmsg flag at :469) | shrinks |
| G2.2 posix_spawn launcher | M, ~350-450 | S/M, ~200-250 including child reaping (EVFILT_PROC/pidfd), SO_SNDBUF like PlayStation | shrinks; add reaping to the acceptance criteria |
| G2.3 drop sandbox launchers | S | S | holds |
| G2.4 child main | S, ~150 | S, ~60 (only WebProcessMainWPE.cpp needs a twin) | shrinks |
| **G2.5 (new) process-platform files** | — | M, ~650: WebProcessPoolGNUstep, WebProcessProxyGNUstep, WebPageProxyGNUstep (GLib+WPE parts), WebProcessGNUstep (+ display split) | **missing** |
| **(new) UserMessage IPC retag** | — | S, ~20 shared | missing (engine side of G6.7) |

On balance, G1 stays at M and G2 stays at M. The new G1.4 and G2.5 add about 2-3 weeks back, which the G1.3 and G2.2/G2.4 cuts offset only partly.
