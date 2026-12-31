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
 * file:// pages are read and loaded as HTML (webkit-engine#29).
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

static void
probed(GObject *object, GAsyncResult *res, gpointer data)
{
	GError *error = NULL;
	JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), res, &error);

	(void)data;
	if (!v) {
		printf("run-page: probe failed: %s\n", error->message);
		g_error_free(error);
		return;
	}
	char *s = jsc_value_to_string(v);
	printf("run-page: probe: %s\n", s);
	fflush(stdout);
	g_free(s);
	g_object_unref(v);
}

/* RUN_PAGE_CLICK=1: a real (synthetic) mouse click at (20,20) a second
 * after the load, for APIs that need a user gesture (getDisplayMedia). */
static gboolean
click(gpointer data)
{
	WPEView *wpe = data;
	WPEEvent *e;

	e = wpe_event_pointer_button_new(WPE_EVENT_POINTER_DOWN, wpe, WPE_INPUT_SOURCE_MOUSE, 0, 0, 1, 20, 20, 1);
	wpe_view_event(wpe, e);
	wpe_event_unref(e);
	e = wpe_event_pointer_button_new(WPE_EVENT_POINTER_UP, wpe, WPE_INPUT_SOURCE_MOUSE, 0, 0, 1, 20, 20, 1);
	wpe_view_event(wpe, e);
	wpe_event_unref(e);
	printf("run-page: clicked\n");
	return G_SOURCE_REMOVE;
}

static void
load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
	(void)data;
	printf("run-page: load event %d %s\n", (int)event, webkit_web_view_get_uri(view));
	fflush(stdout);
	if (event == WEBKIT_LOAD_FINISHED && getenv("RUN_PAGE_CLICK"))
		g_timeout_add(1000, click, webkit_web_view_get_wpe_view(view));
	if (event == WEBKIT_LOAD_FINISHED && getenv("RUN_PAGE_PROBE"))
		webkit_web_view_evaluate_javascript(view, "document.title + ' | ' + document.readyState",
		    -1, NULL, NULL, NULL, probed, NULL);
}

static gboolean
load_failed(WebKitWebView *view, WebKitLoadEvent event, char *uri, GError *error, gpointer data)
{
	(void)view; (void)event; (void)data;
	fprintf(stderr, "run-page: load failed %s: %s\n", uri, error->message);
	return FALSE;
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
	/* Features named on the command line with RUN_PAGE_FEATURES=a,b,-c */
	{
		WebKitFeatureList *all = webkit_settings_get_all_features();
		const char *want = getenv("RUN_PAGE_FEATURES");
		for (gsize i = 0; i < webkit_feature_list_get_length(all); i++) {
			WebKitFeature *f = webkit_feature_list_get(all, i);
			const char *id = webkit_feature_get_identifier(f);
			if (getenv("RUN_PAGE_LIST_FEATURES"))
				printf("run-page: feature %s=%d\n", id, webkit_settings_get_feature_enabled(settings, f));
			if (want) {
				char **w = g_strsplit(want, ",", -1);
				for (char **x = w; *x; x++) {
					int off = **x == '-';
					if (!strcmp(*x + off, id))
						webkit_settings_set_feature_enabled(settings, f, !off);
				}
				g_strfreev(w);
			}
		}
		webkit_feature_list_unref(all);
	}
	view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
	    "display", display, "settings", settings,
	    "website-policies", webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_ALLOW, NULL),
	    NULL));
	wpe = webkit_web_view_get_wpe_view(view);
	wpe_toplevel_resize(wpe_view_get_toplevel(wpe), 640, 480);
	wpe_view_focus_in(wpe);
	g_signal_connect(view, "notify::title", G_CALLBACK(title_changed), NULL);
	g_signal_connect(view, "permission-request", G_CALLBACK(permission), NULL);
	g_signal_connect(view, "load-changed", G_CALLBACK(load_changed), NULL);
	g_signal_connect(view, "load-failed", G_CALLBACK(load_failed), NULL);

	loop = g_main_loop_new(NULL, FALSE);
	g_timeout_add_seconds(argc > 2 ? atoi(argv[2]) : 60, timed_out, NULL);
	/* file:// .html pages load as text today (webkit-engine#29), so read
	 * the file and load it as HTML with its URL (query included) as base. */
	if (!strncmp(argv[1], "file://", 7)) {
		char *path = g_strdup(argv[1] + 7), *q = strchr(path, '?'), *html = NULL;
		if (q)
			*q = 0;
		if (!g_file_get_contents(path, &html, NULL, &error)) {
			fprintf(stderr, "run-page: %s\n", error->message);
			return 1;
		}
		webkit_web_view_load_html(view, html, argv[1]);
		g_free(html);
		g_free(path);
	} else {
		webkit_web_view_load_uri(view, argv[1]);
	}
	g_main_loop_run(loop);
	return result;
}
