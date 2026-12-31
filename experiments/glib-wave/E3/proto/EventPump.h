/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Wave experiment E3: the event core WTF's generic RunLoop lacks, in the shape
 * RunLoopGeneric.cpp would need. Modelled on Chromium's MessagePumpKqueue
 * (base/message_loop/message_pump_kqueue.cc) and MessagePumpEpoll:
 *
 *   - one kernel queue per loop (kqueue on FreeBSD/NextBSD/macOS, epoll on Linux)
 *   - fd watches (read/write) with callbacks, safe to remove from a callback
 *   - one timer: the next deadline of the loop's timer heap (EVFILT_TIMER / timerfd)
 *   - cross-thread wake-up (EVFILT_USER / eventfd), the only thing other threads touch
 *   - pollable(): the queue fd itself becomes readable when any of the above is
 *     pending, so a foreign loop (NSRunLoop, CFRunLoop, GLib) can watch ONE fd and
 *     call dispatch(0) -- how Chromium nests MessagePumpKqueue under CFRunLoop on
 *     macOS, and how the UI process would nest WebKit's main RunLoop in NSRunLoop.
 *
 * RunLoopGeneric keeps its own timer RedBlackTree and task queue; it would replace
 * `m_readyToRun.waitUntil(m_loopLock, sleepUntil)` with
 * `pump.setTimer(sleepUntil); pump.dispatch(-1)` and wakeUpWithLock() with
 * pump.wakeUp().
 */

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>

class EventPump {
public:
    enum Events : unsigned { Read = 1, Write = 2 };
    using FDCallback = std::function<void(int fd, unsigned events)>;

    EventPump();
    ~EventPump();
    EventPump(const EventPump&) = delete;
    EventPump& operator=(const EventPump&) = delete;

    bool valid() const { return m_queue >= 0; }

    // Loop thread only.
    bool watch(int fd, unsigned events, FDCallback&&);
    void unwatch(int fd);
    // Absolute deadline on CLOCK_MONOTONIC in ns; 0 disarms. One timer per loop:
    // the owner (RunLoop) arms it with its earliest timer.
    void setTimer(uint64_t deadlineNs);
    std::function<void()> onTimer;
    std::function<void()> onWakeUp;

    // Any thread.
    void wakeUp();

    // Waits up to timeoutMs (-1 forever, 0 poll) and runs what is ready.
    // Returns the number of callbacks run.
    int dispatch(int timeoutMs);

    // The fd a foreign run loop watches for readability.
    int pollable() const { return m_queue; }

    static uint64_t nowNs();

private:
    struct Watch {
        unsigned events;
        std::shared_ptr<FDCallback> callback;
    };

    int m_queue { -1 };
#if !defined(__FreeBSD__) && !defined(__APPLE__) && !defined(__NetBSD__) && !defined(__OpenBSD__) && !defined(__DragonFly__)
    int m_timerFD { -1 };
    int m_eventFD { -1 };
#endif
    std::unordered_map<int, Watch> m_watches;
    std::atomic<bool> m_wakeUpPending { false };
    uint64_t m_deadline { 0 };
};
