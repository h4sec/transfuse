// Connections for WebSockets and gRPC on a Mac, see src/pipe.h. The system does the encryption and checks the certificate.
#import <Foundation/Foundation.h>
#import <Network/Network.h>
#import <Security/Security.h>
#include <pthread.h>

static pthread_mutex_t pipe_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&pipe_lock)
#define UNLOCK() pthread_mutex_unlock(&pipe_lock)
// The first two are only for `queue`, where everything happens.
typedef struct { void *line, *queue; bool open, reading, sending; } OWN;
#include "pipe.h"

static nw_connection_t line_of(Pipe *p) { return (__bridge nw_connection_t)p->own.line; }

static void hold(Pipe *p) { LOCK(); p->holders++; UNLOCK(); }

static void clean(Pipe *p) {
    if (p->own.line) CFRelease(p->own.line);
    if (p->own.queue) CFRelease(p->own.queue);
}

static void close_line(Pipe *p, const char *why, const char *more) {
    end(p, why, more);
    nw_connection_cancel(line_of(p));
}

// Reads and sends what it can.
static void go_on(Pipe *p) {
    LOCK();
    bool stop = p->stop, read = p->own.open && !p->own.reading && p->in.n < ROOM, send = p->own.open && !p->own.sending && p->out.n;
    dispatch_data_t data = nil;
    if (send && !stop) { data = dispatch_data_create(p->out.at, p->out.n, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT); p->out.n = 0; }
    bool over = p->over;
    UNLOCK();
    if (over) return;
    if (stop) { close_line(p, "", ""); return; }
    if (data) {
        p->own.sending = true;
        hold(p);
        nw_connection_send(line_of(p), data, NW_CONNECTION_DEFAULT_STREAM_CONTEXT, false, ^(nw_error_t bad) {
            p->own.sending = false;
            // What came before the end still counts, so reading finds out about that.
            if (!bad) go_on(p);
            leave(p);
        });
    }
    if (read) {
        p->own.reading = true;
        hold(p);
        nw_connection_receive(line_of(p), 1, 65536, ^(dispatch_data_t got, nw_content_context_t context, bool last, nw_error_t bad) {
            p->own.reading = false;
            if (got) dispatch_data_apply(got, ^bool(dispatch_data_t part, size_t at, const void *from, size_t n) {
                LOCK();
                bool ok = append(&p->in, from, n);
                UNLOCK();
                return ok;
            });
            if (last || bad) close_line(p, "", ""); else go_on(p);
            leave(p);
        });
    }
}

static void wake(Pipe *p) {
    p->holders++;
    dispatch_async((__bridge dispatch_queue_t)p->own.queue, ^{ go_on(p); leave(p); });
}

// Notes what is wrong with the certificate, because the error of the connection doesn't say.
static bool trusted(Pipe *p, SecTrustRef trust) {
    NSString *host = @(p->host);
    SecPolicyRef rule = SecPolicyCreateSSL(true, (__bridge CFStringRef)host);
    SecTrustSetPolicies(trust, rule);
    CFRelease(rule);
    CFErrorRef bad = NULL;
    if (SecTrustEvaluateWithError(trust, &bad)) return true;
    long code = bad ? CFErrorGetCode(bad) : 0;
    if (bad) CFRelease(bad);
    LOCK();
    snprintf(p->why, sizeof p->why, "certificate: %s", code == errSecCertificateExpired ? "expired" : code == errSecHostNameMismatch ? "name mismatch" : code == errSecCertificateRevoked ? "revoked" : "not trusted");
    UNLOCK();
    return false;
}

static void failed(Pipe *p, nw_error_t bad) {
    nw_error_domain_t kind = bad ? nw_error_get_error_domain(bad) : nw_error_domain_invalid;
    int code = bad ? nw_error_get_error_code(bad) : 0;
    close_line(p, kind == nw_error_domain_dns ? "not known" : kind == nw_error_domain_tls ? "encryption: failed" : code == ECONNREFUSED ? "refused" : p->tls && code == ECONNRESET ? "encryption: closed" : "failed", "");
}

static bool start(Pipe *p) {
    dispatch_queue_t queue = dispatch_queue_create("transfuse.pipe", DISPATCH_QUEUE_SERIAL);
    nw_parameters_configure_protocol_block_t tls = ^(nw_protocol_options_t how) {
        sec_protocol_options_t o = nw_tls_copy_sec_protocol_options(how);
        if (p->h2) sec_protocol_options_add_tls_application_protocol(o, "h2");
        sec_protocol_options_set_verify_block(o, ^(sec_protocol_metadata_t m, sec_trust_t t, sec_protocol_verify_complete_t done) {
            SecTrustRef trust = sec_trust_copy_ref(t);
            bool ok = trusted(p, trust);
            CFRelease(trust);
            done(ok);
        }, queue);
    };
    nw_parameters_t how = nw_parameters_create_secure_tcp(p->tls ? tls : NW_PARAMETERS_DISABLE_PROTOCOL, ^(nw_protocol_options_t o) { nw_tcp_options_set_no_delay(o, true); });
    nw_parameters_set_prefer_no_proxy(how, true);
    char port[8];
    snprintf(port, sizeof port, "%u", p->port);
    nw_connection_t line = nw_connection_create(nw_endpoint_create_host(p->host, port), how);
    if (!line) return false;
    p->own.queue = (void *)CFBridgingRetain(queue);
    p->own.line = (void *)CFBridgingRetain(line);
    nw_connection_set_queue(line, queue);
    nw_connection_set_state_changed_handler(line, ^(nw_connection_state_t state, nw_error_t bad) {
        // It would wait for a better network. The app says what is wrong instead.
        if (state == nw_connection_state_waiting || state == nw_connection_state_failed) failed(p, bad);
        else if (state == nw_connection_state_ready) {
            if (p->h2 && p->tls) {
                sec_protocol_metadata_t m = nw_tls_copy_sec_protocol_metadata(nw_connection_copy_protocol_metadata(line_of(p), nw_protocol_copy_tls_definition()));
                const char *spoken = sec_protocol_metadata_get_negotiated_protocol(m);
                if (!spoken || strcmp(spoken, "h2")) { close_line(p, "encryption: no http/2", ""); return; }
            }
            p->own.open = true;
            go_on(p);
        } else if (state == nw_connection_state_cancelled) leave(p);
    });
    nw_connection_start(line);
    return true;
}
