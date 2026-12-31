/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5). Derived from UIProcess/wpe/AcceleratedBackingStore.cpp
 * (Igalia, BSD-2-Clause): same message handling, no GObject.
 */

#include "config.h"
#include "AcceleratedBackingStore.h"

#include "AcceleratedBackingStoreMessages.h"
#include "AcceleratedSurfaceMessages.h"
#include "ViewGNUstep.h"
#include "ViewSnapshotStore.h"
#include "WebPageProxy.h"
#include "WebProcessProxy.h"
#include <WebCore/ShareableBitmap.h>
#include <wtf/TZoneMallocInlines.h>

#if USE(LIBDRM)
#include <drm_fourcc.h>
#endif

WTF_IGNORE_WARNINGS_IN_THIRD_PARTY_CODE_BEGIN
#include <skia/core/SkColorSpace.h>
#include <skia/core/SkImage.h>
#include <skia/core/SkPixmap.h>
WTF_IGNORE_WARNINGS_IN_THIRD_PARTY_CODE_END

namespace WebKit {

WTF_MAKE_TZONE_ALLOCATED_IMPL(AcceleratedBackingStore);
WTF_MAKE_TZONE_ALLOCATED_IMPL(AcceleratedBackingStore::Buffer);

static_assert(sizeof(WebCore::IntRect) == sizeof(WKGNUstepRect));

Ref<AcceleratedBackingStore> AcceleratedBackingStore::create(WebPageProxy& webPage, WKGNUstep::View& view)
{
    return adoptRef(*new AcceleratedBackingStore(webPage, view));
}

AcceleratedBackingStore::AcceleratedBackingStore(WebPageProxy& webPage, WKGNUstep::View& view)
    : m_webPage(webPage)
    , m_view(view)
    , m_fenceMonitor([this] {
        if (m_webPage && m_pendingBuffer)
            renderPendingBuffer({ });
    })
    , m_legacyMainFrameProcess(webPage.legacyMainFrameProcess())
{
}

AcceleratedBackingStore::~AcceleratedBackingStore()
{
    updateSurfaceID(0);
}

void AcceleratedBackingStore::updateSurfaceID(uint64_t surfaceID)
{
    if (m_surfaceID == surfaceID)
        return;

    if (m_surfaceID) {
        if (auto id = std::exchange(m_pendingBuffer, std::nullopt)) {
            discardBuffer(*id);
            m_pendingDamageRects = { };
        }
        for (auto& buffer : m_buffers.values()) {
            if (m_view.client().bufferDestroyed)
                m_view.client().bufferDestroyed(m_view.toAPI(), &buffer->info, m_view.client().base.clientInfo);
        }
        m_buffers.clear();
        m_committedBuffer = std::nullopt;
        if (RefPtr process = m_legacyMainFrameProcess.get())
            process->removeMessageReceiver(Messages::AcceleratedBackingStore::messageReceiverName(), m_surfaceID);
    }

    m_surfaceID = surfaceID;
    if (m_surfaceID && m_webPage) {
        m_legacyMainFrameProcess = m_webPage->legacyMainFrameProcess();
        protect(*m_legacyMainFrameProcess)->addMessageReceiver(Messages::AcceleratedBackingStore::messageReceiverName(), m_surfaceID, *this);
    }
}

void AcceleratedBackingStore::didChangeBufferConfiguration(uint32_t bufferCount)
{
    m_targetBufferCount = bufferCount;
}

void AcceleratedBackingStore::notifyBufferConfigurationIfNeeded()
{
    if (!m_targetBufferCount || *m_targetBufferCount != m_buffers.size())
        return;
    m_targetBufferCount.reset();

    if (!m_view.client().buffersChanged)
        return;
    Vector<WKGNUstepBuffer*, 4> buffers;
    for (auto& buffer : m_buffers.values())
        buffers.append(&buffer->info);
    m_view.client().buffersChanged(m_view.toAPI(), buffers.mutableSpan().data(), buffers.size(), m_view.client().base.clientInfo);
}

void AcceleratedBackingStore::addBuffer(RendererBufferIdentifier id, std::unique_ptr<Buffer>&& buffer)
{
    buffer->info.identifier = id.toUInt64();
    m_buffers.set(id, WTF::move(buffer));
    notifyBufferConfigurationIfNeeded();
}

void AcceleratedBackingStore::didCreateDMABufBuffer(RendererBufferIdentifier id, WebCore::DMABufBufferAttributes&& attributes, RendererBufferFormat::Usage usage)
{
    if (attributes.fds.size() > kWKGNUstepBufferMaxPlanes)
        return;

    auto buffer = makeUnique<Buffer>();
    auto& info = buffer->info;
    info.type = kWKGNUstepBufferDMABuf;
    info.width = attributes.size.width();
    info.height = attributes.size.height();
    info.fourcc = attributes.fourcc.value;
    info.modifier = attributes.modifier;
    info.usage = static_cast<uint32_t>(usage);
    info.planeCount = attributes.fds.size();
    for (size_t i = 0; i < attributes.fds.size(); ++i) {
        info.fds[i] = attributes.fds[i].value();
        info.offsets[i] = attributes.offsets[i];
        info.strides[i] = attributes.strides[i];
    }
    buffer->fds = WTF::move(attributes.fds);
    addBuffer(id, WTF::move(buffer));
}

void AcceleratedBackingStore::didCreateSHMBuffer(RendererBufferIdentifier id, WebCore::ShareableBitmap::Handle&& handle)
{
    RefPtr bitmap = WebCore::ShareableBitmap::create(WTF::move(handle), WebCore::SharedMemory::Protection::ReadOnly);
    if (!bitmap)
        return;

    auto buffer = makeUnique<Buffer>();
    auto& info = buffer->info;
    info.type = kWKGNUstepBufferSharedMemory;
    info.width = bitmap->size().width();
    info.height = bitmap->size().height();
#if USE(LIBDRM)
    info.fourcc = DRM_FORMAT_ARGB8888;
#endif
    info.data = bitmap->span().data();
    info.size = bitmap->span().size();
    info.stride = bitmap->bytesPerRow();
    buffer->bitmap = WTF::move(bitmap);
    addBuffer(id, WTF::move(buffer));
}

void AcceleratedBackingStore::didDestroyBuffer(RendererBufferIdentifier id)
{
    if (auto buffer = m_buffers.take(id)) {
        if (m_view.client().bufferDestroyed)
            m_view.client().bufferDestroyed(m_view.toAPI(), &buffer->info, m_view.client().base.clientInfo);
    }
    if (m_committedBuffer == id)
        m_committedBuffer = std::nullopt;
    notifyBufferConfigurationIfNeeded();
}

void AcceleratedBackingStore::frame(RendererBufferIdentifier id, Rects&& damageRects, WTF::UnixFileDescriptor&& renderingFence)
{
    ASSERT(!m_pendingBuffer);
    if (!m_buffers.contains(id)) {
        frameDone();
        return;
    }

    m_pendingBuffer = id;
    m_pendingDamageRects = WTF::move(damageRects);
    // Explicit sync: the embedder (libs-back / WindowServer) waits on the fence.
    // Implicit: wait here, off the main thread, then hand the buffer over.
    if (m_embedderWaitsOnFences)
        renderPendingBuffer(WTF::move(renderingFence));
    else
        m_fenceMonitor.addFileDescriptor(WTF::move(renderingFence));
}

void AcceleratedBackingStore::renderPendingBuffer(UnixFileDescriptor&& renderingFence)
{
    auto id = *std::exchange(m_pendingBuffer, std::nullopt);
    auto* buffer = m_buffers.get(id);
    auto damage = std::exchange(m_pendingDamageRects, { });
    if (!buffer || !m_view.client().renderBuffer) {
        discardBuffer(id);
        return;
    }

    const auto* rects = !damage.isEmpty() ? reinterpret_cast<const WKGNUstepRect*>(damage.span().data()) : nullptr;
    if (m_view.client().renderBuffer(m_view.toAPI(), &buffer->info, rects, damage.size(), renderingFence.release(), m_view.client().base.clientInfo))
        m_committedBuffer = id;
    else
        discardBuffer(id);
}

void AcceleratedBackingStore::bufferRendered(uint64_t)
{
    frameDone();
}

void AcceleratedBackingStore::releaseBuffer(uint64_t bufferID, UnixFileDescriptor&& releaseFence)
{
    auto id = RendererBufferIdentifier(bufferID);
    if (!m_buffers.contains(id))
        return;
    if (RefPtr process = m_legacyMainFrameProcess.get())
        process->send(Messages::AcceleratedSurface::ReleaseBuffer(id, WTF::move(releaseFence)), m_surfaceID);
}

void AcceleratedBackingStore::discardBuffer(RendererBufferIdentifier id)
{
    RefPtr process = m_legacyMainFrameProcess.get();
    if (!process)
        return;
    if (m_buffers.contains(id))
        process->send(Messages::AcceleratedSurface::DiscardBuffer(id), m_surfaceID);
    else
        frameDone();
}

void AcceleratedBackingStore::frameDone()
{
    if (RefPtr process = m_legacyMainFrameProcess.get())
        process->send(Messages::AcceleratedSurface::FrameDone(), m_surfaceID);
}

std::expected<Ref<ViewSnapshot>, String> AcceleratedBackingStore::takeSnapshot(std::optional<WebCore::IntRect>&& clipRect)
{
    auto id = m_committedBuffer ? m_committedBuffer : m_pendingBuffer;
    auto* buffer = id ? m_buffers.get(*id) : nullptr;
    if (!buffer)
        return makeUnexpected("No buffer to create snapshot from"_s);
    // Shared memory only in the experiment; dmabuf readback needs an EGL import
    // (what wpe_buffer_import_to_pixels did inside WPEPlatform): ~80 more lines.
    if (!buffer->bitmap)
        return makeUnexpected("dmabuf snapshots need an EGL readback"_s);
    auto info = SkImageInfo::Make(buffer->info.width, buffer->info.height, kBGRA_8888_SkColorType, kPremul_SkAlphaType, SkColorSpace::MakeSRGB());
    SkPixmap pixmap(info, buffer->info.data, buffer->info.stride);
    if (clipRect) {
        SkPixmap clipped;
        if (!pixmap.extractSubset(&clipped, SkIRect::MakeXYWH(clipRect->x(), clipRect->y(), clipRect->width(), clipRect->height())))
            return makeUnexpected("Failed to extract clipped snapshot"_s);
        pixmap = clipped;
    }
    auto image = SkImages::RasterFromPixmapCopy(pixmap);
    if (!image)
        return makeUnexpected("Failed to create snapshot image"_s);
    return { ViewSnapshot::create(WTF::move(image)) };
}

RendererBufferDescription AcceleratedBackingStore::bufferDescription() const
{
    RendererBufferDescription description;
    auto id = m_committedBuffer ? m_committedBuffer : m_pendingBuffer;
    auto* buffer = id ? m_buffers.get(*id) : nullptr;
    if (!buffer)
        return description;
    description.type = buffer->info.type == kWKGNUstepBufferDMABuf ? RendererBufferDescription::Type::DMABuf : RendererBufferDescription::Type::SharedMemory;
    description.fourcc = buffer->info.fourcc;
    description.modifier = buffer->info.modifier;
    description.usage = static_cast<RendererBufferFormat::Usage>(buffer->info.usage);
    return description;
}

} // namespace WebKit
