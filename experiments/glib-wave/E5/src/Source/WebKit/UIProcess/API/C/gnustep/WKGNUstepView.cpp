/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "config.h"
#include "WKGNUstepView.h"

#include "APIPageConfiguration.h"
#include "ViewGNUstep.h"
#include "WKAPICast.h"

using namespace WebKit;

static WKGNUstep::View& toImpl(WKGNUstepViewRef view)
{
    return *reinterpret_cast<WKGNUstep::View*>(view);
}

WKGNUstepViewRef WKGNUstepViewCreate(WKPageConfigurationRef configuration)
{
    return WKGNUstep::View::create(*toImpl(configuration)).leakRef().toAPI();
}

void WKGNUstepViewRelease(WKGNUstepViewRef view)
{
    toImpl(view).deref();
}

WKPageRef WKGNUstepViewGetPage(WKGNUstepViewRef view)
{
    return toAPI(&toImpl(view).page());
}

void WKGNUstepViewSetClient(WKGNUstepViewRef view, const WKGNUstepViewClientBase* client)
{
    toImpl(view).setClient(client);
}

void WKGNUstepViewSetSize(WKGNUstepViewRef view, int32_t width, int32_t height)
{
    toImpl(view).setSize({ width, height });
}

void WKGNUstepViewSetScale(WKGNUstepViewRef view, double scale)
{
    toImpl(view).setDeviceScaleFactor(scale);
}

void WKGNUstepViewSetFocused(WKGNUstepViewRef view, bool on)
{
    toImpl(view).setViewState(WebCore::ActivityState::IsFocused, on);
}

void WKGNUstepViewSetVisible(WKGNUstepViewRef view, bool on)
{
    toImpl(view).setViewState(WebCore::ActivityState::IsVisible, on);
}

void WKGNUstepViewSetWindowActive(WKGNUstepViewRef view, bool on)
{
    toImpl(view).setViewState(WebCore::ActivityState::WindowIsActive, on);
}

void WKGNUstepViewSetInWindow(WKGNUstepViewRef view, bool on)
{
    toImpl(view).setViewState(WebCore::ActivityState::IsInWindow, on);
}

void WKGNUstepViewSetDRMDevice(WKGNUstepViewRef view, const char* primaryNode, const char* renderNode)
{
    toImpl(view).setDRMDevice(primaryNode, renderNode);
}

void WKGNUstepViewSetPreferredBufferFormats(WKGNUstepViewRef view, uint32_t usage, const uint32_t* fourccs, const uint64_t* modifiers, size_t count)
{
    toImpl(view).setPreferredBufferFormats(usage, unsafeMakeSpan(fourccs, count), unsafeMakeSpan(modifiers, count));
}

void WKGNUstepViewBufferRendered(WKGNUstepViewRef view, uint64_t bufferIdentifier)
{
    toImpl(view).bufferRendered(bufferIdentifier);
}

void WKGNUstepViewReleaseBuffer(WKGNUstepViewRef view, uint64_t bufferIdentifier, int releaseFence)
{
    toImpl(view).releaseBuffer(bufferIdentifier, releaseFence);
}

void WKGNUstepViewSendMouseEvent(WKGNUstepViewRef view, const WKGNUstepMouseEvent* event)
{
    toImpl(view).handleMouseEvent(*event);
}

void WKGNUstepViewSendWheelEvent(WKGNUstepViewRef view, const WKGNUstepWheelEvent* event)
{
    toImpl(view).handleWheelEvent(*event);
}

void WKGNUstepViewSendKeyEvent(WKGNUstepViewRef view, const WKGNUstepKeyEvent* event)
{
    toImpl(view).handleKeyEvent(*event);
}

void WKGNUstepViewCommitText(WKGNUstepViewRef, const char*)
{
    // FIXME: WebPageProxy::confirmComposition, as InputMethodFilter does on WPE.
}

void WKGNUstepViewSetPreedit(WKGNUstepViewRef, const char*, uint32_t, uint32_t)
{
    // FIXME: WebPageProxy::setComposition.
}
