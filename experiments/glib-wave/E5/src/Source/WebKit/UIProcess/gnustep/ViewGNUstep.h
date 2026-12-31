/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): replaces WKWPE::View + WKWPE::ViewPlatform
 * (UIProcess/API/wpe/WPEWebView*.h) for the gnustep backend. Driven by C
 * setters (WKGNUstepView.h); talks back through WKGNUstepViewClientV0.
 */

#pragma once

#include "APIObject.h"
#include "WKGNUstepView.h"
#include "WebFullScreenManagerProxy.h"
#include "WebPageProxy.h"
#include <WebCore/ActivityState.h>
#include <WebCore/IntSize.h>
#include <WebCore/SelectionData.h>
#include <optional>
#include <wtf/OptionSet.h>
#include <wtf/RefPtr.h>

namespace API {
class PageConfiguration;
}

namespace WebCore {
class Cursor;
}

namespace WebKit {
class AcceleratedBackingStore;
class PageClientImplGNUstep;
class ViewSnapshot;
struct InputMethodState;
struct UserMessage;
class WebKitWebResourceLoadManager;
}

namespace WKGNUstep {

class View final : public API::ObjectImpl<API::Object::Type::View> {
public:
    static Ref<View> create(const API::PageConfiguration& configuration) { return adoptRef(*new View(configuration)); }
    ~View();

    void setClient(const WKGNUstepViewClientBase*);
    const WKGNUstepViewClientV0& client() const LIFETIME_BOUND { return m_client; }

    WebKit::WebPageProxy& page() { return *m_pageProxy; }
    const WebCore::IntSize& size() const LIFETIME_BOUND { return m_size; }
    OptionSet<WebCore::ActivityState> viewState() const { return m_viewStateFlags; }

    // C setters.
    void setSize(const WebCore::IntSize&);
    void setDeviceScaleFactor(double);
    void setViewState(OptionSet<WebCore::ActivityState> flags, bool on);
    void setDRMDevice(const char* primaryNode, const char* renderNode);
    void setPreferredBufferFormats(uint32_t usage, std::span<const uint32_t> fourccs, std::span<const uint64_t> modifiers);

    // Frame path.
    void updateAcceleratedSurface(uint64_t surfaceID);
    void bufferRendered(uint64_t bufferID);
    void releaseBuffer(uint64_t bufferID, int releaseFence);
    std::expected<Ref<WebKit::ViewSnapshot>, String> takeViewSnapshot(std::optional<WebCore::IntRect>&&);
    void callAfterNextPresentationUpdate(CompletionHandler<void()>&&);

    // Input.
    void handleMouseEvent(const WKGNUstepMouseEvent&);
    void handleWheelEvent(const WKGNUstepWheelEvent&);
    void handleKeyEvent(const WKGNUstepKeyEvent&);

    // Called by PageClientImplGNUstep.
    void setCursor(const WebCore::Cursor&);
    void willStartLoad() { }
    void didChangePageID() { }
    void themeColorDidChange();
    void pageScaleFactorDidChange() { }
    void selectionDidChange();
    void setInputMethodState(std::optional<WebKit::InputMethodState>&&);
    void didReceiveUserMessage(WebKit::UserMessage&&, CompletionHandler<void(WebKit::UserMessage&&)>&&);
    WebKit::WebKitWebResourceLoadManager* webResourceLoadManager() { return nullptr; }
#if ENABLE(FULLSCREEN_API)
    bool isFullScreen() const;
    void willEnterFullScreen(CompletionHandler<void(bool)>&&);
    void willExitFullScreen(CompletionHandler<void()>&&);
    void enterFullScreen();
    void exitFullScreen();
#endif

#if ENABLE(DRAG_SUPPORT)
    void setDragData(WebCore::SelectionData&&, OptionSet<WebCore::DragOperation>);
#endif

    WKGNUstepViewRef toAPI() { return reinterpret_cast<WKGNUstepViewRef>(this); }

private:
    explicit View(const API::PageConfiguration&);

    WKGNUstepViewClientV0 m_client { };
    const std::unique_ptr<WebKit::PageClientImplGNUstep> m_pageClient;
    const RefPtr<WebKit::WebPageProxy> m_pageProxy;
    RefPtr<WebKit::AcceleratedBackingStore> m_backingStore;
    WebCore::IntSize m_size;
    OptionSet<WebCore::ActivityState> m_viewStateFlags;
#if ENABLE(FULLSCREEN_API)
    WebKit::WebFullScreenManagerProxy::FullscreenState m_fullscreenState { WebKit::WebFullScreenManagerProxy::FullscreenState::NotInFullscreen };
#endif
};

} // namespace WKGNUstep
