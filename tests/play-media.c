/*
 * Copyright (C) 2026 Joseph Maloney
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * play-media: play one media file in a <video> element with the engine's
 * headless platform and check that it really plays: time advances, the
 * video has a size, no error is raised, and (for video) the frames that
 * reach the application change while it plays.
 *
 *   play-media URL [SECONDS]
 *
 * The element is muted unless PLAY_MEDIA_SOUND=1, so a test never makes a
 * sound; with the libav engine, set WEBKIT_LIBAV_AUDIO_OUTPUT=null or
 * file:/path.wav to exercise its audio path without a speaker.
 * Prints "play-media: ok" and exits 0 when currentTime passed SECONDS
 * (default 1.5) with no error.
 */

#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>
#include <wpe/headless/wpe-headless.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GMainLoop *loop;
static WebKitWebView *web_view;
static double want = 1.5;
static int result = 1;
static int frames, changed_frames;
static guint32 last_sum;
static int polls;

static void
buffer_rendered(WPEView *view, WPEBuffer *buffer, gpointer data)
{
	(void)view; (void)data;
	frames++;
	if (!WPE_IS_BUFFER_SHM(buffer))
		return;
	WPEBufferSHM *shm = WPE_BUFFER_SHM(buffer);
	gsize size = 0;
	const guint8 *p = g_bytes_get_data(wpe_buffer_shm_get_data(shm), &size);
	if (!p)
		return;
	/* A cheap fingerprint of the frame: changes while video plays. */
	guint32 sum = 0;
	for (gsize i = 0; i < size; i += 97)
		sum = sum * 31 + p[i];
	if (frames > 1 && sum != last_sum)
		changed_frames++;
	last_sum = sum;
}

static void
polled(GObject *object, GAsyncResult *res, gpointer data)
{
	GError *error = NULL;
	JSCValue *value;
	char *s;

	(void)data;
	value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), res, &error);
	if (!value) {
		fprintf(stderr, "play-media: script failed: %s\n", error->message);
		g_error_free(error);
		return;
	}
	s = jsc_value_to_string(value);
	printf("play-media: %s frames=%d changed=%d\n", s, frames, changed_frames);
	fflush(stdout);
	if (strstr(s, "\"error\":") && !strstr(s, "\"error\":null")) {
		g_main_loop_quit(loop);
	} else {
		const char *t = strstr(s, "\"t\":");
		const char *vw = strstr(s, "\"vw\":");
		double cur = t ? atof(t + 4) : 0;
		int width = vw ? atoi(vw + 5) : 0;
		if (cur >= want) {
			/* Audio-only files have no width and no frames to change. */
			if (width == 0 || changed_frames >= 3) {
				printf("play-media: ok\n");
				result = 0;
			} else {
				printf("play-media: time advanced but the picture did not change\n");
			}
			g_main_loop_quit(loop);
		}
	}
	g_free(s);
	g_object_unref(value);
}

static gboolean
poll_state(gpointer data)
{
	(void)data;
	if (++polls > 120) {
		fprintf(stderr, "play-media: not playing after 60 s\n");
		g_main_loop_quit(loop);
		return G_SOURCE_REMOVE;
	}
	webkit_web_view_evaluate_javascript(web_view,
	    "(function(){var v=document.getElementById('v');"
	    "return JSON.stringify({t:v.currentTime,d:v.duration,rs:v.readyState,ns:v.networkState,"
	    "paused:v.paused,vw:v.videoWidth,vh:v.videoHeight,"
	    "error:v.error?(v.error.code+' '+v.error.message):null,"
	    "can:document.title});})()",
	    -1, NULL, NULL, NULL, polled, NULL);
	return G_SOURCE_CONTINUE;
}

int
main(int argc, char **argv)
{
	WPEDisplay *display;
	WebKitSettings *settings;
	WPEView *view;
	char *html, *esc;
	const char *muted = getenv("PLAY_MEDIA_SOUND") && !strcmp(getenv("PLAY_MEDIA_SOUND"), "1") ? "" : " muted";

	if (argc < 2) {
		fprintf(stderr, "usage: play-media URL [SECONDS]\n");
		return 2;
	}
	if (argc > 2)
		want = atof(argv[2]);

	loop = g_main_loop_new(NULL, FALSE);
	display = wpe_display_headless_new();
	{
		GError *error = NULL;
		if (!wpe_display_connect(display, &error)) {
			fprintf(stderr, "play-media: no headless display: %s\n", error->message);
			return 1;
		}
	}
	settings = webkit_settings_new();
	webkit_settings_set_media_playback_requires_user_gesture(settings, FALSE);
	web_view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW,
	    "display", display, "settings", settings, NULL));
	view = webkit_web_view_get_wpe_view(web_view);
	wpe_toplevel_resize(wpe_view_get_toplevel(view), 640, 480);
	wpe_view_focus_in(view);
	g_signal_connect(view, "buffer-rendered", G_CALLBACK(buffer_rendered), NULL);

	esc = g_markup_escape_text(argv[1], -1);
	html = g_strdup_printf("<!DOCTYPE html><html><body style='margin:0;background:#000'>"
	    "<video id=v src=\"%s\" autoplay%s playsinline width=640 height=480></video>"
	    "<script>var v=document.getElementById('v');"
	    "v.addEventListener('canplay',function(){document.title='canplay '+v.canPlayType('video/mp4');});"
	    "</script></body></html>", esc, muted);
	/* Base URI is the media's own folder so relative and file:// URLs work. */
	webkit_web_view_load_html(web_view, html, argv[1]);
	g_timeout_add(500, poll_state, NULL);
	g_main_loop_run(loop);

	g_free(html);
	g_free(esc);
	return result;
}
