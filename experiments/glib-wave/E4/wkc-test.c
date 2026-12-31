/*
 * wkc-test: WebKit's WK* C API beside the GObject API in one process (E4).
 *
 *   wkc-test URL-FOR-C-API [URL-FOR-GOBJECT-API] [SECONDS]
 *
 * One headless WPEDisplay. Page 1 is made with the C API only (WKContext,
 * WKPageConfiguration, WKView, WKPageNavigationClient). Page 2, if given,
 * is a WebKitWebView in the same process. Both report their load-finished
 * callbacks and titles; exit 0 when every page finished.
 */

#include <WebKit/WKType.h>
#include <WebKit/WKContext.h>
#include <WebKit/WKContextConfigurationRef.h>
#include <WebKit/WKPage.h>
#include <WebKit/WKPageConfigurationRef.h>
#include <WebKit/WKPageNavigationClient.h>
#include <WebKit/WKString.h>
#include <WebKit/WKURL.h>
#include <WebKit/WKView.h>
#include <WebKit/WKWebsiteDataStoreRef.h>
#include <WebKit/WKErrorRef.h>

#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>
#include <wpe/headless/wpe-headless.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GMainLoop *loop;
static int pending;

static void
done_one(void)
{
	if (--pending == 0)
		g_main_loop_quit(loop);
}

static char *
copy_wkstring(WKStringRef s)
{
	size_t n = WKStringGetMaximumUTF8CStringSize(s);
	char *b = malloc(n);
	WKStringGetUTF8CString(s, b, n);
	return b;
}

static void
js_done(WKTypeRef result, WKErrorRef error, void *context)
{
	(void)context;
	if (error) {
		printf("wkc-test: C API: evaluateJavaScript failed\n");
	} else if (result && WKGetTypeID(result) == WKStringGetTypeID()) {
		char *s = copy_wkstring((WKStringRef)result);
		printf("wkc-test: C API: evaluateJavaScript -> %s\n", s);
		free(s);
	} else {
		printf("wkc-test: C API: evaluateJavaScript -> (type %u)\n", result ? (unsigned)WKGetTypeID(result) : 0);
	}
	fflush(stdout);
	done_one();
}

static void
c_did_finish(WKPageRef page, WKNavigationRef nav, WKTypeRef user, const void *info)
{
	(void)nav; (void)user; (void)info;
	WKStringRef t = WKPageCopyTitle(page);
	char *s = t ? copy_wkstring(t) : NULL;
	printf("wkc-test: C API: didFinishNavigation, title: %s\n", s ? s : "(null)");
	fflush(stdout);
	free(s);
	if (t)
		WKRelease(t);
	WKStringRef js = WKStringCreateWithUTF8CString("document.title + ' | ' + navigator.userAgent.length");
	WKPageEvaluateJavaScriptInMainFrame(page, js, NULL, js_done);
	WKRelease(js);
}

static void
c_did_fail(WKPageRef page, WKNavigationRef nav, WKErrorRef error, WKTypeRef user, const void *info)
{
	(void)page; (void)nav; (void)user; (void)info;
	WKStringRef d = WKErrorCopyLocalizedDescription(error);
	char *s = copy_wkstring(d);
	printf("wkc-test: C API: navigation failed: %s (code %d)\n", s, WKErrorGetErrorCode(error));
	free(s);
	WKRelease(d);
	done_one();
}

WKPageRef webkit_web_view_get_wk_page(WebKitWebView *);

static void
g_load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
	(void)data;
	if (event != WEBKIT_LOAD_FINISHED)
		return;
	printf("wkc-test: GObject API: load-finished %s, title: %s\n",
	    webkit_web_view_get_uri(view), webkit_web_view_get_title(view));
	/* Bridge: the same page seen through the C API. */
	WKPageRef wk = webkit_web_view_get_wk_page(view);
	WKURLRef u = wk ? WKPageCopyActiveURL(wk) : NULL;
	WKStringRef us = u ? WKURLCopyString(u) : NULL;
	char ub[512] = "";
	if (us)
		WKStringGetUTF8CString(us, ub, sizeof(ub));
	printf("wkc-test: bridge: webkit_web_view_get_wk_page -> %p, WKPageCopyActiveURL %s, progress %.2f\n",
	    (const void *)wk, ub, wk ? WKPageGetEstimatedProgress(wk) : -1.0);
	if (us)
		WKRelease(us);
	if (u)
		WKRelease(u);
	fflush(stdout);
	done_one();
}

static gboolean
timed_out(gpointer data)
{
	(void)data;
	fprintf(stderr, "wkc-test: time limit, %d page(s) unfinished\n", pending);
	g_main_loop_quit(loop);
	return G_SOURCE_REMOVE;
}

int
main(int argc, char **argv)
{
	GError *error = NULL;
	WPEDisplay *display;

	if (argc < 2) {
		fprintf(stderr, "usage: wkc-test URL [GOBJECT-URL] [SECONDS]\n");
		return 2;
	}
	display = wpe_display_headless_new();
	if (!wpe_display_connect(display, &error)) {
		fprintf(stderr, "wkc-test: no headless display: %s\n", error->message);
		return 1;
	}
	loop = g_main_loop_new(NULL, FALSE);

	/* Page 1: WK* C API only. */
	WKContextConfigurationRef ccfg = WKContextConfigurationCreate();
	WKContextRef ctx = WKContextCreateWithConfiguration(ccfg);
	WKPageConfigurationRef pcfg = WKPageConfigurationCreate();
	WKPageConfigurationSetContext(pcfg, ctx);
	WKPageConfigurationSetWebsiteDataStore(pcfg, WKWebsiteDataStoreGetDefaultDataStore());
	WKViewRef wkview = WKViewCreate(display, pcfg);
	WKPageRef page = WKViewGetPage(wkview);
	WKPageNavigationClientV0 nav;
	memset(&nav, 0, sizeof nav);
	nav.base.version = 0;
	nav.didFinishNavigation = c_did_finish;
	nav.didFailNavigation = c_did_fail;
	nav.didFailProvisionalNavigation = c_did_fail;
	WKPageSetPageNavigationClient(page, &nav.base);
	WPEView *wv = WKViewGetView(wkview);
	if (wv)
		wpe_toplevel_resize(wpe_view_get_toplevel(wv), 640, 480);
	WKURLRef url = WKURLCreateWithUTF8CString(argv[1]);
	WKPageLoadURL(page, url);
	WKRelease(url);
	pending++;

	/* Page 2: the GObject API, same process, same display. */
	if (argc > 2 && *argv[2]) {
		WebKitWebView *view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display, NULL));
		g_signal_connect(view, "load-changed", G_CALLBACK(g_load_changed), NULL);
		webkit_web_view_load_uri(view, argv[2]);
		pending++;
	}

	g_timeout_add_seconds(argc > 3 ? atoi(argv[3]) : 40, timed_out, NULL);
	g_main_loop_run(loop);
	printf("wkc-test: %s\n", pending ? "FAIL" : "ok");
	return pending ? 1 : 0;
}
