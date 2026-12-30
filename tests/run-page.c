/*
 * Copyright (C) 2026 Joseph Maloney
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * run-page: open a test page with the engine's headless platform and wait
 * for it to report: the page sets document.title to "DONE ..." or
 * "FAIL ...". Console messages go to stdout. Exit 0 on DONE.
 *
 *   run-page URL [SECONDS]
 *
 * Media plays without a user gesture; getUserMedia/getDisplayMedia are
 * allowed (use mock devices: WKMEDIA_MOCK=1). Never point it at real
 * speakers: set WEBKIT_LIBAV_AUDIO_OUTPUT=null or file:/path.wav.
 */

#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>
#include <wpe/headless/wpe-headless.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GMainLoop *loop;
static int result = 1;

static void
title_changed(WebKitWebView *view, GParamSpec *pspec, gpointer data)
{
	const char *t = webkit_web_view_get_title(view);

	(void)pspec; (void)data;
	if (!t)
		return;
	printf("run-page: title: %s\n", t);
	fflush(stdout);
	if (!strncmp(t, "DONE", 4)) {
		result = 0;
		g_main_loop_quit(loop);
	} else if (!strncmp(t, "FAIL", 4)) {
		g_main_loop_quit(loop);
	}
}

static gboolean
permission(WebKitWebView *view, WebKitPermissionRequest *request, gpointer data)
{
	(void)view; (void)data;
	webkit_permission_request_allow(request);
	return TRUE;
}

static gboolean
timed_out(gpointer data)
{
	(void)data;
	fprintf(stderr, "run-page: no result before the time limit\n");
	g_main_loop_quit(loop);
	return G_SOURCE_REMOVE;
}

int
main(int argc, char **argv)
{
	GError *error = NULL;
	WPEDisplay *display;
	WebKitSettings *settings;
	WebKitWebView *view;
	WPEView *wpe;

	if (argc < 2) {
		fprintf(stderr, "usage: run-page URL [SECONDS]\n");
		return 2;
	}
	display = wpe_display_headless_new();
	if (!wpe_display_connect(display, &error)) {
		fprintf(stderr, "run-page: no headless display: %s\n", error->message);
		return 1;
	}
	settings = webkit_settings_new();
	webkit_settings_set_media_playback_requires_user_gesture(settings, FALSE);
	webkit_settings_set_enable_write_console_messages_to_stdout(settings, TRUE);
	webkit_settings_set_enable_media_stream(settings, TRUE);
	webkit_settings_set_enable_webrtc(settings, TRUE);
	webkit_settings_set_enable_mediasource(settings, TRUE);
	webkit_settings_set_enable_webaudio(settings, TRUE);
	webkit_settings_set_allow_file_access_from_file_urls(settings, TRUE);
	webkit_settings_set_allow_universal_access_from_file_urls(settings, TRUE);
	view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
	    "display", display, "settings", settings, NULL));
	wpe = webkit_web_view_get_wpe_view(view);
	wpe_toplevel_resize(wpe_view_get_toplevel(wpe), 640, 480);
	wpe_view_focus_in(wpe);
	g_signal_connect(view, "notify::title", G_CALLBACK(title_changed), NULL);
	g_signal_connect(view, "permission-request", G_CALLBACK(permission), NULL);

	loop = g_main_loop_new(NULL, FALSE);
	g_timeout_add_seconds(argc > 2 ? atoi(argv[2]) : 60, timed_out, NULL);
	webkit_web_view_load_uri(view, argv[1]);
	g_main_loop_run(loop);
	return result;
}
