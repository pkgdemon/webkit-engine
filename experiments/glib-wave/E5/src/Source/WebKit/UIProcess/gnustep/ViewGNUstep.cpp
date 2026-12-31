/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): WKGNUstep::View. Derived in shape from
 * UIProcess/API/wpe/WPEWebView.cpp and WPEWebViewPlatform.cpp (Igalia,
 * BSD-2-Clause): the WPEView signals become C setters, the GObject
 * notify:: handlers become direct calls.
 */

#include "config.h"
#include "ViewGNUstep.h"

#include "APIPageConfiguration.h"
#include "AcceleratedBackingStore.h"
#include "DrawingAreaProxy.h"
#include "EditorState.h"
#include "NativeWebKeyboardEvent.h"
#include "NativeWebMouseEvent.h"
#include "NativeWebWheelEvent.h"
#include "PageClientImplGNUstep.h"
#include "WebEventFactoryGNUstep.h"
#include "WebPageProxy.h"
#include "WebProcessPool.h"
#include <WebCore/Cursor.h>

using namespace WebKit;

namespace WKGNUstep {

View::View(const API::PageConfiguration& configuration)
    : m_pageClient(makeUniqueWithoutRefCountedCheck<PageClientImplGNUstep>(*this))
{
    auto& pool = configuration.processPool();
    lazyInitialize(m_pageProxy, pool.createWebPage(*m_pageClient, configuration.copy()));
    m_backingStore = AcceleratedBackingStore::create(*m_pageProxy, *this);
    m_pageProxy->initializeWebPage(configuration.openedSite(), configuration.initialSandboxFlags(), configuration.initialReferrerPolicy());
}

View::~View()
{
    m_backingStore = nullptr;
    m_pageProxy->close();
}

void View::setClient(const WKGNUstepViewClientBase* client)
{
    m_client = { };
    if (client && !client->version)
        m_client = *reinterpret_cast<const WKGNUstepViewClientV0*>(client);
}

void View::setSize(const WebCore::IntSize& size)
{
    m_size = size;
    if (RefPtr drawingArea = m_pageProxy->drawingArea())
        drawingArea->setSize(size);
}

void View::setDeviceScaleFactor(double scale)
{
    m_pageProxy->setIntrinsicDeviceScaleFactor(scale);
}

void View::setViewState(OptionSet<WebCore::ActivityState> flags, bool on)
{
    auto old = m_viewStateFlags;
    if (on)
        m_viewStateFlags.add(flags);
    else
        m_viewStateFlags.remove(flags);
    if (old != m_viewStateFlags)
        m_pageProxy->activityStateDidChange(flags);
}

void View::setDRMDevice(const char*, const char*)
{
    // Stored by the process pool (WebProcessPoolGNUstep) and sent as
    // WebProcessCreationParameters::drmDevice, as drmMainDevice() does on WPE.
}

void View::setPreferredBufferFormats(uint32_t, std::span<const uint32_t>, std::span<const uint64_t>)
{
    // Kept here, read by WebPageProxyGNUstep::preferredBufferFormats() (USE(GBM) only),
    // then m_pageProxy->preferredBufferFormatsDidChange().
}

void View::updateAcceleratedSurface(uint64_t surfaceID)
{
    if (m_backingStore)
        m_backingStore->updateSurfaceID(surfaceID);
}

void View::bufferRendered(uint64_t bufferID)
{
    if (m_backingStore)
        m_backingStore->bufferRendered(bufferID);
}

void View::releaseBuffer(uint64_t bufferID, int releaseFence)
{
    if (m_backingStore)
        m_backingStore->releaseBuffer(bufferID, UnixFileDescriptor { releaseFence, UnixFileDescriptor::Adopt });
}

std::expected<Ref<ViewSnapshot>, String> View::takeViewSnapshot(std::optional<WebCore::IntRect>&& clipRect)
{
    if (!m_backingStore)
        return makeUnexpected("No backing store"_s);
    return m_backingStore->takeSnapshot(WTF::move(clipRect));
}

void View::callAfterNextPresentationUpdate(CompletionHandler<void()>&& callback)
{
    m_pageProxy->callAfterNextPresentationUpdate(WTF::move(callback));
}

void View::handleMouseEvent(const WKGNUstepMouseEvent& event)
{
    m_pageProxy->handleMouseEvent(createNativeWebMouseEvent(event));
}

void View::handleWheelEvent(const WKGNUstepWheelEvent& event)
{
    m_pageProxy->handleNativeWheelEvent(createNativeWebWheelEvent(event));
}

void View::handleKeyEvent(const WKGNUstepKeyEvent& event)
{
    m_pageProxy->handleKeyboardEvent(createNativeWebKeyboardEvent(event));
}

void View::setCursor(const WebCore::Cursor& cursor)
{
    if (!m_client.setCursor)
        return;
    // Cursor type -> CSS cursor name; bitmap cursors need one more callback.
    m_client.setCursor(toAPI(), cursor.type() == WebCore::Cursor::Type::Hand ? "pointer" : "default", m_client.base.clientInfo);
}

void View::themeColorDidChange()
{
    if (m_client.themeColorChanged)
        m_client.themeColorChanged(toAPI(), m_client.base.clientInfo);
}

void View::selectionDidChange()
{
    const auto& editorState = m_pageProxy->editorState();
    if (editorState.hasVisualData() && m_client.setCaretRect) {
        auto rect = editorState.visualData->caretRectAtStart;
        m_client.setCaretRect(toAPI(), { rect.x(), rect.y(), rect.width(), rect.height() }, m_client.base.clientInfo);
    }
}

void View::setInputMethodState(std::optional<InputMethodState>&& state)
{
    if (m_client.setInputMethodState)
        m_client.setInputMethodState(toAPI(), !!state, 0, 0, m_client.base.clientInfo);
}

void View::didReceiveUserMessage(UserMessage&&, CompletionHandler<void(UserMessage&&)>&&)
{
    // UserMessage is GVariant-based (Shared/glib/UserMessage.h). A gnustep build
    // retags the UserMessage IPC (WebPageProxy.messages.in:647-648, PageClient,
    // WebPageProxy.h:3656) to USE(GLIB) and uses WKUserContent script messages instead.
    // FIXME: never reached once that retag lands.
}

#if ENABLE(FULLSCREEN_API)
bool View::isFullScreen() const
{
    return m_fullscreenState == WebFullScreenManagerProxy::FullscreenState::EnteringFullscreen || m_fullscreenState == WebFullScreenManagerProxy::FullscreenState::InFullscreen;
}

void View::willEnterFullScreen(CompletionHandler<void(bool)>&& completionHandler)
{
    completionHandler(true);
    m_fullscreenState = WebFullScreenManagerProxy::FullscreenState::EnteringFullscreen;
}

void View::willExitFullScreen(CompletionHandler<void()>&& completionHandler)
{
    completionHandler();
    m_fullscreenState = WebFullScreenManagerProxy::FullscreenState::ExitingFullscreen;
}

void View::enterFullScreen()
{
    if (m_client.enterFullScreen)
        m_client.enterFullScreen(toAPI(), true, m_client.base.clientInfo);
}

void View::exitFullScreen()
{
    if (m_client.enterFullScreen)
        m_client.enterFullScreen(toAPI(), false, m_client.base.clientInfo);
}
#endif

#if ENABLE(DRAG_SUPPORT)
void View::setDragData(WebCore::SelectionData&&, OptionSet<WebCore::DragOperation>)
{
}
#endif

} // namespace WKGNUstep
