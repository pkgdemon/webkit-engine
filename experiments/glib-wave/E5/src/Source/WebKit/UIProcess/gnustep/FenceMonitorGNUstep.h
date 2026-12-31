/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): UIProcess/glib/FenceMonitor without a GSource. Waits
 * for a sync_file fence on a WorkQueue thread with poll(2) and calls back on
 * the main RunLoop. With G1's RunLoop fd watching this becomes a watch on the
 * main loop (no thread); the interface stays.
 */

#pragma once

#include <wtf/Function.h>
#include <wtf/WorkQueue.h>
#include <wtf/unix/UnixFileDescriptor.h>

namespace WebKit {

class FenceMonitorGNUstep {
    WTF_MAKE_NONCOPYABLE(FenceMonitorGNUstep);
public:
    explicit FenceMonitorGNUstep(Function<void()>&&);
    ~FenceMonitorGNUstep();

    void addFileDescriptor(WTF::UnixFileDescriptor&&);
    bool hasFileDescriptor() const { return m_waiting; }

private:
    Function<void()> m_callback;
    RefPtr<WorkQueue> m_queue;
    uint64_t m_generation { 0 };
    bool m_waiting { false };
    std::shared_ptr<bool> m_alive { std::make_shared<bool>(true) };
};

} // namespace WebKit
