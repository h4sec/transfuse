// What src/line.c does on the other systems, with WinHTTP. It keeps connections open and has HTTP/2, which the curl of Windows lacks.
// It only takes what it does in the same way as curl. For the rest, such as a proxy, client certificates and
// sign-ins like Digest, `transfuse_keys_send` gives 0, and src/net.blood starts curl.
#define _CRT_SECURE_NO_WARNINGS
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <windows.h>
#include <winhttp.h>
#include <shlwapi.h>
#pragma comment(lib, "crypt32")

#define MOST ((size_t)256 << 20)

typedef struct { char *at; size_t n, room; } Text;

typedef struct Job {
    struct Job *next;
    long long id;
    HINTERNET line, ask;
    Text out, notes, headers, body;
    wchar_t *url, *jar, method[32];
    char *cert;
    size_t head;
    bool has_body, no_type, follow, report, insecure, only_head, only_https, over, well, stop, late, gone;
    DWORD trouble;
    unsigned long long limit, since, found, linked, sent;
} Job;

static SRWLOCK lock = SRWLOCK_INIT;
static CONDITION_VARIABLE news = CONDITION_VARIABLE_INIT;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static HINTERNET session;
static Job *jobs;
static long long last;

static unsigned long long now_us(void) {
    LARGE_INTEGER t, one;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&one);
    return (unsigned long long)((double)t.QuadPart * 1e6 / (double)one.QuadPart);
}

static bool add(Text *t, const char *from, size_t n) {
    if (n > MOST + 1 - t->n) return false;
    if (t->n + n + 1 > t->room) {
        size_t room = (t->n + n + 1) * 2;
        char *at = realloc(t->at, room);
        if (!at) return false;
        t->at = at;
        t->room = room;
    }
    memcpy(t->at + t->n, from, n);
    t->n += n;
    t->at[t->n] = 0;
    return true;
}

#include "jar.h"

static bool tell(Text *t, const char *from, size_t n) {
    AcquireSRWLockExclusive(&lock);
    bool ok = add(t, from, n);
    WakeAllConditionVariable(&news);
    ReleaseSRWLockExclusive(&lock);
    return ok;
}

static wchar_t *wide(const char *from) {
    int n = MultiByteToWideChar(CP_UTF8, 0, from, -1, NULL, 0);
    wchar_t *to = malloc(sizeof(wchar_t) * (size_t)(n + 1));
    if (to) MultiByteToWideChar(CP_UTF8, 0, from, -1, to, n);
    return to;
}

static char *narrow(const wchar_t *from) {
    int n = WideCharToMultiByte(CP_UTF8, 0, from, -1, NULL, 0, NULL, NULL);
    char *to = malloc((size_t)n + 1);
    if (to) WideCharToMultiByte(CP_UTF8, 0, from, -1, to, n, NULL, NULL);
    return to;
}

static void CALLBACK on_step(HINTERNET h, DWORD_PTR job, DWORD what, void *info, DWORD n) {
    Job *j = (Job *)job;
    if (!j) return;
    if (what == WINHTTP_CALLBACK_STATUS_NAME_RESOLVED) j->found = now_us();
    if (what == WINHTTP_CALLBACK_STATUS_CONNECTED_TO_SERVER) j->linked = now_us();
    if (what == WINHTTP_CALLBACK_STATUS_SENDING_REQUEST && !j->sent) j->sent = now_us();
    if (what == WINHTTP_CALLBACK_STATUS_SECURE_FAILURE) j->trouble = *(DWORD *)info;
}

static BOOL CALLBACK begin(INIT_ONCE *o, void *a, void **b) {
    // Curl takes a proxy from these.
    static const wchar_t *const names[] = { L"http_proxy", L"https_proxy", L"all_proxy" };
    for (int i = 0; i < 3; i++) { if (GetEnvironmentVariableW(names[i], NULL, 0) > 1) return TRUE; }
    HINTERNET s = WinHttpOpen(NULL, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return TRUE;
    DWORD two = WINHTTP_PROTOCOL_FLAG_HTTP2, pack = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(s, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &two, sizeof two);
    // `localhost` has two addresses, and many servers only answer on the second. Without this, that takes two seconds.
    BOOL both = TRUE;
    WinHttpSetOption(s, WINHTTP_OPTION_IPV6_FAST_FALLBACK, &both, sizeof both);
    if (!WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &pack, sizeof pack)) { WinHttpCloseHandle(s); return TRUE; }
    WinHttpSetStatusCallback(s, on_step, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0);
    session = s;
    return TRUE;
}

static void drop(Job *j) {
    free(j->out.at);
    free(j->notes.at);
    free(j->headers.at);
    free(j->body.at);
    free(j->url);
    free(j->jar);
    free(j->cert);
    free(j);
}

// The handles can be closed by another thread, to stop what is going on.
static void hang_up(Job *j) {
    AcquireSRWLockExclusive(&lock);
    HINTERNET ask = j->ask, line = j->line;
    j->ask = j->line = NULL;
    ReleaseSRWLockExclusive(&lock);
    if (ask) WinHttpCloseHandle(ask);
    if (line) WinHttpCloseHandle(line);
}

static wchar_t *headers_of(HINTERNET ask, DWORD which) {
    DWORD n = 0;
    WinHttpQueryHeaders(ask, which, WINHTTP_HEADER_NAME_BY_INDEX, NULL, &n, WINHTTP_NO_HEADER_INDEX);
    wchar_t *text = n ? malloc(n + sizeof(wchar_t)) : NULL;
    if (text && !WinHttpQueryHeaders(ask, which, WINHTTP_HEADER_NAME_BY_INDEX, text, &n, WINHTTP_NO_HEADER_INDEX)) { free(text); text = NULL; }
    return text;
}

static bool starts(const char *line, const char *name) { return !_strnicmp(line, name, strlen(name)); }

static bool has(Text *t, const char *name) {
    for (char *line = t->at; line && *line;) {
        if (starts(line, name)) return true;
        line = strstr(line, "\r\n");
        if (line) line += 2;
    }
    return false;
}

// Takes out the headers that start with `name`.
static void without(Text *t, const char *name) {
    char *to = t->at;
    for (char *line = t->at; line && *line;) {
        char *end = strstr(line, "\r\n");
        size_t n = end ? (size_t)(end - line) + 2 : strlen(line);
        if (!starts(line, name)) { memmove(to, line, n); to += n; }
        line += n;
    }
    if (to) { *to = 0; t->n = (size_t)(to - t->at); }
}

// Two requests must not write the cookies at the same time.
static SRWLOCK jar_lock = SRWLOCK_INIT;

// Reads the file with the cookies. Says false if they are off.
static bool read_jar(const wchar_t *path, Text *jar) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    char some[16384];
    DWORD n = 0;
    bool ok = true;
    while (ok && (ok = ReadFile(f, some, sizeof some, &n, NULL)) && n) ok = add(jar, some, n);
    CloseHandle(f);
    return ok && !(jar->n && starts(jar->at, "off") && jar->n == 3 + strspn(jar->at + 3, " \r\n"));
}

static void write_jar(const wchar_t *path, const Text *jar) {
    size_t room = wcslen(path) + 30;
    wchar_t *new = malloc(sizeof(wchar_t) * room);
    if (!new) return;
    swprintf(new, room, L"%ls.%lu.new", path, GetCurrentProcessId());
    HANDLE f = CreateFileW(new, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD n = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, jar->at, (DWORD)jar->n, &n, NULL) && n == jar->n, moved = false;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    // The app can be reading the old one.
    for (int i = 0; ok && !moved && i < 20; i++) { if (!(moved = MoveFileExW(new, path, MOVEFILE_REPLACE_EXISTING))) Sleep(5); }
    if (!moved) DeleteFileW(new);
    free(new);
}

typedef struct { bool safe; wchar_t host[256]; INTERNET_PORT port; const wchar_t *path; } Place;

static bool place_of(const wchar_t *url, Place *p) {
    if (!_wcsnicmp(url, L"https://", 8)) { p->safe = true; url += 8; }
    else if (!_wcsnicmp(url, L"http://", 7)) { p->safe = false; url += 7; }
    else return false;
    size_t n = wcscspn(url, L"/?#");
    if (!n || n > 255 || wmemchr(url, L'@', n)) return false;
    wmemcpy(p->host, url, n);
    p->host[n] = 0;
    p->path = url + n;
    p->port = p->safe ? 443 : 80;
    wchar_t *colon = wcsrchr(p->host, L':');
    if (colon && !wcschr(colon, L']')) {
        if (colon[1]) {
            wchar_t *end;
            unsigned long port = wcstoul(colon + 1, &end, 10);
            if (*end || !port || port > 65535) return false;
            p->port = (INTERNET_PORT)port;
        }
        *colon = 0;
    }
    return p->host[0] != 0;
}

// The cookies aren't among `headers`, because a redirect can lead to a server that must not get them.
static bool add_cookies(Job *j, HINTERNET ask, Bit host, Bit path, bool safe) {
    Text jar = { 0 }, line = { 0 };
    AcquireSRWLockExclusive(&jar_lock);
    bool ok = read_jar(j->jar, &jar);
    ReleaseSRWLockExclusive(&jar_lock);
    if (ok && jar.n && add(&line, "Cookie: ", 8) && cookies_for(jar.at, host, path, safe, time(NULL), &line) && line.n > 8) {
        wchar_t *all = wide(line.at);
        ok = all && WinHttpAddRequestHeaders(ask, all, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        free(all);
    } else ok = true;
    free(jar.at);
    free(line.at);
    return ok;
}

static void keep_cookies(Job *j, const char *headers, Bit host, Bit path, bool safe) {
    Text jar = { 0 };
    bool new = false;
    Bit line;
    if (!StrStrIA(headers, "\nSet-Cookie:")) return;
    AcquireSRWLockExclusive(&jar_lock);
    if (read_jar(j->jar, &jar)) {
        while (next_line(&headers, &line)) { if (line.n > 11 && starts(line.at, "Set-Cookie:")) new = take_cookie(&jar, trim((Bit){ line.at + 11, line.n - 11 }), host, path, safe, time(NULL)) || new; }
        if (new) write_jar(j->jar, &jar);
    }
    ReleaseSRWLockExclusive(&jar_lock);
    free(jar.at);
}

// Keeps the certificate of the server, if this request is encrypted.
static void keep_cert(Job *j, HINTERNET ask, bool safe) {
    PCCERT_CONTEXT c = NULL;
    DWORD n = sizeof c, how = CRYPT_STRING_BASE64HEADER | CRYPT_STRING_NOCR;
    free(j->cert);
    j->cert = NULL;
    if (!safe || !WinHttpQueryOption(ask, WINHTTP_OPTION_SERVER_CERT_CONTEXT, &c, &n) || !c) return;
    if (CryptBinaryToStringA(c->pbCertEncoded, c->cbCertEncoded, how, NULL, &n) && (j->cert = malloc((size_t)n + 1)) && !CryptBinaryToStringA(c->pbCertEncoded, c->cbCertEncoded, how, j->cert, &n)) { free(j->cert); j->cert = NULL; }
    CertFreeCertificateContext(c);
}

// Sends one request and takes in its reply. Gives where a redirect leads to, which has to be freed.
static bool once_to(Job *j, long *status, wchar_t **to) {
    Place p;
    if (!place_of(j->url, &p)) { SetLastError(ERROR_WINHTTP_INVALID_URL); return false; }
    wchar_t *path = malloc(sizeof(wchar_t) * (wcslen(p.path) + 2));
    if (!path) return false;
    swprintf(path, wcslen(p.path) + 2, L"%ls%ls", *p.path == L'/' ? L"" : L"/", p.path);
    path[wcscspn(path, L"#")] = 0;
    HINTERNET line = WinHttpConnect(session, p.host, p.port, 0);
    HINTERNET ask = line ? WinHttpOpenRequest(line, j->method, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, (p.safe ? WINHTTP_FLAG_SECURE : 0) | WINHTTP_FLAG_ESCAPE_DISABLE | WINHTTP_FLAG_ESCAPE_DISABLE_QUERY) : NULL;
    DWORD failed = GetLastError();
    free(path);
    AcquireSRWLockExclusive(&lock);
    bool stop = j->stop || j->late;
    if (!stop) { j->line = line; j->ask = ask; }
    ReleaseSRWLockExclusive(&lock);
    if (stop || !ask) {
        if (stop && ask) WinHttpCloseHandle(ask);
        if (stop && line) WinHttpCloseHandle(line);
        SetLastError(failed);
        return false;
    }
    // Windows would sign in to servers of a company by itself, and keep cookies.
    DWORD off = WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS, check = WINHTTP_ENABLE_SSL_REVOCATION;
    DWORD any = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID | SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
    DWORD_PTR me = (DWORD_PTR)j;
    if (!WinHttpSetOption(ask, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off)) return false;
    if (p.safe && !WinHttpSetOption(ask, j->insecure ? WINHTTP_OPTION_SECURITY_FLAGS : WINHTTP_OPTION_ENABLE_FEATURE, j->insecure ? &any : &check, sizeof(DWORD))) return false;
    WinHttpSetOption(ask, WINHTTP_OPTION_CONTEXT_VALUE, &me, sizeof me);
    // The time limit of the whole request is kept by `transfuse_keys_came`.
    WinHttpSetTimeouts(ask, 30000, 30000, 0, 0);
    if (j->headers.n) {
        wchar_t *all = wide(j->headers.at);
        bool ok = all && WinHttpAddRequestHeaders(ask, all, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        free(all);
        if (!ok) return false;
    }
    char *host = j->jar ? narrow(p.host) : NULL, *asked = j->jar ? narrow(p.path) : NULL;
    bool jar = host && asked;
    Bit site = bit(jar ? host : ""), at = bit(jar ? asked : "");
    if (site.n > 2 && *site.at == '[') { site.at++; site.n -= 2; }
    if (jar && !add_cookies(j, ask, site, at, p.safe)) { free(host); free(asked); return false; }
    j->sent = j->found = j->linked = 0;
    bool came = WinHttpSendRequest(ask, WINHTTP_NO_ADDITIONAL_HEADERS, 0, j->has_body && j->body.n ? j->body.at : WINHTTP_NO_REQUEST_DATA, j->has_body ? (DWORD)j->body.n : 0, j->has_body ? (DWORD)j->body.n : 0, me) && WinHttpReceiveResponse(ask, NULL);
    DWORD why = GetLastError();
    if (came && jar) {
        wchar_t *got = headers_of(ask, WINHTTP_QUERY_RAW_HEADERS_CRLF);
        char *text = got ? narrow(got) : NULL;
        if (text) keep_cookies(j, text, site, at, p.safe);
        free(got);
        free(text);
    }
    free(host);
    free(asked);
    if (!came) { SetLastError(why); return false; }
    if (j->report) keep_cert(j, ask, p.safe);

    DWORD code = 0, n = sizeof code, used = 0, used_n = sizeof used;
    WinHttpQueryHeaders(ask, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &n, WINHTTP_NO_HEADER_INDEX);
    WinHttpQueryOption(ask, WINHTTP_OPTION_HTTP_PROTOCOL_USED, &used, &used_n);
    *status = (long)code;
    const char *two = used & WINHTTP_PROTOCOL_FLAG_HTTP2 ? "HTTP/2" : NULL;
    if (j->report) {
        // Windows doesn't tell the first line, and leaves out the headers that it adds last.
        wchar_t *sent = headers_of(ask, WINHTTP_QUERY_RAW_HEADERS_CRLF | WINHTTP_QUERY_FLAG_REQUEST_HEADERS);
        char *text = sent ? narrow(sent) : NULL, *method = narrow(j->method), *where = narrow(p.path), *name = narrow(p.host);
        char top[64];
        tell(&j->notes, "> ", 2);
        tell(&j->notes, method, strlen(method));
        tell(&j->notes, *where == '/' ? " " : " /", *where == '/' ? 1 : 2);
        tell(&j->notes, where, strcspn(where, "#"));
        snprintf(top, sizeof top, " %s\n> Host: ", two ? two : "HTTP/1.1");
        tell(&j->notes, top, strlen(top));
        tell(&j->notes, name, strlen(name));
        if (p.port != (p.safe ? 443 : 80)) { snprintf(top, sizeof top, ":%u", p.port); tell(&j->notes, top, strlen(top)); }
        tell(&j->notes, "\n", 1);
        for (char *at = text; at && *at;) {
            size_t k = strcspn(at, "\r\n");
            if (k && !starts(at, "Host:") && memchr(at, ':', k)) { tell(&j->notes, "> ", 2); tell(&j->notes, at, k); tell(&j->notes, "\n", 1); }
            at += k;
            at += strspn(at, "\r\n");
        }
        if (j->has_body && !(text && StrStrIA(text, "Content-Length:"))) { snprintf(top, sizeof top, "> Content-Length: %zu\n", j->body.n); tell(&j->notes, top, strlen(top)); }
        tell(&j->notes, "> \n", 3);
        free(sent);
        free(text);
        free(method);
        free(where);
        free(name);
    }
    // The headers go in front of the body, as with curl on Windows.
    wchar_t *got = headers_of(ask, WINHTTP_QUERY_RAW_HEADERS_CRLF);
    char *text = got ? narrow(got) : NULL;
    free(got);
    if (text) {
        const char *rest = two ? text + strcspn(text, " \r") : text;
        if (two) { tell(&j->out, two, strlen(two)); j->head += strlen(two); }
        tell(&j->out, rest, strlen(rest));
        j->head += strlen(rest);
        free(text);
    }
    if (j->follow && code >= 300 && code < 400 && code != 304) {
        wchar_t *where = headers_of(ask, WINHTTP_QUERY_LOCATION);
        if (where && *where) { *to = where; return true; }
        free(where);
    }
    for (char *some = NULL;;) {
        if (!WinHttpQueryDataAvailable(ask, &n)) { free(some); return false; }
        if (!n) { free(some); return true; }
        if (!some && !(some = malloc(65536))) return false;
        DWORD here = 0;
        if (!WinHttpReadData(ask, some, n < 65536 ? n : 65536, &here) || (here && !tell(&j->out, some, here))) { free(some); return false; }
    }
}

// The same words as curl, where the app or its tests look for them.
static int explain(Job *j, DWORD failed, char *out, size_t n) {
    char *url = narrow(j->url);
    Place p = { 0 };
    char *host = place_of(j->url, &p) ? narrow(p.host) : NULL;
    const char *name = host ? host : "";
    int k;
    if (j->late) k = snprintf(out, n, "curl: (28) Operation timed out\n");
    else switch (failed) {
        case ERROR_WINHTTP_TIMEOUT: k = snprintf(out, n, "curl: (28) Connection timed out\n"); break;
        case ERROR_WINHTTP_NAME_NOT_RESOLVED: k = snprintf(out, n, "curl: (6) Could not resolve host: %s\n", name); break;
        case ERROR_WINHTTP_CANNOT_CONNECT: k = snprintf(out, n, "curl: (7) Failed to connect to %s port %u: Could not connect to server\n", name, p.port); break;
        case ERROR_WINHTTP_INVALID_URL: k = snprintf(out, n, "curl: (3) The address can't be used\n"); break;
        case ERROR_WINHTTP_REDIRECT_FAILED: k = snprintf(out, n, "curl: (47) Maximum (10) redirects followed\n"); break;
        case ERROR_WINHTTP_CONNECTION_ERROR: k = snprintf(out, n, "curl: (56) The server closed the connection\n"); break;
        case ERROR_WINHTTP_SECURE_FAILURE:
            k = snprintf(out, n, "curl: (60) SSL certificate problem: %s\n", j->trouble & WINHTTP_CALLBACK_STATUS_FLAG_CERT_DATE_INVALID ? "certificate has expired"
                : j->trouble & WINHTTP_CALLBACK_STATUS_FLAG_CERT_CN_INVALID ? "it is for another server"
                : j->trouble & WINHTTP_CALLBACK_STATUS_FLAG_INVALID_CA ? "Windows doesn't trust who made it"
                : j->trouble & WINHTTP_CALLBACK_STATUS_FLAG_CERT_REVOKED ? "it was revoked"
                : j->trouble & WINHTTP_CALLBACK_STATUS_FLAG_CERT_REV_FAILED ? "Windows could not check if it was revoked" : "the connection could not be encrypted");
            break;
        default: k = snprintf(out, n, "curl: (56) Windows could not get the reply (%lu)\n", failed);
    }
    free(url);
    free(host);
    return k < 0 ? 0 : (size_t)k < n ? k : (int)n - 1;
}

static DWORD WINAPI work(void *job) {
    Job *j = job;
    long status = 0;
    bool ok = false;
    DWORD failed = 0;
    unsigned long long redirects = 0;
    for (int hops = 0;; hops++) {
        wchar_t *to = NULL;
        ok = once_to(j, &status, &to);
        failed = GetLastError();
        if (!ok || !to) break;
        hang_up(j);
        wchar_t new[4096];
        DWORD n = 4096;
        Place from, next;
        bool good = SUCCEEDED(UrlCombineW(j->url, to, new, &n, URL_DONT_SIMPLIFY)) && place_of(j->url, &from) && place_of(new, &next);
        free(to);
        if (!good || (j->only_https && !next.safe)) { ok = false; failed = ERROR_WINHTTP_INVALID_URL; break; }
        if (hops == 10) { ok = false; failed = ERROR_WINHTTP_REDIRECT_FAILED; break; }
        // Another server must not get what signs in to this one.
        if (_wcsicmp(from.host, next.host) || from.port != next.port || from.safe != next.safe) { without(&j->headers, "Authorization:"); without(&j->headers, "Cookie:"); }
        if (status == 303 || (status <= 302 && !wcscmp(j->method, L"POST"))) {
            if (!j->only_head) wcscpy(j->method, L"GET");
            if (j->has_body) { j->has_body = false; without(&j->headers, "Content-Type:"); }
        }
        free(j->url);
        if (!(j->url = _wcsdup(new))) { ok = false; break; }
        redirects = now_us() - j->since;
    }
    hang_up(j);
    char end[1200];
    unsigned long long now = now_us(), since = j->since;
    int n = ok ? 0 : explain(j, failed, end, 700);
#define S(t) ((t) > since ? (double)((t) - since) / 1e6 : 0.0)
    n += snprintf(end + n, sizeof end - (size_t)n, "\n%03ld %f %f %f %f %f %f %zu", status, S(now), S(j->found), S(j->linked), j->linked ? S(j->sent) : 0.0, S(j->sent), (double)redirects / 1e6, j->head);
    AcquireSRWLockExclusive(&lock);
    if (j->cert) add(&j->notes, j->cert, strlen(j->cert));
    add(&j->notes, end, (size_t)n);
    j->well = ok;
    j->over = true;
    bool gone = j->gone;
    WakeAllConditionVariable(&news);
    ReleaseSRWLockExclusive(&lock);
    if (gone) drop(j);
    return 0;
}

static bool is(const char *a, const char *b) { return !strcmp(a, b); }

static bool plain(const char *v) {
    for (; *v; v++) { if ((unsigned char)*v > 126 || (unsigned char)*v < 32) return false; }
    return true;
}

// One of curl's settings. Says whether WinHTTP does the same.
static bool set(Job *j, const char *k, char *v, size_t n) {
    if (is(k, "url")) {
        if (!plain(v) || strchr(v, ' ')) return false;
        char *whole = malloc(n + 8);
        if (!whole) return false;
        snprintf(whole, n + 8, "%s%s", strstr(v, "://") ? "" : "http://", v);
        j->url = wide(whole);
        free(whole);
        Place p;
        return j->url && place_of(j->url, &p);
    }
    if (is(k, "user-agent")) { add(&j->headers, "User-Agent: ", 12); add(&j->headers, v, n); return add(&j->headers, "\r\n", 2); }
    if (is(k, "header")) {
        if (!plain(v)) return false;
        char *colon = strchr(v, ':');
        // `Name:` keeps curl from adding that header. WinHTTP never adds these two.
        if (is(v, "Expect:")) return true;
        if (is(v, "Content-Type:")) { j->no_type = true; return true; }
        if (!colon || !colon[1 + strspn(colon + 1, " ")] || starts(v, "Host:") || starts(v, "Content-Length:") || starts(v, "Transfer-Encoding:") || starts(v, "Accept-Encoding:") || starts(v, "Connection:") || starts(v, "Expect:")) return false;
        if (starts(v, "User-Agent:")) without(&j->headers, "User-Agent:");
        return add(&j->headers, v, n) && add(&j->headers, "\r\n", 2);
    }
    if (is(k, "request")) { if (n > 30 || !plain(v)) return false; swprintf(j->method, 32, L"%hs", v); return true; }
    if (is(k, "head")) { j->only_head = true; wcscpy(j->method, L"HEAD"); return true; }
    if (is(k, "data-raw")) { j->has_body = true; if (!j->method[0]) wcscpy(j->method, L"POST"); return add(&j->body, v, n); }
    // Both are the same file. See `cookie_config`.
    if (is(k, "cookie") || is(k, "cookie-jar")) { free(j->jar); return (j->jar = wide(v)) != NULL; }
    if (is(k, "location")) { j->follow = true; return true; }
    if (is(k, "no-location")) { j->follow = false; return true; }
    if (is(k, "verbose")) { j->report = true; return true; }
    if (is(k, "insecure")) { j->insecure = true; return true; }
    if (is(k, "max-time")) { j->limit = strtoull(v, NULL, 10) * 1000000; return true; }
    if (is(k, "proto")) { j->only_https = is(v, "=https"); return true; }
    return is(k, "proto-redir") || is(k, "compressed") || is(k, "connect-timeout") || is(k, "max-redirs") || is(k, "silent") || is(k, "show-error") || is(k, "globoff") || is(k, "no-buffer")
        || is(k, "dump-header") || is(k, "write-out") || is(k, "output") || is(k, "noproxy");
}

// See `read_settings` in src/line.c.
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
        if (!set(j, line, v, n)) return false;
    }
    if (!j->url) return false;
    if (!j->method[0]) wcscpy(j->method, L"GET");
    if (j->has_body && !j->no_type && !has(&j->headers, "Content-Type:")) add(&j->headers, "Content-Type: application/x-www-form-urlencoded\r\n", 49);
    if (!has(&j->headers, "Accept:")) add(&j->headers, "Accept: */*\r\n", 13);
    return true;
}

long long transfuse_keys_send(const unsigned char *text, size_t n) {
    InitOnceExecuteOnce(&once, begin, NULL, NULL);
    if (!session) return 0;
    Job *j = calloc(1, sizeof *j);
    char *copy = malloc(n + 1);
    bool ok = j && copy;
    if (ok) {
        memcpy(copy, text, n);
        copy[n] = 0;
        ok = read_settings(j, copy);
        SecureZeroMemory(copy, n);
    }
    free(copy);
    if (ok) {
        j->since = now_us();
        AcquireSRWLockExclusive(&lock);
        j->id = ++last;
        j->next = jobs;
        jobs = j;
        ReleaseSRWLockExclusive(&lock);
        long long id = j->id;
        HANDLE thread = CreateThread(NULL, 0, work, j, 0, NULL);
        if (thread) { CloseHandle(thread); return id; }
        AcquireSRWLockExclusive(&lock);
        for (Job **at = &jobs; *at; at = &(*at)->next) { if (*at == j) { *at = j->next; break; } }
        ReleaseSRWLockExclusive(&lock);
    }
    if (j) drop(j);
    return 0;
}

static Job *find(long long id) {
    Job *j = jobs;
    while (j && j->id != id) j = j->next;
    return j;
}

long long transfuse_keys_came(long long id, int notes, unsigned char *out, size_t n) {
    AcquireSRWLockExclusive(&lock);
    Job *j = find(id);
    long long got = -1;
    bool late = false;
    if (j) {
        Text *t = notes ? &j->notes : &j->out;
        if (n > t->n) n = t->n;
        got = n || !j->over ? (long long)n : -1;
        if (n) {
            memcpy(out, t->at, n);
            memmove(t->at, t->at + n, t->n - n);
            t->n -= n;
        }
        if (!j->over && !j->late && j->limit && now_us() - j->since > j->limit) late = j->late = true;
    }
    ReleaseSRWLockExclusive(&lock);
    // Only the thread that asks for the reply takes a request away, so it is still there.
    if (late) hang_up(j);
    return got;
}

void transfuse_keys_wait(long long id, int ms) {
    unsigned long long end = GetTickCount64() + (unsigned)ms;
    AcquireSRWLockExclusive(&lock);
    Job *j = find(id);
    while (j && !j->over && !j->out.n && !j->notes.n) {
        unsigned long long now = GetTickCount64();
        if (now >= end || !SleepConditionVariableSRW(&news, &lock, (DWORD)(end - now), 0)) break;
    }
    ReleaseSRWLockExclusive(&lock);
}

bool transfuse_keys_stop(long long id) {
    AcquireSRWLockExclusive(&lock);
    Job *j = NULL;
    for (Job **at = &jobs; *at; at = &(*at)->next) { if ((*at)->id == id) { j = *at; *at = j->next; break; } }
    bool well = j && j->well, over = j && j->over;
    HINTERNET ask = NULL, line = NULL;
    if (j && !over) {
        // Its thread frees the rest.
        j->stop = j->gone = true;
        ask = j->ask;
        line = j->line;
        j->ask = j->line = NULL;
    }
    ReleaseSRWLockExclusive(&lock);
    if (ask) WinHttpCloseHandle(ask);
    if (line) WinHttpCloseHandle(line);
    if (over) drop(j);
    return well;
}
