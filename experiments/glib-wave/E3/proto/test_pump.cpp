/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Unit tests for EventPump: fd watch, timer, cross-thread wake-up, removal
 * inside a callback, and "pollable": the queue fd itself turns readable for a
 * foreign loop when anything is pending (the NSRunLoop nesting contract).
 */

#include "EventPump.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <sys/socket.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <poll.h>
#include <thread>
#include <unistd.h>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static bool readable(int fd, int timeoutMs)
{
    struct pollfd p { fd, POLLIN, 0 };
    return poll(&p, 1, timeoutMs) == 1 && (p.revents & POLLIN);
}

static void testFDWatch()
{
    EventPump pump;
    CHECK(pump.valid());
    int p[2];
    CHECK(!pipe(p));
    int hits = 0;
    pump.watch(p[0], EventPump::Read, [&](int fd, unsigned ev) {
        char c;
        CHECK(ev == EventPump::Read);
        CHECK(read(fd, &c, 1) == 1);
        ++hits;
    });
    CHECK(pump.dispatch(0) == 0);
    (void)!write(p[1], "x", 1);
    CHECK(pump.dispatch(100) == 1);
    CHECK(hits == 1);
    // level-triggered: two bytes, one dispatch reads one, the next sees the other
    (void)!write(p[1], "yz", 2);
    pump.dispatch(100);
    pump.dispatch(100);
    CHECK(hits == 3);
    // unwatch from inside the callback, with data still pending
    (void)!write(p[1], "ab", 2);
    pump.watch(p[0], EventPump::Read, [&](int fd, unsigned) {
        char c;
        (void)!read(fd, &c, 1);
        ++hits;
        pump.unwatch(fd);
    });
    pump.dispatch(100);
    CHECK(pump.dispatch(20) == 0);
    CHECK(hits == 4);
    close(p[0]);
    close(p[1]);
    printf("fd watch: ok\n");
}

static void testTimer()
{
    EventPump pump;
    int fired = 0;
    uint64_t firedAt = 0;
    pump.onTimer = [&] { ++fired; firedAt = EventPump::nowNs(); };
    uint64_t start = EventPump::nowNs();
    pump.setTimer(start + 30'000'000ull); // 30 ms
    while (!fired)
        pump.dispatch(-1);
    double ms = (firedAt - start) / 1e6;
    printf("timer: asked 30 ms, fired after %.2f ms\n", ms);
    CHECK(ms >= 29.5); // upper bound depends on load: reported, not checked
    // re-arm earlier, then later: the last call wins
    fired = 0;
    start = EventPump::nowNs();
    pump.setTimer(start + 5'000'000ull);
    pump.setTimer(start + 15'000'000ull);
    while (!fired)
        pump.dispatch(-1);
    ms = (firedAt - start) / 1e6;
    CHECK(ms >= 14.5);
    // disarm
    fired = 0;
    pump.setTimer(EventPump::nowNs() + 5'000'000ull);
    pump.setTimer(0);
    CHECK(pump.dispatch(30) == 0);
    CHECK(!fired);
    // past deadline fires immediately
    pump.setTimer(EventPump::nowNs() - 1000);
    CHECK(pump.dispatch(500) == 1 && fired == 1);
    printf("timer re-arm/disarm/past: ok\n");
}

// A RunLoop-like owner: task queue + wake-up, as RunLoopGeneric would wire it.
struct MiniRunLoop {
    EventPump pump;
    std::mutex lock;
    std::deque<std::function<void()>> tasks;
    bool stop = false;
    MiniRunLoop()
    {
        pump.onWakeUp = [this] { drain(); };
    }
    void dispatchTask(std::function<void()>&& f)
    {
        {
            std::lock_guard<std::mutex> g(lock);
            tasks.push_back(std::move(f));
        }
        pump.wakeUp();
    }
    void drain()
    {
        std::deque<std::function<void()>> batch;
        {
            std::lock_guard<std::mutex> g(lock);
            batch.swap(tasks);
        }
        for (auto& t : batch)
            t();
    }
    void run()
    {
        while (!stop)
            pump.dispatch(-1);
    }
};

static void testCrossThreadWakeUp()
{
    MiniRunLoop loop;
    constexpr int kThreads = 4, kPerThread = 25000;
    std::atomic<int> done { 0 };
    int executed = 0;
    std::vector<std::thread> threads;
    uint64_t start = EventPump::nowNs();
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < kPerThread; ++i)
                loop.dispatchTask([&] { ++executed; });
            if (++done == kThreads)
                loop.dispatchTask([&] { loop.stop = true; });
        });
    }
    loop.run();
    for (auto& t : threads)
        t.join();
    double ms = (EventPump::nowNs() - start) / 1e6;
    printf("cross-thread: %d tasks from %d threads in %.1f ms\n", executed, kThreads, ms);
    CHECK(executed == kThreads * kPerThread);

    // latency: one wake-up from an idle loop
    MiniRunLoop idle;
    std::vector<double> lat;
    for (int i = 0; i < 200; ++i) {
        uint64_t sent = 0, got = 0;
        std::thread poster([&] {
            usleep(200);
            sent = EventPump::nowNs();
            idle.dispatchTask([&] { got = EventPump::nowNs(); });
        });
        while (!got)
            idle.pump.dispatch(-1);
        poster.join();
        lat.push_back((got - sent) / 1e3);
    }
    std::sort(lat.begin(), lat.end());
    printf("wake-up latency idle->run (200 samples): median %.1f us, p90 %.1f us, p99 %.1f us, max %.1f us\n", lat[lat.size() / 2], lat[lat.size() * 90 / 100], lat[lat.size() * 99 / 100], lat.back());
}

// Baseline: today's RunLoopGeneric wakes with a Condition (populateTasks waitUntil).
static void testConditionBaseline()
{
    std::mutex m;
    std::condition_variable cv;
    bool pending = false;
    std::vector<double> lat;
    for (int i = 0; i < 200; ++i) {
        uint64_t sent = 0;
        std::thread poster([&] {
            usleep(200);
            std::lock_guard<std::mutex> g(m);
            sent = EventPump::nowNs();
            pending = true;
            cv.notify_one();
        });
        std::unique_lock<std::mutex> l(m);
        cv.wait(l, [&] { return pending; });
        uint64_t got = EventPump::nowNs();
        pending = false;
        l.unlock();
        poster.join();
        lat.push_back((got - sent) / 1e3);
    }
    std::sort(lat.begin(), lat.end());
    printf("baseline condition-variable wake (200 samples): median %.1f us, p90 %.1f us, p99 %.1f us, max %.1f us\n", lat[lat.size() / 2], lat[lat.size() * 90 / 100], lat[lat.size() * 99 / 100], lat.back());
}

static void testPollable()
{
    // The nesting contract: a foreign loop polls pump.pollable() and calls
    // dispatch(0) when it is readable. Each source must make it readable.
    EventPump pump;
    int fired = 0, woke = 0, fdHits = 0;
    pump.onTimer = [&] { ++fired; };
    pump.onWakeUp = [&] { ++woke; };
    int p[2];
    CHECK(!pipe(p));
    pump.watch(p[0], EventPump::Read, [&](int fd, unsigned) { char c; (void)!read(fd, &c, 1); ++fdHits; });

    CHECK(!readable(pump.pollable(), 0));
    pump.setTimer(EventPump::nowNs() + 10'000'000ull);
    CHECK(!readable(pump.pollable(), 2));
    CHECK(readable(pump.pollable(), 100)); // timer expiry wakes the outer poll
    CHECK(pump.dispatch(0) == 1 && fired == 1);
    CHECK(!readable(pump.pollable(), 0));

    std::thread t([&] { usleep(5000); pump.wakeUp(); });
    CHECK(readable(pump.pollable(), 200)); // another thread's wake-up
    t.join();
    CHECK(pump.dispatch(0) == 1 && woke == 1);
    CHECK(!readable(pump.pollable(), 0));

    (void)!write(p[1], "q", 1);
    CHECK(readable(pump.pollable(), 100)); // a watched socket
    CHECK(pump.dispatch(0) == 1 && fdHits == 1);
    // kqueue keeps a level-triggered knote queued until the next kevent() scan
    // re-checks it: the queue fd can look readable once more after the data was
    // read. The foreign loop then runs one empty dispatch(0), which clears it.
    if (readable(pump.pollable(), 0)) {
        printf("pollable: one spurious readiness after a drained fd (expected on kqueue)\n");
        CHECK(pump.dispatch(0) == 0);
    }
    CHECK(!readable(pump.pollable(), 0));
    close(p[0]);
    close(p[1]);
    printf("pollable (nesting contract): ok\n");
}

static void testSocketPairIPC()
{
    // What IPC::Connection needs: SOCK_SEQPACKET with SCM_RIGHTS, watched on a
    // connection-queue thread; the reply comes back to the main loop by wake-up.
    MiniRunLoop main;
    MiniRunLoop connQueue;
    int sv[2];
    CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv));
    int received = 0;
    std::thread queueThread([&] {
        connQueue.pump.watch(sv[1], EventPump::Read, [&](int fd, unsigned) {
            char buf[256];
            ssize_t n;
            while ((n = recv(fd, buf, sizeof buf, MSG_DONTWAIT)) > 0) {
                main.dispatchTask([&received] { ++received; });
            }
        });
        connQueue.run();
    });
    for (int i = 0; i < 1000; ++i)
        CHECK(send(sv[0], "message", 7, MSG_EOR) == 7);
    while (received < 1000)
        main.pump.dispatch(100);
    connQueue.dispatchTask([&] { connQueue.stop = true; });
    queueThread.join();
    CHECK(received == 1000);
    close(sv[0]);
    close(sv[1]);
    printf("seqpacket on a queue thread -> main loop: %d messages ok\n", received);
}

int main()
{
    testFDWatch();
    testTimer();
    testCrossThreadWakeUp();
    testConditionBaseline();
    testPollable();
    testSocketPairIPC();
    printf(failures ? "FAILED %d\n" : "ALL OK\n", failures);
    return failures ? 1 : 0;
}
