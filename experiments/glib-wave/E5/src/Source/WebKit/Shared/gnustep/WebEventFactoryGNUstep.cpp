/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): Shared/wpe/WebEventFactoryWPE.cpp for plain C event
 * structs (WKGNUstepView.h). NativeWeb{Mouse,Wheel,Keyboard}Event have a
 * generic `explicit NativeWebXEvent(WebXEventInit&&)` constructor, so no
 * header patch is needed for them (only NativeWebTouchEvent stores a GObject).
 */

#include "config.h"
#include "WebEventFactoryGNUstep.h"

#include "NativeWebKeyboardEvent.h"
#include "NativeWebMouseEvent.h"
#include "NativeWebWheelEvent.h"
#include "WebEventConversion.h"
#include <WebCore/PointerEventTypeNames.h>
#include <WebCore/PointerID.h>
#include <WebCore/Scrollbar.h>
#include <wtf/MonotonicTime.h>

namespace WebKit {

using namespace WebCore;

static MonotonicTime timeFor(uint32_t ms)
{
    return ms ? monotonicTimeForEventTimeInMilliseconds(ms) : MonotonicTime::now();
}

static OptionSet<WebEventModifier> modifiersFrom(uint32_t m)
{
    OptionSet<WebEventModifier> modifiers;
    if (m & kWKGNUstepModifierControl)
        modifiers.add(WebEventModifier::ControlKey);
    if (m & kWKGNUstepModifierShift)
        modifiers.add(WebEventModifier::ShiftKey);
    if (m & kWKGNUstepModifierAlt)
        modifiers.add(WebEventModifier::AltKey);
    if (m & kWKGNUstepModifierMeta)
        modifiers.add(WebEventModifier::MetaKey);
    if (m & kWKGNUstepModifierCapsLock)
        modifiers.add(WebEventModifier::CapsLockKey);
    return modifiers;
}

static WebMouseEventButton buttonFrom(uint32_t button)
{
    switch (button) {
    case 1: return WebMouseEventButton::Left;
    case 2: return WebMouseEventButton::Middle;
    case 3: return WebMouseEventButton::Right;
    }
    return WebMouseEventButton::None;
}

static WebMouseEventButton buttonFromModifiers(uint32_t m)
{
    if (m & kWKGNUstepModifierButton1)
        return WebMouseEventButton::Left;
    if (m & kWKGNUstepModifierButton2)
        return WebMouseEventButton::Middle;
    if (m & kWKGNUstepModifierButton3)
        return WebMouseEventButton::Right;
    return WebMouseEventButton::None;
}

static unsigned short pressedButtons(uint32_t m)
{
    unsigned short buttons = 0;
    if (m & kWKGNUstepModifierButton1)
        buttons |= 1;
    if (m & kWKGNUstepModifierButton2)
        buttons |= 4;
    if (m & kWKGNUstepModifierButton3)
        buttons |= 2;
    return buttons;
}

Ref<NativeWebMouseEvent> createNativeWebMouseEvent(const WKGNUstepMouseEvent& event)
{
    WebEventType type = WebEventType::MouseMove;
    auto button = WebMouseEventButton::None;
    unsigned clickCount = 0;
    switch (event.type) {
    case kWKGNUstepMouseDown:
        type = WebEventType::MouseDown;
        button = buttonFrom(event.button);
        clickCount = event.clickCount;
        break;
    case kWKGNUstepMouseUp:
        type = WebEventType::MouseUp;
        button = buttonFrom(event.button);
        clickCount = event.clickCount;
        break;
    default:
        button = buttonFromModifiers(event.modifiers);
        break;
    }
    IntPoint position { clampTo<int>(event.x), clampTo<int>(event.y) };
    WebMouseEventInit init {
        { type, modifiersFrom(event.modifiers), timeFor(event.timeMs) },
        {
            .button = button,
            .buttons = pressedButtons(event.modifiers),
            .position = position,
            .globalPosition = position,
            .deltaX = static_cast<float>(event.deltaX),
            .deltaY = static_cast<float>(event.deltaY),
            .deltaZ = 0,
            .clickCount = static_cast<int32_t>(clickCount),
            .force = 0,
            .inputSource = WebEventInputSource::Default,
            .canInitiateDrag = WebCore::PlatformMouseEvent::CanInitiateDrag::Yes,
            .syntheticClickType = WebMouseEventSyntheticClickType::NoTap,
            .pointerId = WebCore::mousePointerID,
            .pointerType = WebCore::mousePointerEventType(),
            .gestureWasCancelled = GestureWasCancelled::No,
            .unadjustedMovementDelta = { },
            .coalescedEvents = { },
        }
    };
    return NativeWebMouseEvent::create(WTF::move(init));
}

Ref<NativeWebKeyboardEvent> createNativeWebKeyboardEvent(const WKGNUstepKeyEvent& event)
{
    String text = event.text ? String::fromUTF8(event.text) : WebKeyboardEvent::singleCharacterStringForWPEKeyval(event.keyval);
    WebKeyboardEventInit init {
        { event.pressed ? WebEventType::KeyDown : WebEventType::KeyUp, modifiersFrom(event.modifiers), timeFor(event.timeMs) },
        {
            .text = text,
            .key = WebKeyboardEvent::keyValueStringForWPEKeyval(event.keyval),
            .code = WebKeyboardEvent::keyCodeStringForWPEKeycode(event.hardwareKeycode),
            .keyIdentifier = WebKeyboardEvent::keyIdentifierForWPEKeyval(event.keyval),
            .windowsVirtualKeyCode = WebKeyboardEvent::windowsKeyCodeForWPEKeyval(event.keyval),
            .nativeVirtualKeyCode = static_cast<int>(event.keyval),
            .handledByInputMethod = false,
            .preeditUnderlines = std::nullopt,
            .preeditSelectionRange = std::nullopt,
            .isAutoRepeat = event.isAutoRepeat,
            .isKeypad = false,
        }
    };
    return NativeWebKeyboardEvent::create(WTF::move(init));
}

Ref<NativeWebWheelEvent> createNativeWebWheelEvent(const WKGNUstepWheelEvent& event)
{
    IntPoint position { clampTo<int>(event.x), clampTo<int>(event.y) };
    FloatSize delta(-event.deltaX, -event.deltaY);
    FloatSize ticks = event.precise ? FloatSize(delta.width() / Scrollbar::pixelsPerLineStep(), delta.height() / Scrollbar::pixelsPerLineStep()) : FloatSize(-event.deltaX, -event.deltaY);
    WebWheelEventInit init {
        { WebEventType::Wheel, modifiersFrom(event.modifiers), timeFor(event.timeMs) },
        {
            .position = position,
            .globalPosition = position,
            .delta = delta,
            .wheelTicks = ticks,
            .granularity = WebWheelEvent::Granularity::ScrollByPixelWheelEvent,
            .phase = event.isStop ? WebWheelEvent::Phase::Ended : WebWheelEvent::Phase::Changed,
            .momentumPhase = WebWheelEvent::Phase::None,
            .hasPreciseScrollingDeltas = event.precise,
        }
    };
    return NativeWebWheelEvent::create(WTF::move(init));
}

} // namespace WebKit
