/*
 * net-probe: load one URL headless and report what the network stack did (E2).
 *
 *   net-probe URL [SECONDS]
 *
 * Prints load events, load-failed / load-failed-with-tls-errors, any
 * authentication request (with its scheme: 13 = server trust evaluation),
 * the title, and at load end the result of PROBE_JS (default: the title,
 * the navigation entry's protocol and the cookies). Env:
 *   PROBE_JS=...        JavaScript to evaluate at load end
 *   PROBE_WAIT_TITLE=1  wait for a title starting DONE/FAIL instead
 *   PROBE_TLS_IGNORE=1  webkit_network_session_set_tls_errors_policy(IGNORE)
 *   PROBE_TRUST=1       answer a server-trust challenge with "trust"
 *   PROBE_EPHEMERAL=1   an ephemeral network session
 *   PROBE_DATA=DIR      a persistent session in DIR (cookies across runs)
 * Exit 0 when the load finished without failing.
 */

#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>
#include <wpe/headless/wpe-headless.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GMainLoop *loop;
static int result = 1;
static int failed;

static void
quit_later(void)
{
	g_timeout_add(200, (GSourceFunc)g_main_loop_quit, loop);
}

static void
probed(GObject *object, GAsyncResult *res, gpointer data)
{
	GError *error = NULL;
	JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), res, &error);

	(void)data;
	if (!v) {
		printf("net-probe: probe failed: %s\n", error->message);
		g_error_free(error);
	} else {
		char *s = jsc_value_to_string(v);
		printf("net-probe: probe: %s\n", s);
		g_free(s);
		g_object_unref(v);
	}
	fflush(stdout);
	if (!getenv("PROBE_WAIT_TITLE"))
		quit_later();
}

static void
title_changed(WebKitWebView *view, GParamSpec *pspec, gpointer data)
{
	const char *t = webkit_web_view_get_title(view);

	(void)pspec; (void)data;
	if (!t || !*t)
		return;
	printf("net-probe: title: %s\n", t);
	fflush(stdout);
	if (getenv("PROBE_WAIT_TITLE")) {
		if (!strncmp(t, "DONE", 4)) {
			result = 0;
			quit_later();
		} else if (!strncmp(t, "FAIL", 4)) {
			result = 1;
			quit_later();
		}
	}
}

static void
load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
	const char *names[] = { "started", "redirected", "committed", "finished" };

	(void)data;
	printf("net-probe: load %s %s\n", names[event], webkit_web_view_get_uri(view));
	fflush(stdout);
	if (event == WEBKIT_LOAD_COMMITTED) {
		GTlsCertificate *cert = NULL;
		GTlsCertificateFlags flags = 0;
		if (webkit_web_view_get_tls_info(view, &cert, &flags))
			printf("net-probe: tls info: certificate %s, flags 0x%x\n", cert ? "yes" : "no", flags);
		else
			printf("net-probe: tls info: none\n");
	}
	if (event == WEBKIT_LOAD_FINISHED) {
		if (!failed && !getenv("PROBE_WAIT_TITLE"))
			result = 0;
		const char *js = getenv("PROBE_JS");
		if (!js)
			js = "JSON.stringify({title: document.title, protocol: (performance.getEntriesByType('navigation')[0]||{}).nextHopProtocol, cookie: document.cookie, url: location.href})";
		webkit_web_view_evaluate_javascript(view, js, -1, NULL, NULL, NULL, probed, NULL);
	}
}

static gboolean
load_failed(WebKitWebView *view, WebKitLoadEvent event, char *uri, GError *error, gpointer data)
{
	(void)view; (void)event; (void)data;
	failed = 1;
	result = 1;
	printf("net-probe: load-failed %s: [%s %d] %s\n", uri, g_quark_to_string(error->domain), error->code, error->message);
	fflush(stdout);
	return FALSE;
}

static gboolean
tls_failed(WebKitWebView *view, char *uri, GTlsCertificate *cert, GTlsCertificateFlags errors, gpointer data)
{
	(void)view; (void)cert; (void)data;
	failed = 1;
	printf("net-probe: load-failed-with-tls-errors %s: flags 0x%x\n", uri, errors);
	fflush(stdout);
	return FALSE;
}

static gboolean
authenticate(WebKitWebView *view, WebKitAuthenticationRequest *request, gpointer data)
{
	(void)view; (void)data;
	WebKitAuthenticationScheme s = webkit_authentication_request_get_scheme(request);
	printf("net-probe: authenticate: scheme %d host %s port %u\n", (int)s,
	    webkit_authentication_request_get_host(request), webkit_authentication_request_get_port(request));
	fflush(stdout);
	if (s == WEBKIT_AUTHENTICATION_SCHEME_SERVER_TRUST_EVALUATION_REQUESTED && getenv("PROBE_TRUST")) {
		WebKitCredential *c = webkit_credential_new("trust", "trust", WEBKIT_CREDENTIAL_PERSISTENCE_FOR_SESSION);
		webkit_authentication_request_authenticate(request, c);
		webkit_credential_free(c);
		printf("net-probe: authenticate: trusted\n");
		return TRUE;
	}
	if (getenv("PROBE_USER") && s != WEBKIT_AUTHENTICATION_SCHEME_SERVER_TRUST_EVALUATION_REQUESTED) {
		WebKitCredential *c = webkit_credential_new(getenv("PROBE_USER"), getenv("PROBE_PASS") ? getenv("PROBE_PASS") : "", WEBKIT_CREDENTIAL_PERSISTENCE_NONE);
		webkit_authentication_request_authenticate(request, c);
		webkit_credential_free(c);
		printf("net-probe: authenticate: answered\n");
		return TRUE;
	}
	return FALSE;
}

static gboolean
timed_out(gpointer data)
{
	(void)data;
	printf("net-probe: time limit\n");
	g_main_loop_quit(loop);
	return G_SOURCE_REMOVE;
}

int
main(int argc, char **argv)
{
	GError *error = NULL;
	WPEDisplay *display;
	WebKitNetworkSession *session;
	WebKitWebView *view;

	if (argc < 2) {
		fprintf(stderr, "usage: net-probe URL [SECONDS]\n");
		return 2;
	}
	display = wpe_display_headless_new();
	if (!wpe_display_connect(display, &error)) {
		fprintf(stderr, "net-probe: no headless display: %s\n", error->message);
		return 1;
	}
	if (getenv("PROBE_DATA"))
		session = webkit_network_session_new(getenv("PROBE_DATA"), getenv("PROBE_DATA"));
	else if (getenv("PROBE_EPHEMERAL"))
		session = webkit_network_session_new_ephemeral();
	else
		session = webkit_network_session_get_default();
	if (getenv("PROBE_TLS_IGNORE"))
		webkit_network_session_set_tls_errors_policy(session, WEBKIT_TLS_ERRORS_POLICY_IGNORE);

	WebKitSettings *settings = webkit_settings_new();
	webkit_settings_set_enable_write_console_messages_to_stdout(settings, TRUE);
	view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", display,
	    "network-session", session, "settings", settings, NULL));
	g_signal_connect(view, "notify::title", G_CALLBACK(title_changed), NULL);
	g_signal_connect(view, "load-changed", G_CALLBACK(load_changed), NULL);
	g_signal_connect(view, "load-failed", G_CALLBACK(load_failed), NULL);
	g_signal_connect(view, "load-failed-with-tls-errors", G_CALLBACK(tls_failed), NULL);
	g_signal_connect(view, "authenticate", G_CALLBACK(authenticate), NULL);

	loop = g_main_loop_new(NULL, FALSE);
	g_timeout_add_seconds(argc > 2 ? atoi(argv[2]) : 30, timed_out, NULL);
	webkit_web_view_load_uri(view, argv[1]);
	g_main_loop_run(loop);
	printf("net-probe: %s\n", result ? "FAIL" : "ok");
	return result;
}
