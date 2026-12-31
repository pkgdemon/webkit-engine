#include <curl/curl.h>
#include <stdio.h>
int main(int c, char **v) {
	CURL *h = curl_easy_init();
	struct curl_slist *l = NULL;
	curl_easy_setopt(h, CURLOPT_URL, v[1]);
	l = curl_slist_append(l, "Accept: text/html");
	curl_easy_setopt(h, CURLOPT_HTTPHEADER, l);
	curl_slist_append(l, "User-Agent: wave-test");
	curl_slist_append(l, "X-Two: 2");
	if (c > 2) curl_easy_setopt(h, CURLOPT_HTTPHEADER, l);
	CURLcode r = curl_easy_perform(h);
	printf("\nrc=%d %s\n", r, curl_version());
	return 0;
}
