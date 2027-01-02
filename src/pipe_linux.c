// Connections for WebSockets and gRPC on Linux, see src/pipe.h. OpenSSL does the encryption and checks the certificate.
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

static pthread_mutex_t pipe_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&pipe_lock)
#define UNLOCK() pthread_mutex_unlock(&pipe_lock)
// `turn` is what OpenSSL waits for when reading needs to write first.
typedef struct { int line, bell[2]; void *ctx, *ssl; short turn; } OWN;
#include "pipe.h"

// The library is looked up when the app runs, because its version is another one in older systems.
#define ALL(X) \
    X(int, OPENSSL_init_ssl, (unsigned long long, const void *)) \
    X(const void *, TLS_client_method, (void)) \
    X(void *, SSL_CTX_new, (const void *)) \
    X(void, SSL_CTX_free, (void *)) \
    X(int, SSL_CTX_set_default_verify_paths, (void *)) \
    X(void *, SSL_new, (void *)) \
    X(void, SSL_free, (void *)) \
    X(int, SSL_set_fd, (void *, int)) \
    X(long, SSL_ctrl, (void *, int, long, void *)) \
    X(void, SSL_set_verify, (void *, int, void *)) \
    X(int, SSL_set1_host, (void *, const char *)) \
    X(void *, SSL_get0_param, (void *)) \
    X(int, X509_VERIFY_PARAM_set1_ip_asc, (void *, const char *)) \
    X(int, SSL_set_alpn_protos, (void *, const unsigned char *, unsigned)) \
    X(void, SSL_get0_alpn_selected, (const void *, const unsigned char **, unsigned *)) \
    X(int, SSL_connect, (void *)) \
    X(int, SSL_read, (void *, void *, int)) \
    X(int, SSL_write, (void *, const void *, int)) \
    X(int, SSL_get_error, (const void *, int)) \
    X(long, SSL_get_verify_result, (const void *)) \
    X(const char *, X509_verify_cert_error_string, (long)) \
    X(void, ERR_clear_error, (void))
#define X(type, name, of) static type (*name) of;
ALL(X)
#undef X
static void wake(Pipe *p) { if (write(p->own.bell[1], "", 1) < 0) {} }

static bool have_ssl, leaving;
static int using_ssl;

// OpenSSL frees what it has when the app quits. The connections have to be done with it by then.
static void finish_ssl(void) {
    LOCK();
    leaving = true;
    for (Pipe *p = pipes; p; p = p->next) { p->stop = true; if (!p->over) wake(p); }
    UNLOCK();
    for (int i = 0; i < 5000; i++) {
        LOCK();
        bool done = !using_ssl;
        UNLOCK();
        if (done) return;
        usleep(1000);
    }
}

static void find_ssl(void) {
    void *so = dlopen("libssl.so.3", RTLD_NOW | RTLD_LOCAL);
    if (!so) so = dlopen("libssl.so.1.1", RTLD_NOW | RTLD_LOCAL);
    if (!so) return;
#define X(type, name, of) if (!(name = (type (*) of)dlsym(so, #name))) return;
    ALL(X)
#undef X
    // This one runs before OpenSSL's own, because it is added later.
    have_ssl = OPENSSL_init_ssl(0, NULL) == 1 && !atexit(finish_ssl);
}

static void clean(Pipe *p) { close(p->own.bell[0]); close(p->own.bell[1]); }

static bool rest(Pipe *p, bool in, bool out, int ms) {
    struct pollfd all[2] = { { p->own.line, (short)((in ? POLLIN : 0) | (out ? POLLOUT : 0) | p->own.turn), 0 }, { p->own.bell[0], POLLIN, 0 } };
    // Poll always tells about a broken line, which would make this spin while the app doesn't read.
    if (!all[0].events) all[0].fd = -1;
    int n = poll(all, 2, ms);
    char some[64];
    while (read(p->own.bell[0], some, sizeof some) > 0) {}
    LOCK();
    bool stop = p->stop;
    UNLOCK();
    return !stop && (n > 0 || (n < 0 && errno == EINTR));
}

static int ssl_said(Pipe *p, int n) {
    p->own.turn = 0;
    if (n > 0) return n;
    int e = SSL_get_error(p->own.ssl, n);
    if (e == 2) return BLOCKED;
    if (e == 3) { p->own.turn = POLLOUT; return BLOCKED; }
    return GONE;
}

static int get(Pipe *p) {
    char some[PIECE];
    int n;
    if (p->own.ssl) { ERR_clear_error(); n = ssl_said(p, SSL_read(p->own.ssl, some, sizeof some)); }
    else {
        n = (int)recv(p->own.line, some, sizeof some, 0);
        if (n <= 0) n = n && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? BLOCKED : GONE;
    }
    return n > 0 && !came(p, some, (size_t)n) ? GONE : n;
}

static int put(Pipe *p, const char *from, size_t n) {
    if (!n) return 0;
    if (p->own.ssl) { ERR_clear_error(); return ssl_said(p, SSL_write(p->own.ssl, from, (int)n)); }
    ssize_t k = send(p->own.line, from, n, 0);
    return k >= 0 ? (int)k : errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? BLOCKED : GONE;
}

static bool reach(Pipe *p) {
    char port[8];
    snprintf(port, sizeof port, "%u", p->port);
    struct addrinfo want = { .ai_socktype = SOCK_STREAM }, *list = NULL;
    if (getaddrinfo(p->host, port, &want, &list)) { end(p, "not known", ""); return false; }
    int why = 0;
    for (struct addrinfo *a = list; a && p->own.line < 0; a = a->ai_next) {
        int s = p->own.line = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s < 0) continue;
        fcntl(s, F_SETFL, O_NONBLOCK);
        fcntl(s, F_SETFD, FD_CLOEXEC);
        bool ok = !connect(s, a->ai_addr, a->ai_addrlen);
        why = errno;
        if (!ok && why == EINPROGRESS) {
            // An address that doesn't answer leaves time for the next one.
            socklen_t size = sizeof why;
            why = ETIMEDOUT;
            struct pollfd done = { s, POLLOUT, 0 };
            // The app can ring before that, when it has something to send.
            while (rest(p, false, true, a->ai_next ? 3000 : 60000)) { if (poll(&done, 1, 0) > 0) { ok = !getsockopt(s, SOL_SOCKET, SO_ERROR, &why, &size) && !why; break; } }
        }
        if (!ok) { close(s); p->own.line = -1; }
    }
    freeaddrinfo(list);
    if (p->own.line < 0) { end(p, why == ECONNREFUSED ? "refused" : "failed", ""); return false; }
    int yes = 1;
    setsockopt(p->own.line, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes);
    return true;
}

static bool have_openssl(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, find_ssl);
    return have_ssl;
}

static bool secure(Pipe *p) {
    void *ctx = p->own.ctx = SSL_CTX_new(TLS_client_method());
    void *ssl = p->own.ssl = ctx && SSL_CTX_set_default_verify_paths(ctx) ? SSL_new(ctx) : NULL;
    unsigned char number[16];
    bool is_number = inet_pton(AF_INET, p->host, number) == 1 || inet_pton(AF_INET6, p->host, number) == 1;
    // 55 sets the name that the server sees. 33 lets a write be a part of the bytes, and come from another place when it is tried again.
    if (!ssl || SSL_set_fd(ssl, p->own.line) != 1 || SSL_ctrl(ssl, 33, 1 | 2, NULL) < 0
        || (is_number ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl), p->host) : SSL_set1_host(ssl, p->host) && SSL_ctrl(ssl, 55, 0, p->host)) != 1
        || (p->h2 && SSL_set_alpn_protos(ssl, (const unsigned char *)"\2h2", 3))) { end(p, "encryption: failed", ""); return false; }
    SSL_set_verify(ssl, 1, NULL);
    for (;;) {
        ERR_clear_error();
        int n = ssl_said(p, SSL_connect(ssl));
        if (n > 0) break;
        if (n == BLOCKED && rest(p, true, false, 60000)) continue;
        long bad = SSL_get_verify_result(ssl);
        if (bad) end(p, "certificate: ", X509_verify_cert_error_string(bad)); else end(p, "encryption: failed", "");
        return false;
    }
    const unsigned char *spoken = NULL;
    unsigned length = 0;
    SSL_get0_alpn_selected(ssl, &spoken, &length);
    if (p->h2 && (length != 2 || memcmp(spoken, "h2", 2))) { end(p, "encryption: no http/2", ""); return false; }
    return true;
}

static void *work(void *at) {
    Pipe *p = at;
    bool ok = reach(p);
    if (ok && p->tls && have_openssl()) {
        LOCK();
        bool go = !leaving && !p->stop;
        using_ssl += go;
        UNLOCK();
        if (go) {
            if (secure(p)) carry(p);
            if (p->own.ssl) SSL_free(p->own.ssl);
            if (p->own.ctx) SSL_CTX_free(p->own.ctx);
            LOCK();
            using_ssl--;
            UNLOCK();
        }
    } else if (ok && p->tls) end(p, "no openssl", ""); else if (ok) carry(p);
    if (p->own.line >= 0) close(p->own.line);
    end(p, "", "");
    leave(p);
    return NULL;
}

static bool start(Pipe *p) {
    p->own.line = p->own.bell[0] = p->own.bell[1] = -1;
    if (pipe(p->own.bell)) return false;
    for (int i = 0; i < 2; i++) { fcntl(p->own.bell[i], F_SETFL, O_NONBLOCK); fcntl(p->own.bell[i], F_SETFD, FD_CLOEXEC); }
    // A server that hangs up must not end the app. Only the new thread gets this setting.
    sigset_t sign, old;
    sigemptyset(&sign);
    sigaddset(&sign, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &sign, &old);
    pthread_t thread;
    bool ok = !pthread_create(&thread, NULL, work, p);
    if (ok) pthread_detach(thread);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    return ok;
}
