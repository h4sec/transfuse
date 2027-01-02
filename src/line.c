// Sends requests with libcurl, which keeps a connection open for the next request to the same server.
// It takes the same settings as the program `curl`, and gives back what that would write.
// Without libcurl, src/net.blood starts the program instead. For Windows, see src/line_win.c.
#include <curl/curl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#ifdef __APPLE__
#define C(name) name
static bool have_curl(void) { return true; }
#else
#include <dlfcn.h>
// Distributions name the versions inside libcurl differently, so it is looked up when the app runs.
#define ALL(X) X(curl_global_init) X(curl_version_info) X(curl_easy_init) X(curl_easy_setopt) X(curl_easy_getinfo) X(curl_easy_cleanup) \
    X(curl_easy_strerror) X(curl_slist_append) X(curl_slist_free_all) X(curl_mime_init) X(curl_mime_addpart) X(curl_mime_name) \
    X(curl_mime_data) X(curl_mime_filedata) X(curl_mime_free) X(curl_multi_init) X(curl_multi_add_handle) X(curl_multi_remove_handle) \
    X(curl_multi_perform) X(curl_multi_poll) X(curl_multi_wakeup) X(curl_multi_info_read)
#define X(name) __typeof__(&name) name##_;
static struct { ALL(X) } lib;
#undef X
#define C(name) lib.name##_
static bool have_curl(void) {
    void *so = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
    if (!so) return false;
#define X(name) if (!(lib.name##_ = (__typeof__(&name))dlsym(so, #name))) return false;
    ALL(X)
#undef X
    return true;
}
#endif

#define MOST ((size_t)256 << 20)

typedef struct { char *at; size_t n, room; } Text;

typedef struct Job {
    struct Job *next;
    long long id;
    CURL *easy;
    struct curl_slist *headers;
    curl_mime *form;
    Text out, notes;
    char why[CURL_ERROR_SIZE];
    bool added, over, well, stop, report;
} Job;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t news = PTHREAD_COND_INITIALIZER;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static Job *jobs;
static CURLM *multi;
static long long last;

static bool add(Text *t, const char *from, size_t n) {
    if (n > MOST + 1 - t->n) return false;
    if (t->n + n > t->room) {
        size_t room = (t->n + n) * 2;
        char *at = realloc(t->at, room);
        if (!at) return false;
        t->at = at;
        t->room = room;
    }
    memcpy(t->at + t->n, from, n);
    t->n += n;
    return true;
}

static size_t tell(Job *j, Text *t, const char *from, size_t n) {
    pthread_mutex_lock(&lock);
    bool ok = add(t, from, n);
    pthread_cond_broadcast(&news);
    pthread_mutex_unlock(&lock);
    return ok ? n : 0;
}

static size_t on_body(char *from, size_t one, size_t n, void *j) { return tell(j, &((Job *)j)->out, from, one * n); }
static size_t on_head(char *from, size_t one, size_t n, void *j) { return tell(j, &((Job *)j)->notes, from, one * n); }

// The headers of the request, with the mark that `curl --verbose` puts in front of each line.
static int on_report(CURL *easy, curl_infotype kind, char *from, size_t n, void *j) {
    if (kind != CURLINFO_HEADER_OUT) return 0;
    for (size_t i = 0, end; i < n; i = end) {
        for (end = i; end < n && from[end++] != '\n';) {}
        tell(j, &((Job *)j)->notes, "> ", 2);
        tell(j, &((Job *)j)->notes, from + i, end - i);
    }
    return 0;
}

static void drop(Job *j) {
    if (j->easy) C(curl_easy_cleanup)(j->easy);
    if (j->headers) C(curl_slist_free_all)(j->headers);
    if (j->form) C(curl_mime_free)(j->form);
    j->easy = NULL;
    j->headers = NULL;
    j->form = NULL;
}

// The certificates of servers. Only a new connection tells its own, so they are kept for the requests that share it.
// Only the thread that sends uses them.
static struct { char *site, *cert; } seen[32];
static unsigned next_seen;

static void tell_cert(Job *j) {
    char *url = NULL;
    struct curl_certinfo *all = NULL;
    const char *cert = NULL;
    C(curl_easy_getinfo)(j->easy, CURLINFO_EFFECTIVE_URL, &url);
    if (!url || strncasecmp(url, "https://", 8)) return;
    size_t n = 8 + strcspn(url + 8, "/?#");
    C(curl_easy_getinfo)(j->easy, CURLINFO_CERTINFO, &all);
    if (all && all->num_of_certs > 0) { for (struct curl_slist *l = all->certinfo[0]; l; l = l->next) { if (!strncmp(l->data, "Cert:", 5)) cert = l->data + 5; } }
    unsigned i = 0;
    while (i < 32 && !(seen[i].site && strlen(seen[i].site) == n && !strncasecmp(seen[i].site, url, n))) i++;
    if (cert) {
        if (i == 32) i = next_seen++ % 32;
        free(seen[i].site);
        free(seen[i].cert);
        seen[i].site = strndup(url, n);
        seen[i].cert = strdup(cert);
    }
    if (!j->report || i == 32 || !seen[i].cert) return;
    tell(j, &j->notes, seen[i].cert, strlen(seen[i].cert));
    tell(j, &j->notes, "\n", 1);
}

// What `curl` would write at the end. Blood reads it in `Reply.of`.
static void finish(Job *j, CURLcode code) {
    char end[CURL_ERROR_SIZE + 400];
    size_t n = 0;
    long status = 0, head = 0;
    double t[6] = { 0 };
    static const CURLINFO times[] = { CURLINFO_TOTAL_TIME, CURLINFO_NAMELOOKUP_TIME, CURLINFO_CONNECT_TIME, CURLINFO_APPCONNECT_TIME, CURLINFO_STARTTRANSFER_TIME, CURLINFO_REDIRECT_TIME };
    C(curl_easy_getinfo)(j->easy, CURLINFO_RESPONSE_CODE, &status);
    C(curl_easy_getinfo)(j->easy, CURLINFO_HEADER_SIZE, &head);
    for (int i = 0; i < 6; i++) C(curl_easy_getinfo)(j->easy, times[i], &t[i]);
    tell_cert(j);
    if (code) n = (size_t)snprintf(end, sizeof end, "curl: (%d) %s\n", code, j->why[0] ? j->why : C(curl_easy_strerror)(code));
    n += (size_t)snprintf(end + n, sizeof end - n, "\n%03ld %f %f %f %f %f %f %ld", status, t[0], t[1], t[2], t[3], t[4], t[5], head);
    C(curl_multi_remove_handle)(multi, j->easy);
    // This also writes the cookies, which have to be there when the reply is.
    drop(j);
    pthread_mutex_lock(&lock);
    add(&j->notes, end, n);
    j->over = true;
    j->well = !code;
    pthread_cond_broadcast(&news);
    pthread_mutex_unlock(&lock);
}

static void *work(void *none) {
    for (;;) {
        pthread_mutex_lock(&lock);
        for (Job **at = &jobs; *at;) {
            Job *j = *at;
            if (j->stop) {
                *at = j->next;
                if (j->added && j->easy) C(curl_multi_remove_handle)(multi, j->easy);
                drop(j);
                free(j->out.at);
                free(j->notes.at);
                free(j);
                continue;
            }
            if (!j->added) { j->added = true; C(curl_multi_add_handle)(multi, j->easy); }
            at = &j->next;
        }
        pthread_mutex_unlock(&lock);
        int n;
        C(curl_multi_perform)(multi, &n);
        for (CURLMsg *m; (m = C(curl_multi_info_read)(multi, &n));) {
            if (m->msg != CURLMSG_DONE) continue;
            Job *j = NULL;
            CURLcode code = m->data.result;
            C(curl_easy_getinfo)(m->easy_handle, CURLINFO_PRIVATE, (char **)&j);
            finish(j, code);
        }
        C(curl_multi_poll)(multi, NULL, 0, 60000, NULL);
    }
    return NULL;
}

static void begin(void) {
    if (!have_curl() || C(curl_global_init)(CURL_GLOBAL_DEFAULT)) return;
    // The names of protocols are newer than the rest.
    if (C(curl_version_info)(CURLVERSION_NOW)->version_num < 0x075500 || !(multi = C(curl_multi_init)())) return;
    // A server that hangs up must not end the app. Only the new thread gets this setting.
    sigset_t pipe, old;
    sigemptyset(&pipe);
    sigaddset(&pipe, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &pipe, &old);
    pthread_t thread;
    if (pthread_create(&thread, NULL, work, NULL)) multi = NULL; else pthread_detach(thread);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
}

static bool is(const char *a, const char *b) { return !strcmp(a, b); }

// Splits `file:passphrase` as curl does, where a backslash keeps the colon after it.
static char *split_cert(char *v) {
    char *to = v;
    for (; *v; v++) {
        if (*v == '\\' && (v[1] == '\\' || v[1] == ':')) { *to++ = *++v; continue; }
        if (*v == ':') { *to = 0; return v + 1; }
        *to++ = *v;
    }
    *to = 0;
    return NULL;
}

static CURLcode add_part(Job *j, char *v, bool file) {
    char *eq = strchr(v, '=');
    if (!eq) return CURLE_BAD_FUNCTION_ARGUMENT;
    *eq++ = 0;
    if (!j->form) j->form = C(curl_mime_init)(j->easy);
    curl_mimepart *part = C(curl_mime_addpart)(j->form);
    C(curl_mime_name)(part, v);
    if (!file) return C(curl_mime_data)(part, eq, CURL_ZERO_TERMINATED);
    // `@"path"`
    char *to = eq;
    for (char *c = eq + 2; *c && *c != '"'; c++) { if (*c == '\\' && c[1]) c++; *to++ = *c; }
    *to = 0;
    return C(curl_mime_filedata)(part, eq);
}

static CURLcode send_file(Job *j, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return CURLE_READ_ERROR;
    Text t = { 0 };
    char some[16384];
    bool ok = true;
    for (size_t n; ok && (n = fread(some, 1, sizeof some, f)) > 0;) ok = add(&t, some, n);
    ok = ok && !ferror(f);
    fclose(f);
    CURLcode code = ok ? C(curl_easy_setopt)(j->easy, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)t.n) : CURLE_READ_ERROR;
    if (!code) code = C(curl_easy_setopt)(j->easy, CURLOPT_COPYPOSTFIELDS, t.at ? t.at : "");
    free(t.at);
    return code;
}

#define SET(option, value) C(curl_easy_setopt)(j->easy, option, value)

// One setting. `v` is empty for those without a value.
static CURLcode set(Job *j, const char *k, char *v, size_t n) {
    // `=https` allows only that one.
    if (is(k, "proto")) return SET(CURLOPT_PROTOCOLS_STR, v + 1);
    if (is(k, "proto-redir")) return SET(CURLOPT_REDIR_PROTOCOLS_STR, v + 1);
    if (is(k, "url")) return SET(CURLOPT_URL, v);
    if (is(k, "user-agent")) return SET(CURLOPT_USERAGENT, v);
    if (is(k, "compressed")) return SET(CURLOPT_ACCEPT_ENCODING, "");
    if (is(k, "connect-timeout")) return SET(CURLOPT_CONNECTTIMEOUT, atol(v));
    if (is(k, "max-time")) return SET(CURLOPT_TIMEOUT, atol(v));
    if (is(k, "max-redirs")) return SET(CURLOPT_MAXREDIRS, atol(v));
    if (is(k, "location")) return SET(CURLOPT_FOLLOWLOCATION, 1L);
    if (is(k, "no-location")) return SET(CURLOPT_FOLLOWLOCATION, 0L);
    if (is(k, "request")) return SET(CURLOPT_CUSTOMREQUEST, v);
    if (is(k, "head")) return SET(CURLOPT_NOBODY, 1L);
    if (is(k, "data-binary")) return send_file(j, v + 1);
    if (is(k, "form")) return add_part(j, v, true);
    if (is(k, "form-string")) return add_part(j, v, false);
    if (is(k, "user")) return SET(CURLOPT_USERPWD, v);
    if (is(k, "digest")) return SET(CURLOPT_HTTPAUTH, (long)CURLAUTH_DIGEST);
    if (is(k, "ntlm")) return SET(CURLOPT_HTTPAUTH, (long)CURLAUTH_NTLM);
    if (is(k, "aws-sigv4")) return SET(CURLOPT_AWS_SIGV4, v);
    if (is(k, "proxy")) return SET(CURLOPT_PROXY, v);
    if (is(k, "proxy-user")) return SET(CURLOPT_PROXYUSERPWD, v);
    if (is(k, "noproxy")) return SET(CURLOPT_NOPROXY, v);
    if (is(k, "cookie")) return SET(CURLOPT_COOKIEFILE, v);
    if (is(k, "cookie-jar")) return SET(CURLOPT_COOKIEJAR, v);
    if (is(k, "cert-type")) return SET(CURLOPT_SSLCERTTYPE, v);
    if (is(k, "key")) return SET(CURLOPT_SSLKEY, v);
    if (is(k, "pass")) return SET(CURLOPT_KEYPASSWD, v);
    if (is(k, "verbose")) { j->report = true; SET(CURLOPT_DEBUGFUNCTION, on_report); SET(CURLOPT_DEBUGDATA, j); return SET(CURLOPT_VERBOSE, 1L); }
    if (is(k, "insecure")) { SET(CURLOPT_SSL_VERIFYHOST, 0L); return SET(CURLOPT_SSL_VERIFYPEER, 0L); }
    if (is(k, "header")) {
        struct curl_slist *all = C(curl_slist_append)(j->headers, v);
        if (!all) return CURLE_OUT_OF_MEMORY;
        j->headers = all;
        return CURLE_OK;
    }
    if (is(k, "data-raw")) {
        CURLcode code = SET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)n);
        return code ? code : SET(CURLOPT_COPYPOSTFIELDS, v);
    }
    if (is(k, "cert")) {
        char *pass = split_cert(v);
        CURLcode code = SET(CURLOPT_SSLCERT, v);
        return code || !pass ? code : SET(CURLOPT_KEYPASSWD, pass);
    }
    // These say how the program writes, which is always the same here.
    if (is(k, "silent") || is(k, "show-error") || is(k, "globoff") || is(k, "no-buffer") || is(k, "dump-header") || is(k, "write-out") || is(k, "output")) return CURLE_OK;
    return CURLE_UNKNOWN_OPTION;
}

// Reads `name`, `name = 1` and `name = "value"`, one on each line, as `Request.curl_config` writes them.
static bool read_settings(Job *j, char *at) {
    while (*at) {
        char *line = at, *end = strchr(at, '\n'), *v = "";
        size_t n = 0;
        if (!end) end = at + strlen(at);
        at = *end ? end + 1 : end;
        *end = 0;
        char *eq = strstr(line, " = ");
        if (*line == '#' || !*line) continue;
        if (eq) {
            *eq = 0;
            v = eq + 3;
            if (*v == '"') {
                char *to = ++v, *from = v;
                for (; *from && *from != '"'; from++) {
                    if (*from == '\\' && from[1]) {
                        from++;
                        *to++ = *from == 'n' ? '\n' : *from == 'r' ? '\r' : *from == 't' ? '\t' : *from == 'v' ? '\v' : *from;
                    } else *to++ = *from;
                }
                *to = 0;
                n = (size_t)(to - v);
            }
        }
        CURLcode code = set(j, line, v, n);
        if (code) {
            char why[200];
            int many = snprintf(why, sizeof why, code == CURLE_READ_ERROR ? "curl: (26) Failed to open the file\n\n000 0 0" : "curl: option --%s: %s\n\n000 0 0", line, C(curl_easy_strerror)(code));
            add(&j->notes, why, (size_t)many < sizeof why ? (size_t)many : sizeof why - 1);
            return false;
        }
    }
    if (j->headers) SET(CURLOPT_HTTPHEADER, j->headers);
    if (j->form) SET(CURLOPT_MIMEPOST, j->form);
    return true;
}

// Starts a request and gives its number, or 0 if the program has to send it.
long long transfuse_keys_send(const unsigned char *text, size_t n) {
    pthread_once(&once, begin);
    if (!multi) return 0;
    Job *j = calloc(1, sizeof *j);
    char *copy = malloc(n + 1);
    if (!j || !copy || !(j->easy = C(curl_easy_init)())) { free(j); free(copy); return 0; }
    memcpy(copy, text, n);
    copy[n] = 0;
    SET(CURLOPT_PRIVATE, j);
    SET(CURLOPT_NOSIGNAL, 1L);
    SET(CURLOPT_NOPROGRESS, 1L);
    SET(CURLOPT_TCP_KEEPALIVE, 1L);
    // Requests that start together share a connection, if the server can do that.
    SET(CURLOPT_PIPEWAIT, 1L);
    SET(CURLOPT_CERTINFO, 1L);
    SET(CURLOPT_ERRORBUFFER, j->why);
    SET(CURLOPT_WRITEFUNCTION, on_body);
    SET(CURLOPT_WRITEDATA, j);
    SET(CURLOPT_HEADERFUNCTION, on_head);
    SET(CURLOPT_HEADERDATA, j);
    if (!read_settings(j, copy)) { drop(j); j->added = j->over = true; }
    // It can hold a password.
    memset(copy, 0, n);
    free(copy);
    pthread_mutex_lock(&lock);
    long long id = j->id = ++last;
    j->next = jobs;
    jobs = j;
    pthread_mutex_unlock(&lock);
    C(curl_multi_wakeup)(multi);
    return id;
}

static Job *find(long long id) {
    Job *j = jobs;
    while (j && j->id != id) j = j->next;
    return j;
}

// Takes what has come since the last time, of the body or of what curl writes beside it. 0 means nothing new, and -1 that it was the last.
long long transfuse_keys_came(long long id, int notes, unsigned char *out, size_t n) {
    pthread_mutex_lock(&lock);
    Job *j = find(id);
    long long got = -1;
    if (j) {
        Text *t = notes ? &j->notes : &j->out;
        if (n > t->n) n = t->n;
        got = n || !j->over ? (long long)n : -1;
        if (n) {
            memcpy(out, t->at, n);
            memmove(t->at, t->at + n, t->n - n);
            t->n -= n;
        }
    }
    pthread_mutex_unlock(&lock);
    return got;
}

// Waits until something comes, but not longer than `ms`.
void transfuse_keys_wait(long long id, int ms) {
    struct timeval now;
    gettimeofday(&now, NULL);
    long long us = now.tv_usec + ms * 1000LL;
    struct timespec end = { now.tv_sec + us / 1000000, us % 1000000 * 1000 };
    pthread_mutex_lock(&lock);
    Job *j = find(id);
    while (j && !j->over && !j->out.n && !j->notes.n && !pthread_cond_timedwait(&news, &lock, &end)) {}
    pthread_mutex_unlock(&lock);
}

bool transfuse_keys_stop(long long id) {
    pthread_mutex_lock(&lock);
    Job *j = find(id);
    bool well = j && j->well;
    if (j) j->stop = true;
    pthread_mutex_unlock(&lock);
    if (j) C(curl_multi_wakeup)(multi);
    return well;
}
