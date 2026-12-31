/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Wave experiment E3: WebKit's main RunLoop nested in GNUstep's NSRunLoop the
 * way Chromium's MessagePumpKqueue nests under CFRunLoop: NSRunLoop watches ONE
 * descriptor (the kqueue) in every mode the UI uses; when it turns readable the
 * watcher runs one non-blocking pass. Timers ride inside the kqueue
 * (EVFILT_TIMER), so there is no NSTimer and no 120 Hz poll (GSWebRunLoop.m).
 */

#import <Foundation/Foundation.h>
#include "EventPump.h"
#include <deque>
#include <mutex>
#include <thread>
#include <unistd.h>

static EventPump *sPump;
static std::mutex sLock;
static std::deque<std::function<void()>> sTasks;
static int sPasses, sEmptyPasses;

static void post(std::function<void()> f)
{
    {
        std::lock_guard<std::mutex> g(sLock);
        sTasks.push_back(std::move(f));
    }
    sPump->wakeUp();
}

@interface PumpWatcher : NSObject <RunLoopEvents>
@end
@implementation PumpWatcher
- (void)receivedEvent:(void *)data type:(RunLoopEventType)type extra:(void *)extra forMode:(NSString *)mode
{
    (void)data; (void)type; (void)extra; (void)mode;
    ++sPasses;
    if (!sPump->dispatch(0))
        ++sEmptyPasses;
}
@end

extern "C" int main(int argc, char** argv)
{
    (void)argc; (void)argv;
    @autoreleasepool {
        EventPump pump;
        sPump = &pump;
        pump.onWakeUp = [] {
            std::deque<std::function<void()>> batch;
            {
                std::lock_guard<std::mutex> g(sLock);
                batch.swap(sTasks);
            }
            for (auto& t : batch)
                t();
        };

        NSRunLoop *loop = [NSRunLoop currentRunLoop];
        PumpWatcher *watcher = [[PumpWatcher alloc] init];
        NSArray *modes = @[ NSDefaultRunLoopMode, @"NSModalPanelRunLoopMode", @"NSEventTrackingRunLoopMode" ];
        for (NSString *mode in modes)
            [loop addEvent:(void *)(intptr_t)pump.pollable() type:ET_RDESC watcher:watcher forMode:mode];

        // 1. timers through the kqueue: 20 x 25 ms, re-armed from the callback
        int ticks = 0;
        std::vector<double> lateness;
        uint64_t due = EventPump::nowNs() + 25'000'000ull;
        pump.onTimer = [&] {
            lateness.push_back((EventPump::nowNs() - due) / 1e6);
            if (++ticks < 20) {
                due += 25'000'000ull;
                pump.setTimer(due);
            }
        };
        pump.setTimer(due);

        // 2. cross-thread tasks while timers run
        std::atomic<int> executed { 0 };
        std::vector<double> wakeLatency;
        std::mutex wl;
        std::thread poster([&] {
            for (int i = 0; i < 200; ++i) {
                uint64_t sent = EventPump::nowNs();
                post([&, sent] {
                    std::lock_guard<std::mutex> g(wl);
                    wakeLatency.push_back((EventPump::nowNs() - sent) / 1e3);
                    ++executed;
                });
                usleep(2000);
            }
        });

        // 3. a watched pipe (stands in for the IPC socket / a fence fd)
        int p[2];
        pipe(p);
        int bytes = 0;
        pump.watch(p[0], EventPump::Read, [&](int fd, unsigned) { char c; if (read(fd, &c, 1) == 1) ++bytes; });
        std::thread writer([&] { for (int i = 0; i < 50; ++i) { write(p[1], "x", 1); usleep(5000); } });

        // Alternate modes like a menu or a modal panel would.
        NSDate *end = [NSDate dateWithTimeIntervalSinceNow:3.0];
        int turn = 0;
        while ((ticks < 20 || executed < 200 || bytes < 50) && [end timeIntervalSinceNow] > 0) {
            NSString *mode = modes[(turn++ / 50) % modes.count];
            [loop runMode:mode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
        poster.join();
        writer.join();

        std::sort(lateness.begin(), lateness.end());
        std::sort(wakeLatency.begin(), wakeLatency.end());
        printf("NSRunLoop nesting: timers %d/20, tasks %d/200, pipe bytes %d/50, passes %d (empty %d)\n", ticks, executed.load(), bytes, sPasses, sEmptyPasses);
        if (!lateness.empty())
            printf("  timer lateness via NSRunLoop: median %.2f ms, max %.2f ms\n", lateness[lateness.size() / 2], lateness.back());
        if (!wakeLatency.empty())
            printf("  cross-thread task latency via NSRunLoop: median %.1f us, p90 %.1f us, max %.1f us\n", wakeLatency[wakeLatency.size() / 2], wakeLatency[wakeLatency.size() * 9 / 10], wakeLatency.back());

        // 4. a mode that does NOT carry the watcher must not run WebKit work
        int before = executed;
        post([&] { ++executed; });
        [loop runMode:@"SomeOtherMode" beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        bool silentInOtherMode = executed == before;
        [loop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        printf("  unregistered mode stays silent: %s; default mode then runs it: %s\n", silentInOtherMode ? "yes" : "NO", executed == before + 1 ? "yes" : "NO");
        bool ok = ticks == 20 && executed == 201 && bytes == 50 && silentInOtherMode;
        printf(ok ? "NEST OK\n" : "NEST FAILED\n");
        return ok ? 0 : 1;
    }
}
