/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "EventPump.h"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

#if defined(__FreeBSD__) || defined(__APPLE__) || defined(__NetBSD__) || defined(__OpenBSD__) || defined(__DragonFly__)
#define PUMP_KQUEUE 1
#include <sys/event.h>
#else
#define PUMP_EPOLL 1
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#endif

#if PUMP_KQUEUE
static constexpr uintptr_t kWakeUpIdent = 0x57414b45; // EVFILT_USER ident
static constexpr uintptr_t kTimerIdent = 0x54494d52;  // EVFILT_TIMER ident
#endif

uint64_t EventPump::nowNs()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

EventPump::EventPump()
{
#if PUMP_KQUEUE
    m_queue = kqueue();
    if (m_queue < 0)
        return;
    fcntl(m_queue, F_SETFD, FD_CLOEXEC);
    struct kevent ev;
    EV_SET(&ev, kWakeUpIdent, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, nullptr);
    if (kevent(m_queue, &ev, 1, nullptr, 0, nullptr) < 0) {
        close(m_queue);
        m_queue = -1;
    }
#else
    m_queue = epoll_create1(EPOLL_CLOEXEC);
    m_eventFD = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    m_timerFD = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (m_queue < 0 || m_eventFD < 0 || m_timerFD < 0) {
        m_queue = -1;
        return;
    }
    struct epoll_event ev { };
    ev.events = EPOLLIN;
    ev.data.fd = m_eventFD;
    epoll_ctl(m_queue, EPOLL_CTL_ADD, m_eventFD, &ev);
    ev.data.fd = m_timerFD;
    epoll_ctl(m_queue, EPOLL_CTL_ADD, m_timerFD, &ev);
#endif
}

EventPump::~EventPump()
{
#if PUMP_EPOLL
    if (m_eventFD >= 0)
        close(m_eventFD);
    if (m_timerFD >= 0)
        close(m_timerFD);
#endif
    if (m_queue >= 0)
        close(m_queue);
}

bool EventPump::watch(int fd, unsigned events, FDCallback&& callback)
{
    unwatch(fd);
#if PUMP_KQUEUE
    struct kevent ev[2];
    int n = 0;
    if (events & Read)
        EV_SET(&ev[n++], fd, EVFILT_READ, EV_ADD, 0, 0, nullptr);
    if (events & Write)
        EV_SET(&ev[n++], fd, EVFILT_WRITE, EV_ADD, 0, 0, nullptr);
    if (kevent(m_queue, ev, n, nullptr, 0, nullptr) < 0)
        return false;
#else
    struct epoll_event ev { };
    ev.events = ((events & Read) ? EPOLLIN : 0) | ((events & Write) ? EPOLLOUT : 0);
    ev.data.fd = fd;
    if (epoll_ctl(m_queue, EPOLL_CTL_ADD, fd, &ev) < 0)
        return false;
#endif
    m_watches[fd] = { events, std::make_shared<FDCallback>(std::move(callback)) };
    return true;
}

void EventPump::unwatch(int fd)
{
    auto it = m_watches.find(fd);
    if (it == m_watches.end())
        return;
#if PUMP_KQUEUE
    struct kevent ev[2];
    int n = 0;
    if (it->second.events & Read)
        EV_SET(&ev[n++], fd, EVFILT_READ, EV_DELETE, 0, 0, nullptr);
    if (it->second.events & Write)
        EV_SET(&ev[n++], fd, EVFILT_WRITE, EV_DELETE, 0, 0, nullptr);
    // EV_RECEIPT-less delete: an already-closed fd was removed by the kernel; ignore errors.
    for (int i = 0; i < n; ++i)
        kevent(m_queue, &ev[i], 1, nullptr, 0, nullptr);
#else
    epoll_ctl(m_queue, EPOLL_CTL_DEL, fd, nullptr);
#endif
    m_watches.erase(it);
}

void EventPump::setTimer(uint64_t deadlineNs)
{
    if (deadlineNs == m_deadline)
        return;
    m_deadline = deadlineNs;
#if PUMP_KQUEUE
    struct kevent ev;
    if (!deadlineNs) {
        EV_SET(&ev, kTimerIdent, EVFILT_TIMER, EV_DELETE, 0, 0, nullptr);
        kevent(m_queue, &ev, 1, nullptr, 0, nullptr);
        return;
    }
    uint64_t now = nowNs();
    int64_t delta = deadlineNs > now ? int64_t(deadlineNs - now) : 1;
    // NOTE_NSECONDS is relative; FreeBSD 13+ also has NOTE_ABSTIME but on
    // CLOCK_REALTIME, which jumps with the wall clock, so stay relative.
    EV_SET(&ev, kTimerIdent, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_NSECONDS, delta, nullptr);
    kevent(m_queue, &ev, 1, nullptr, 0, nullptr);
#else
    struct itimerspec spec { };
    if (deadlineNs) {
        spec.it_value.tv_sec = deadlineNs / 1000000000ull;
        spec.it_value.tv_nsec = deadlineNs % 1000000000ull;
    }
    timerfd_settime(m_timerFD, deadlineNs ? TFD_TIMER_ABSTIME : 0, &spec, nullptr);
#endif
}

void EventPump::wakeUp()
{
    // Coalesce: one kernel call per batch of wake-ups.
    if (m_wakeUpPending.exchange(true))
        return;
#if PUMP_KQUEUE
    struct kevent ev;
    EV_SET(&ev, kWakeUpIdent, EVFILT_USER, 0, NOTE_TRIGGER, 0, nullptr);
    kevent(m_queue, &ev, 1, nullptr, 0, nullptr);
#else
    uint64_t one = 1;
    (void)!write(m_eventFD, &one, sizeof(one));
#endif
}

int EventPump::dispatch(int timeoutMs)
{
    constexpr int kMax = 32;
    int ran = 0;
#if PUMP_KQUEUE
    struct kevent events[kMax];
    struct timespec ts, *tsp = nullptr;
    if (timeoutMs >= 0) {
        ts.tv_sec = timeoutMs / 1000;
        ts.tv_nsec = (timeoutMs % 1000) * 1000000l;
        tsp = &ts;
    }
    int n = kevent(m_queue, nullptr, 0, events, kMax, tsp);
    if (n < 0)
        return errno == EINTR ? 0 : -1;
    for (int i = 0; i < n; ++i) {
        auto& ev = events[i];
        if (ev.filter == EVFILT_USER) {
            m_wakeUpPending = false;
            if (onWakeUp)
                onWakeUp();
            ++ran;
        } else if (ev.filter == EVFILT_TIMER) {
            m_deadline = 0;
            if (onTimer)
                onTimer();
            ++ran;
        } else {
            int fd = int(ev.ident);
            auto it = m_watches.find(fd);
            if (it == m_watches.end())
                continue; // unwatched by an earlier callback in this batch
            auto callback = it->second.callback; // keep alive if unwatched inside
            unsigned what = ev.filter == EVFILT_READ ? Read : Write;
            (*callback)(fd, what);
            ++ran;
        }
    }
#else
    struct epoll_event events[kMax];
    int n = epoll_wait(m_queue, events, kMax, timeoutMs);
    if (n < 0)
        return errno == EINTR ? 0 : -1;
    for (int i = 0; i < n; ++i) {
        int fd = events[i].data.fd;
        if (fd == m_eventFD) {
            uint64_t v;
            (void)!read(m_eventFD, &v, sizeof(v));
            m_wakeUpPending = false;
            if (onWakeUp)
                onWakeUp();
            ++ran;
        } else if (fd == m_timerFD) {
            uint64_t v;
            (void)!read(m_timerFD, &v, sizeof(v));
            m_deadline = 0;
            if (onTimer)
                onTimer();
            ++ran;
        } else {
            auto it = m_watches.find(fd);
            if (it == m_watches.end())
                continue;
            auto callback = it->second.callback;
            unsigned what = (events[i].events & (EPOLLIN | EPOLLHUP | EPOLLERR)) ? Read : Write;
            (*callback)(fd, what);
            ++ran;
        }
    }
#endif
    return ran;
}
