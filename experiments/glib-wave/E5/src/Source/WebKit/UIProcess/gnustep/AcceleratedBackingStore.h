/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): UIProcess/wpe/AcceleratedBackingStore without WPEView
 * and WPEBuffer. Same IPC receiver (AcceleratedBackingStore.messages.in);
 * buffers are WKGNUstepBuffer structs handed to the embedder.
 */

#pragma once

#include "FenceMonitorGNUstep.h"
#include "MessageReceiver.h"
#include "RendererBufferDescription.h"
#include "RendererBufferIdentifier.h"
#include "WKGNUstepView.h"
#include <WebCore/DMABufBufferAttributes.h>
#include <WebCore/IntRect.h>
#include <WebCore/ShareableBitmap.h>
#include <wtf/HashMap.h>
#include <wtf/RefCounted.h>
#include <wtf/TZoneMalloc.h>
#include <wtf/unix/UnixFileDescriptor.h>

namespace WKGNUstep {
class View;
}

namespace WebKit {

class ViewSnapshot;
class WebPageProxy;
class WebProcessProxy;

class AcceleratedBackingStore final : public IPC::MessageReceiver, public RefCounted<AcceleratedBackingStore> {
    WTF_MAKE_TZONE_ALLOCATED(AcceleratedBackingStore);
    WTF_MAKE_NONCOPYABLE(AcceleratedBackingStore);
public:
    using Rects = Vector<WebCore::IntRect, 1>;

    static Ref<AcceleratedBackingStore> create(WebPageProxy&, WKGNUstep::View&);
    ~AcceleratedBackingStore();

    void ref() const final { RefCounted::ref(); }
    void deref() const final { RefCounted::deref(); }

    void updateSurfaceID(uint64_t);
    void bufferRendered(uint64_t bufferID);
    void releaseBuffer(uint64_t bufferID, UnixFileDescriptor&& releaseFence);
    std::expected<Ref<ViewSnapshot>, String> takeSnapshot(std::optional<WebCore::IntRect>&&);
    RendererBufferDescription bufferDescription() const;

private:
    AcceleratedBackingStore(WebPageProxy&, WKGNUstep::View&);

    struct Buffer {
        WTF_MAKE_TZONE_ALLOCATED(Buffer);
    public:
        WKGNUstepBuffer info { };
        Vector<UnixFileDescriptor> fds;           // dmabuf planes, owned here
        RefPtr<WebCore::ShareableBitmap> bitmap;  // shared memory, mapped here
    };

    // IPC::MessageReceiver.
    void didReceiveMessage(IPC::Connection&, IPC::Decoder&) override;

    void didCreateDMABufBuffer(RendererBufferIdentifier, WebCore::DMABufBufferAttributes&&, RendererBufferFormat::Usage);
    void didCreateSHMBuffer(RendererBufferIdentifier, WebCore::ShareableBitmapHandle&&);
    void didChangeBufferConfiguration(uint32_t bufferCount);
    void didDestroyBuffer(RendererBufferIdentifier);
    void frame(RendererBufferIdentifier, Rects&&, WTF::UnixFileDescriptor&&);
    void frameDone();
    void renderPendingBuffer(UnixFileDescriptor&& renderingFence);
    void discardBuffer(RendererBufferIdentifier);
    void addBuffer(RendererBufferIdentifier, std::unique_ptr<Buffer>&&);
    void notifyBufferConfigurationIfNeeded();

    WeakPtr<WebPageProxy> m_webPage;
    WKGNUstep::View& m_view;
    FenceMonitorGNUstep m_fenceMonitor;
    uint64_t m_surfaceID { 0 };
    WeakPtr<WebProcessProxy> m_legacyMainFrameProcess;
    std::optional<RendererBufferIdentifier> m_pendingBuffer;
    std::optional<RendererBufferIdentifier> m_committedBuffer;
    Rects m_pendingDamageRects;
    HashMap<RendererBufferIdentifier, std::unique_ptr<Buffer>> m_buffers;
    std::optional<unsigned> m_targetBufferCount;
    bool m_embedderWaitsOnFences { false };
};

} // namespace WebKit
