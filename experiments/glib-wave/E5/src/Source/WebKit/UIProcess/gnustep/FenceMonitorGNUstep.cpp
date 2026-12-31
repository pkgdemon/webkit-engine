/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "config.h"
#include "FenceMonitorGNUstep.h"

#include <poll.h>
#include <wtf/RunLoop.h>

namespace WebKit {

FenceMonitorGNUstep::FenceMonitorGNUstep(Function<void()>&& callback)
    : m_callback(WTF::move(callback))
{
}

FenceMonitorGNUstep::~FenceMonitorGNUstep()
{
    *m_alive = false;
}

static bool isSignalled(int fd, int timeoutMs)
{
    struct pollfd pfd { fd, POLLIN, 0 };
    int r;
    do {
        r = poll(&pfd, 1, timeoutMs);
    } while (r < 0 && errno == EINTR);
    return r != 0 && (pfd.revents & (POLLIN | POLLNVAL | POLLERR));
}

void FenceMonitorGNUstep::addFileDescriptor(UnixFileDescriptor&& fd)
{
    RELEASE_ASSERT(!m_waiting);
    if (!fd || isSignalled(fd.value(), 0)) {
        m_callback();
        return;
    }

    if (!m_queue)
        m_queue = WorkQueue::create("FenceMonitor"_s);
    m_waiting = true;
    auto generation = ++m_generation;
    m_queue->dispatch([this, fd = WTF::move(fd), generation, alive = m_alive] {
        isSignalled(fd.value(), -1);
        RunLoop::mainSingleton().dispatch([this, generation, alive] {
            if (!*alive || generation != m_generation)
                return;
            m_waiting = false;
            m_callback();
        });
    });
}

} // namespace WebKit
