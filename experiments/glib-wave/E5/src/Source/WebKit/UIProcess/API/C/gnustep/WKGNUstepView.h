/*
 * Copyright (C) 2026 Joseph Maloney
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Experiment (wave E5): the plain C view contract that replaces WPEView,
 * WPEBuffer, WPEEvent and WPEDisplay for the gnustep backend. No GLib and
 * no GObject: buffers are structs, signals are a versioned callback table,
 * properties are setters. Shape copied from PlayStation's WKViewClient
 * (API/C/playstation/WKViewClient.h) and from WPEView's vfunc/signal set.
 */

#ifndef WKGNUstepView_h
#define WKGNUstepView_h

#include <WebKit/WKBase.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueWKGNUstepView* WKGNUstepViewRef;

typedef struct {
    int32_t x, y, width, height;
} WKGNUstepRect;

/* ---- frames --------------------------------------------------------- */

typedef enum {
    kWKGNUstepBufferDMABuf = 1,
    kWKGNUstepBufferSharedMemory = 2,
} WKGNUstepBufferType;

enum { kWKGNUstepBufferMaxPlanes = 4 };

typedef struct WKGNUstepBuffer {
    uint64_t identifier;            /* WebKit's RendererBufferIdentifier */
    WKGNUstepBufferType type;
    int32_t width, height;
    uint32_t fourcc;                /* DRM fourcc; SHM is always DRM_FORMAT_ARGB8888 */
    /* dmabuf: WebKit owns the fds for the buffer's lifetime; dup() to keep them. */
    uint32_t planeCount;
    int fds[kWKGNUstepBufferMaxPlanes];
    uint32_t offsets[kWKGNUstepBufferMaxPlanes];
    uint32_t strides[kWKGNUstepBufferMaxPlanes];
    uint64_t modifier;
    uint32_t usage;                 /* 0 rendering, 1 mapping, 2 scanout */
    /* shared memory: mapped read-only by WebKit for the buffer's lifetime. */
    const void* data;
    size_t size;
    uint32_t stride;
    /* Free for the embedder (replaces g_object_set_qdata on WPEBuffer). */
    void* embedderData;
} WKGNUstepBuffer;

typedef struct WKGNUstepViewClientBase {
    int version;
    const void* clientInfo;
} WKGNUstepViewClientBase;

typedef struct WKGNUstepViewClientV0 {
    WKGNUstepViewClientBase base;

    /* Frames. renderBuffer is wpe_view_render_buffer: show `buffer`; damage may be
     * empty (= whole buffer). renderingFence is a sync_file fd the embedder owns and
     * must wait on before reading, or -1 when WebKit already waited. Return false to
     * discard. When shown, call WKGNUstepViewBufferRendered (= FrameDone), and later
     * WKGNUstepViewReleaseBuffer when the buffer may be drawn into again. */
    bool (*renderBuffer)(WKGNUstepViewRef, WKGNUstepBuffer*, const WKGNUstepRect* damage, size_t damageCount, int renderingFence, const void* clientInfo);
    void (*buffersChanged)(WKGNUstepViewRef, WKGNUstepBuffer* const* buffers, size_t count, const void* clientInfo);
    void (*bufferDestroyed)(WKGNUstepViewRef, WKGNUstepBuffer*, const void* clientInfo);

    /* View chrome WPEView did through GObject signals and vfuncs. */
    void (*setCursor)(WKGNUstepViewRef, const char* cssName, const void* clientInfo);
    bool (*lockPointer)(WKGNUstepViewRef, bool lock, const void* clientInfo);
    void (*enterFullScreen)(WKGNUstepViewRef, bool enter, const void* clientInfo);
    void (*setInputMethodState)(WKGNUstepViewRef, bool enabled, uint32_t purpose, uint32_t hints, const void* clientInfo);
    void (*setCaretRect)(WKGNUstepViewRef, WKGNUstepRect, const void* clientInfo);
    void (*themeColorChanged)(WKGNUstepViewRef, const void* clientInfo);
} WKGNUstepViewClientV0;

/* ---- input (plain structs instead of WPEEvent) ---------------------- */

typedef enum {
    kWKGNUstepModifierControl = 1 << 0,
    kWKGNUstepModifierShift = 1 << 1,
    kWKGNUstepModifierAlt = 1 << 2,
    kWKGNUstepModifierMeta = 1 << 3,
    kWKGNUstepModifierCapsLock = 1 << 4,
    kWKGNUstepModifierButton1 = 1 << 8,
    kWKGNUstepModifierButton2 = 1 << 9,
    kWKGNUstepModifierButton3 = 1 << 10,
} WKGNUstepModifiers;

typedef enum {
    kWKGNUstepMouseMove = 1,
    kWKGNUstepMouseDown,
    kWKGNUstepMouseUp,
    kWKGNUstepMouseEnter,
    kWKGNUstepMouseLeave,
} WKGNUstepMouseEventType;

typedef struct {
    WKGNUstepMouseEventType type;
    uint32_t timeMs;
    double x, y;                    /* view coordinates, logical pixels */
    double deltaX, deltaY;          /* pointer-lock motion */
    uint32_t button;                /* 1 left, 2 middle, 3 right, 8/9 back/forward */
    uint32_t clickCount;
    uint32_t modifiers;
} WKGNUstepMouseEvent;

typedef struct {
    uint32_t timeMs;
    double x, y;
    double deltaX, deltaY;          /* pixels, positive is down/right */
    bool precise;                   /* touchpad */
    bool isStop;                    /* momentum end */
    uint32_t modifiers;
} WKGNUstepWheelEvent;

typedef struct {
    bool pressed;
    uint32_t timeMs;
    uint32_t keyval;                /* WPE_KEY_* values (XKB keysyms) */
    uint32_t hardwareKeycode;
    uint32_t modifiers;
    const char* text;               /* UTF-8, may be NULL */
    bool isAutoRepeat;
} WKGNUstepKeyEvent;

/* ---- view ----------------------------------------------------------- */

WK_EXPORT WKGNUstepViewRef WKGNUstepViewCreate(WKPageConfigurationRef);
WK_EXPORT void WKGNUstepViewRelease(WKGNUstepViewRef);
WK_EXPORT WKPageRef WKGNUstepViewGetPage(WKGNUstepViewRef);
WK_EXPORT void WKGNUstepViewSetClient(WKGNUstepViewRef, const WKGNUstepViewClientBase*);

WK_EXPORT void WKGNUstepViewSetSize(WKGNUstepViewRef, int32_t width, int32_t height);
WK_EXPORT void WKGNUstepViewSetScale(WKGNUstepViewRef, double deviceScaleFactor);
WK_EXPORT void WKGNUstepViewSetFocused(WKGNUstepViewRef, bool);
WK_EXPORT void WKGNUstepViewSetVisible(WKGNUstepViewRef, bool);
WK_EXPORT void WKGNUstepViewSetWindowActive(WKGNUstepViewRef, bool);
WK_EXPORT void WKGNUstepViewSetInWindow(WKGNUstepViewRef, bool);

/* Buffer negotiation (replaces wpe_display_get_drm_device and
 * wpe_view_get_preferred_buffer_formats). Call before the first page load; a
 * later call re-sends PreferredBufferFormatsDidChange. Formats are pairs. */
WK_EXPORT void WKGNUstepViewSetDRMDevice(WKGNUstepViewRef, const char* primaryNode, const char* renderNode);
WK_EXPORT void WKGNUstepViewSetPreferredBufferFormats(WKGNUstepViewRef, uint32_t usage, const uint32_t* fourccs, const uint64_t* modifiers, size_t count);

/* Frame return path. */
WK_EXPORT void WKGNUstepViewBufferRendered(WKGNUstepViewRef, uint64_t bufferIdentifier);
WK_EXPORT void WKGNUstepViewReleaseBuffer(WKGNUstepViewRef, uint64_t bufferIdentifier, int releaseFence);

/* Input. */
WK_EXPORT void WKGNUstepViewSendMouseEvent(WKGNUstepViewRef, const WKGNUstepMouseEvent*);
WK_EXPORT void WKGNUstepViewSendWheelEvent(WKGNUstepViewRef, const WKGNUstepWheelEvent*);
WK_EXPORT void WKGNUstepViewSendKeyEvent(WKGNUstepViewRef, const WKGNUstepKeyEvent*);
WK_EXPORT void WKGNUstepViewCommitText(WKGNUstepViewRef, const char* utf8);
WK_EXPORT void WKGNUstepViewSetPreedit(WKGNUstepViewRef, const char* utf8, uint32_t cursorBegin, uint32_t cursorEnd);

#ifdef __cplusplus
}
#endif

#endif /* WKGNUstepView_h */
