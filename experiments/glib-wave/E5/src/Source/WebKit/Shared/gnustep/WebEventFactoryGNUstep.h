/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include "WKGNUstepView.h"
#include <wtf/Ref.h>

namespace WebKit {

class NativeWebKeyboardEvent;
class NativeWebMouseEvent;
class NativeWebWheelEvent;

Ref<NativeWebMouseEvent> createNativeWebMouseEvent(const WKGNUstepMouseEvent&);
Ref<NativeWebWheelEvent> createNativeWebWheelEvent(const WKGNUstepWheelEvent&);
Ref<NativeWebKeyboardEvent> createNativeWebKeyboardEvent(const WKGNUstepKeyEvent&);

} // namespace WebKit
