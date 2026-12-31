/* Experiment (wave E5): copy of UIProcess/API/wpe/PageClientImpl.cpp (Igalia, BSD-2-Clause) on WKGNUstep::View. */
/*
 * Copyright (C) 2014 Igalia S.L.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "config.h"
#include "PageClientImplGNUstep.h"

#include "DrawingAreaProxyCoordinatedGraphics.h"
#include "NativeWebMouseEvent.h"
#include "NativeWebTouchEvent.h"
#include "NativeWebWheelEvent.h"
#include "ViewGNUstep.h"
#include "ViewSnapshotStore.h"
#include "WebColorPicker.h"
#include "WebContextMenuProxy.h"
#include "WebContextMenuProxyWPE.h"
#include "WebDataListSuggestionsDropdown.h"
#include "WebDateTimePicker.h"
#include <WebCore/ActivityState.h>
#include <WebCore/Cursor.h>
#include <WebCore/DOMPasteAccess.h>
#include <WebCore/NotImplemented.h>
#include <WebCore/PasteboardCustomData.h>
#include <WebCore/SharedBuffer.h>
#include <WebCore/SystemSettings.h>
#include <wtf/TZoneMallocInlines.h>

namespace WebKit {

WTF_MAKE_TZONE_ALLOCATED_IMPL(PageClientImplGNUstep);

PageClientImplGNUstep::PageClientImplGNUstep(WKGNUstep::View& view)
    : m_view(view)
{
}

PageClientImplGNUstep::~PageClientImplGNUstep() = default;

#if ENABLE(DRAG_SUPPORT)
void PageClientImplGNUstep::startDrag(WebCore::SelectionData&& selection, OptionSet<WebCore::DragOperation> dragOperationMask, RefPtr<WebCore::ShareableBitmap>&&, WebCore::IntPoint&&)
{
    m_view.setDragData(WTF::move(selection), dragOperationMask);
}
#endif

Ref<DrawingAreaProxy> PageClientImplGNUstep::createDrawingAreaProxy(WebProcessProxy& webProcessProxy)
{
    return DrawingAreaProxyCoordinatedGraphics::create(m_view.page(), webProcessProxy);
}

void PageClientImplGNUstep::setViewNeedsDisplay(const WebCore::Region&)
{
}

void PageClientImplGNUstep::requestScroll(const WebCore::FloatPoint&, const WebCore::IntPoint&, WebCore::ScrollIsAnimated, WebCore::InterruptScrollAnimation)
{
}

WebCore::FloatPoint PageClientImplGNUstep::viewScrollPosition()
{
    return { };
}

WebCore::IntSize PageClientImplGNUstep::viewSize()
{
    return m_view.size();
}

bool PageClientImplGNUstep::isViewWindowActive()
{
    return m_view.viewState().contains(WebCore::ActivityState::WindowIsActive);
}

bool PageClientImplGNUstep::isViewFocused()
{
    return m_view.viewState().contains(WebCore::ActivityState::IsFocused);
}

bool PageClientImplGNUstep::isActiveViewVisible()
{
    return m_view.viewState().contains(WebCore::ActivityState::IsVisible);
}

bool PageClientImplGNUstep::isViewInWindow()
{
    return m_view.viewState().contains(WebCore::ActivityState::IsInWindow);
}

void PageClientImplGNUstep::processDidExit()
{
}

void PageClientImplGNUstep::didRelaunchProcess()
{
}

void PageClientImplGNUstep::pageClosed()
{
}

void PageClientImplGNUstep::preferencesDidChange()
{
}

void PageClientImplGNUstep::toolTipChanged(const String&, const String&)
{
}

void PageClientImplGNUstep::didCommitLoadForMainFrame(const String&, bool)
{
}

void PageClientImplGNUstep::didChangeContentSize(const WebCore::IntSize&)
{
}

void PageClientImplGNUstep::setCursor(const WebCore::Cursor& cursor)
{
    m_view.setCursor(cursor);
}

void PageClientImplGNUstep::setCursorHiddenUntilMouseMoves(bool hiddenUntilMouseMoves)
{
    if (hiddenUntilMouseMoves)
        setCursor(WebCore::noneCursor());
}

void PageClientImplGNUstep::registerEditCommand(Ref<WebEditCommandProxy>&& command, UndoOrRedo undoOrRedo)
{
    m_undoController.registerEditCommand(WTF::move(command), undoOrRedo);
}

void PageClientImplGNUstep::clearAllEditCommands()
{
    m_undoController.clearAllEditCommands();
}

bool PageClientImplGNUstep::canUndoRedo(UndoOrRedo undoOrRedo)
{
    return m_undoController.canUndoRedo(undoOrRedo);
}

void PageClientImplGNUstep::executeUndoRedo(UndoOrRedo undoOrRedo)
{
    m_undoController.executeUndoRedo(undoOrRedo);
}

WebCore::FloatRect PageClientImplGNUstep::convertToDeviceSpace(const WebCore::FloatRect& rect)
{
    return rect;
}

WebCore::FloatRect PageClientImplGNUstep::convertToUserSpace(const WebCore::FloatRect& rect)
{
    return rect;
}

WebCore::IntPoint PageClientImplGNUstep::screenToRootView(const WebCore::IntPoint& point)
{
    return point;
}

WebCore::IntPoint PageClientImplGNUstep::rootViewToScreen(const WebCore::IntPoint& point)
{
    return point;
}

WebCore::IntRect PageClientImplGNUstep::rootViewToScreen(const WebCore::IntRect& rect)
{
    return rect;
}

WebCore::IntPoint PageClientImplGNUstep::accessibilityScreenToRootView(const WebCore::IntPoint& point)
{
    return screenToRootView(point);
}

WebCore::IntRect PageClientImplGNUstep::rootViewToAccessibilityScreen(const WebCore::IntRect& rect)
{
    return rootViewToScreen(rect);
}

void PageClientImplGNUstep::doneWithKeyEvent(const NativeWebKeyboardEvent&, bool)
{
}

#if ENABLE(COORDINATED_TOUCH_EVENTS)
bool PageClientImplGNUstep::isTouchPanInProgress() const
{
    return false;
}
#endif

#if ENABLE(TOUCH_EVENTS)
void PageClientImplGNUstep::doneWithTouchEvent(const WebTouchEvent&, bool)
{
    // Touch gestures came from WPEGestureController; GNUstep has no touch input yet.
}
#endif

void PageClientImplGNUstep::wheelEventWasNotHandledByWebCore(const NativeWebWheelEvent&)
{
}

RefPtr<WebPopupMenuProxy> PageClientImplGNUstep::createPopupMenuProxy(WebPageProxy& page)
{
    // FIXME: a WebPopupMenuProxy that asks the embedder (NSPopUpButton) through a callback.
    UNUSED_PARAM(page);
    return nullptr;
}

#if ENABLE(CONTEXT_MENUS)
Ref<WebContextMenuProxy> PageClientImplGNUstep::createContextMenuProxy(WebPageProxy& page, FrameInfoData&& frameInfo, ContextMenuContextData&& context, const UserData& userData)
{
    // UIProcess/wpe/WebContextMenuProxyWPE has no GLib; the menu reaches the embedder through API::ContextMenuClient.
    return WebContextMenuProxyWPE::create(page, WTF::move(frameInfo), WTF::move(context), userData);
}
#endif

RefPtr<WebColorPicker> PageClientImplGNUstep::createColorPicker(WebPageProxy& page, const WebCore::Color&, ColorControlSupportsAlpha supportsAlpha, Vector<WebCore::Color>&&, std::optional<WebCore::FrameIdentifier> frameID)
{
    UNUSED_PARAM(page); UNUSED_PARAM(supportsAlpha); UNUSED_PARAM(frameID);
    return nullptr;
}

RefPtr<WebDataListSuggestionsDropdown> PageClientImplGNUstep::createDataListSuggestionsDropdown(WebPageProxy&)
{
    return nullptr;
}

RefPtr<WebDateTimePicker> PageClientImplGNUstep::createDateTimePicker(WebPageProxy& page)
{
    return nullptr;
}

void PageClientImplGNUstep::enterAcceleratedCompositingMode(const LayerTreeContext& context)
{
    m_view.updateAcceleratedSurface(context.contextID);
}

void PageClientImplGNUstep::exitAcceleratedCompositingMode()
{
    m_view.updateAcceleratedSurface(0);
}

void PageClientImplGNUstep::updateAcceleratedCompositingMode(const LayerTreeContext& context)
{
    m_view.updateAcceleratedSurface(context.contextID);
}

void PageClientImplGNUstep::didFinishLoadingDataForCustomContentProvider(const String&, std::span<const uint8_t>)
{
}

void PageClientImplGNUstep::navigationGestureDidBegin()
{
}

void PageClientImplGNUstep::navigationGestureWillEnd(bool, WebBackForwardListItem&)
{
}

void PageClientImplGNUstep::navigationGestureDidEnd(bool, WebBackForwardListItem&)
{
}

void PageClientImplGNUstep::navigationGestureDidEnd()
{
}

void PageClientImplGNUstep::willRecordNavigationSnapshot(WebBackForwardListItem&)
{
}

void PageClientImplGNUstep::didRemoveNavigationGestureSnapshot()
{
}

void PageClientImplGNUstep::didStartProvisionalLoadForMainFrame()
{
    m_view.willStartLoad();
}

void PageClientImplGNUstep::didFirstVisuallyNonEmptyLayoutForMainFrame()
{
}

void PageClientImplGNUstep::didFinishNavigation(API::Navigation*)
{
}

void PageClientImplGNUstep::didFailNavigation(API::Navigation*)
{
}

void PageClientImplGNUstep::didSameDocumentNavigationForMainFrame(SameDocumentNavigationType)
{
}

void PageClientImplGNUstep::didChangeBackgroundColor()
{
}

void PageClientImplGNUstep::themeColorDidChange()
{
    m_view.themeColorDidChange();
}

void PageClientImplGNUstep::refView()
{
}

void PageClientImplGNUstep::derefView()
{
}

void PageClientImplGNUstep::didRestoreScrollPosition()
{
}

void PageClientImplGNUstep::pageScaleFactorDidChange()
{
    m_view.pageScaleFactorDidChange();
}

WebCore::UserInterfaceLayoutDirection PageClientImplGNUstep::userInterfaceLayoutDirection()
{
    return WebCore::UserInterfaceLayoutDirection::LTR;
}

#if ENABLE(FULLSCREEN_API)
WebFullScreenManagerProxyClient& PageClientImplGNUstep::fullScreenManagerProxyClient()
{
    if (m_fullscreenClientForTesting)
        return *m_fullscreenClientForTesting;

    return *this;
}

void PageClientImplGNUstep::setFullScreenClientForTesting(std::unique_ptr<WebFullScreenManagerProxyClient>&& client)
{
    m_fullscreenClientForTesting = WTF::move(client);
}

void PageClientImplGNUstep::closeFullScreenManager()
{
    m_view.exitFullScreen();
}

bool PageClientImplGNUstep::isFullScreen()
{
    return m_view.isFullScreen();
}

void PageClientImplGNUstep::enterFullScreen(WebCore::FloatSize, CompletionHandler<void(bool)>&& completionHandler)
{
    if (isFullScreen())
        return completionHandler(false);

    m_view.willEnterFullScreen(WTF::move(completionHandler));
    m_view.enterFullScreen();
}

void PageClientImplGNUstep::exitFullScreen(CompletionHandler<void()>&& completionHandler)
{
    if (!isFullScreen())
        return completionHandler();

    m_view.willExitFullScreen(WTF::move(completionHandler));
    m_view.exitFullScreen();
}

void PageClientImplGNUstep::beganEnterFullScreen(const WebCore::IntRect& /* initialFrame */, const WebCore::IntRect& /* finalFrame */, CompletionHandler<void(bool)>&& completionHandler)
{
    notImplemented();
    completionHandler(true);
}

void PageClientImplGNUstep::beganExitFullScreen(const WebCore::IntRect& /* initialFrame */, const WebCore::IntRect& /* finalFrame */, CompletionHandler<void()>&& completionHandler)
{
    completionHandler();
}

#endif // ENABLE(FULLSCREEN_API)

void PageClientImplGNUstep::requestDOMPasteAccess(WebCore::DOMPasteAccessCategory, WebCore::DOMPasteRequiresInteraction, WebCore::FrameIdentifier, const WebCore::IntRect&, const String&, CompletionHandler<void(WebCore::DOMPasteAccessResponse)>&& completionHandler)
{
    // FIXME: ask the embedder (WPE read its clipboard + a GObject permission request here).
    completionHandler(WebCore::DOMPasteAccessResponse::DeniedForGesture);
}

bool PageClientImplGNUstep::effectiveAppearanceIsDark() const
{
    return WebCore::SystemSettings::singleton().darkMode().value_or(false);
}

void PageClientImplGNUstep::didChangeWebPageID() const
{
    m_view.didChangePageID();
}

void PageClientImplGNUstep::sendMessageToWebView(UserMessage&& message, CompletionHandler<void(UserMessage&&)>&& completionHandler)
{
    m_view.didReceiveUserMessage(WTF::move(message), WTF::move(completionHandler));
}

void PageClientImplGNUstep::setInputMethodState(std::optional<InputMethodState>&& state)
{
    m_view.setInputMethodState(WTF::move(state));
}

void PageClientImplGNUstep::selectionDidChange()
{
    m_view.selectionDidChange();
}

WebKitWebResourceLoadManager* PageClientImplGNUstep::webResourceLoadManager()
{
    return m_view.webResourceLoadManager();
}

void PageClientImplGNUstep::callAfterNextPresentationUpdate(CompletionHandler<void()>&& callback)
{
    m_view.callAfterNextPresentationUpdate(WTF::move(callback));
}

RefPtr<ViewSnapshot> PageClientImplGNUstep::takeViewSnapshot(std::optional<WebCore::IntRect>&& clipRect)
{
    auto snapshot = m_view.takeViewSnapshot(WTF::move(clipRect));
    if (snapshot)
        return WTF::move(snapshot.value());
    return nullptr;
}

} // namespace WebKit
