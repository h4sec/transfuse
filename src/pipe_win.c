// Connections for WebSockets and gRPC on Windows, see src/pipe.h. Windows does the encryption and checks the certificate.
#define SECURITY_WIN32
#define SCHANNEL_USE_BLACKLISTS
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winternl.h>
#include <security.h>
#include <schannel.h>
#include <stdbool.h>
#include <wchar.h>

static SRWLOCK pipe_lock = SRWLOCK_INIT;
#define LOCK() AcquireSRWLockExclusive(&pipe_lock)
#define UNLOCK() ReleaseSRWLockExclusive(&pipe_lock)
typedef struct {
    SOCKET line;
    // Windows sets `news` when the line has something to do, and the app rings the bell.
    HANDLE news, bell;
    CredHandle cred;
    CtxtHandle ctx;
    bool has_cred, has_ctx;
    SecPkgContext_StreamSizes sizes;
    wchar_t name[256];
    // What came, still encrypted, and what is encrypted but not sent.
    char raw[65536];
    unsigned long have;
    size_t at, left;
    char block[20480];
    bool deaf;
} Own;
typedef Own *OWN;
#include "pipe.h"

#define ASK (ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_EXTENDED_ERROR | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM)

static void wake(Pipe *p) { SetEvent(p->own->bell); }

static void clean(Pipe *p) {
    if (!p->own) return;
    if (p->own->news) WSACloseEvent(p->own->news);
    if (p->own->bell) CloseHandle(p->own->bell);
    free(p->own);
}

static bool rest(Pipe *p, bool in, bool out, int ms) {
    HANDLE all[2] = { p->own->bell, p->own->news };
    DWORD got = WaitForMultipleObjects(2, all, FALSE, ms < 0 ? INFINITE : (DWORD)ms);
    LOCK();
    bool stop = p->stop;
    UNLOCK();
    return !stop && got != WAIT_TIMEOUT && got != WAIT_FAILED;
}

static int sent_or_not(int n) { return n >= 0 ? n : WSAGetLastError() == WSAEWOULDBLOCK ? BLOCKED : GONE; }

// Sends what is encrypted already. Says 0 once all of it is out.
static int flush(Pipe *p) {
    Own *o = p->own;
    while (o->left) {
        int n = sent_or_not(send(o->line, o->block + o->at, (int)o->left, 0));
        if (n < 0) return n;
        o->at += (size_t)n;
        o->left -= (size_t)n;
    }
    o->at = 0;
    return 0;
}

// Sends all of it, for the few messages that agree on the keys.
static bool send_all(Pipe *p, const char *from, size_t n) {
    while (n) {
        int k = sent_or_not(send(p->own->line, from, (int)n, 0));
        if (k == GONE || (k == BLOCKED && !rest(p, false, true, 60000))) return false;
        if (k > 0) { from += k; n -= (size_t)k; }
    }
    return true;
}

// The words are those that src/pipe.blood looks for.
static bool refuse(Pipe *p, SECURITY_STATUS s) {
    const char *why = "encryption: failed";
    switch (s) {
        case SEC_E_CERT_EXPIRED: case CERT_E_EXPIRED: why = "certificate: expired"; break;
        case SEC_E_WRONG_PRINCIPAL: case CERT_E_CN_NO_MATCH: why = "certificate: name mismatch"; break;
        case CRYPT_E_REVOKED: why = "certificate: revoked"; break;
        case SEC_E_UNTRUSTED_ROOT: case CERT_E_UNTRUSTEDROOT: case SEC_E_CERT_UNKNOWN: case CERT_E_CHAINING: case TRUST_E_CERT_SIGNATURE: case CERT_E_WRONG_USAGE: why = "certificate: not trusted"; break;
        case SEC_E_APPLICATION_PROTOCOL_MISMATCH: why = "encryption: no http/2"; break;
    }
    char code[32];
    snprintf(code, sizeof code, " (%08lx)", (unsigned long)s);
    end(p, why, code);
    return false;
}

// One step of agreeing on the keys, with what has come. What is left over stays.
static SECURITY_STATUS step(Pipe *p, bool first) {
    // Asks for `h2`: the size of all lists, the kind of list, its size, and its one name.
    static unsigned char h2[] = { 9, 0, 0, 0, SecApplicationProtocolNegotiationExt_ALPN, 0, 0, 0, 3, 0, 2, 'h', '2' };
    Own *o = p->own;
    SecBuffer ins[2] = { { o->have, SECBUFFER_TOKEN, o->raw }, { 0, SECBUFFER_EMPTY, NULL } };
    if (first) ins[0] = (SecBuffer){ sizeof h2, SECBUFFER_APPLICATION_PROTOCOLS, h2 };
    SecBuffer outs[1] = { { 0, SECBUFFER_TOKEN, NULL } };
    SecBufferDesc from = { SECBUFFER_VERSION, first ? 1 : 2, ins }, to = { SECBUFFER_VERSION, 1, outs };
    DWORD got;
    SECURITY_STATUS s = InitializeSecurityContextW(&o->cred, first ? NULL : &o->ctx, o->name, ASK, 0, 0, first && !p->h2 ? NULL : &from, 0, first ? &o->ctx : NULL, &to, &got, NULL);
    if (first && s >= 0) o->has_ctx = true;
    if (outs[0].pvBuffer) {
        if (outs[0].cbBuffer && !send_all(p, outs[0].pvBuffer, outs[0].cbBuffer) && s >= 0) s = SEC_E_INTERNAL_ERROR;
        FreeContextBuffer(outs[0].pvBuffer);
    }
    if (!first && s != SEC_E_INCOMPLETE_MESSAGE && s != SEC_I_INCOMPLETE_CREDENTIALS) {
        unsigned long left = ins[1].BufferType == SECBUFFER_EXTRA ? ins[1].cbBuffer : 0;
        memmove(o->raw, o->raw + o->have - left, left);
        o->have = left;
    }
    return s;
}

static int more_raw(Pipe *p) {
    Own *o = p->own;
    if (o->have == sizeof o->raw) return GONE;
    int n = sent_or_not(recv(o->line, o->raw + o->have, (int)(sizeof o->raw - o->have), 0));
    if (n > 0) o->have += (unsigned long)n;
    return n ? n : GONE;
}

static int get(Pipe *p) {
    Own *o = p->own;
    if (!p->tls) {
        int n = more_raw(p);
        if (n > 0) { if (!came(p, o->raw, o->have)) return GONE; o->have = 0; }
        return n;
    }
    if (o->deaf) return GONE;
    for (;;) {
        SecBuffer b[4] = { { o->have, SECBUFFER_DATA, o->raw }, { 0, SECBUFFER_EMPTY, NULL }, { 0, SECBUFFER_EMPTY, NULL }, { 0, SECBUFFER_EMPTY, NULL } };
        SecBufferDesc all = { SECBUFFER_VERSION, 4, b };
        SECURITY_STATUS s = o->have ? DecryptMessage(&o->ctx, &all, 0, NULL) : SEC_E_INCOMPLETE_MESSAGE;
        if (s == SEC_E_INCOMPLETE_MESSAGE) {
            int n = more_raw(p);
            if (n < 0) return n;
            continue;
        }
        if (s != SEC_E_OK && s != SEC_I_RENEGOTIATE) { o->deaf = true; return GONE; }
        SecBuffer *more = NULL;
        int took = 0;
        for (int i = 0; i < 4; i++) {
            if (b[i].BufferType == SECBUFFER_DATA && b[i].cbBuffer) { if (!came(p, b[i].pvBuffer, b[i].cbBuffer)) return GONE; took += (int)b[i].cbBuffer; }
            if (b[i].BufferType == SECBUFFER_EXTRA) more = &b[i];
        }
        unsigned long left = more ? more->cbBuffer : 0;
        if (more) memmove(o->raw, more->pvBuffer, left);
        o->have = left;
        if (s == SEC_I_RENEGOTIATE) {
            // TLS 1.3 sends tickets and new keys this way. An answer has to come after what is encrypted with the old ones.
            for (int n; (n = flush(p));) { if (n == GONE || !rest(p, false, true, 60000)) return GONE; }
            s = step(p, false);
            if (s != SEC_E_OK && s != SEC_I_CONTINUE_NEEDED) return GONE;
        }
        if (took) return took;
    }
}

static int put(Pipe *p, const char *from, size_t n) {
    Own *o = p->own;
    if (!p->tls) return n ? sent_or_not(send(o->line, from, (int)n, 0)) : 0;
    int stuck = flush(p);
    if (stuck) return stuck;
    if (!n) return 0;
    if (n > o->sizes.cbMaximumMessage) n = o->sizes.cbMaximumMessage;
    memcpy(o->block + o->sizes.cbHeader, from, n);
    SecBuffer b[4] = {
        { o->sizes.cbHeader, SECBUFFER_STREAM_HEADER, o->block },
        { (unsigned long)n, SECBUFFER_DATA, o->block + o->sizes.cbHeader },
        { o->sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, o->block + o->sizes.cbHeader + n },
        { 0, SECBUFFER_EMPTY, NULL },
    };
    SecBufferDesc all = { SECBUFFER_VERSION, 4, b };
    if (EncryptMessage(&o->ctx, 0, &all, 0) != SEC_E_OK) return GONE;
    o->at = 0;
    o->left = b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer;
    return (int)n;
}

static bool reach(Pipe *p) {
    Own *o = p->own;
    wchar_t number[8];
    WSADATA data;
    int length = MultiByteToWideChar(CP_UTF8, 0, p->host, -1, o->name, 256);
    if (length <= 0 || WSAStartup(MAKEWORD(2, 2), &data)) { end(p, "failed", ""); return false; }
    swprintf(number, 8, L"%u", p->port);
    ADDRINFOW want = { .ai_socktype = SOCK_STREAM }, *list = NULL;
    if (GetAddrInfoW(o->name, number, &want, &list)) { end(p, "not known", ""); return false; }
    int why = 0;
    for (ADDRINFOW *a = list; a && o->line == INVALID_SOCKET; a = a->ai_next) {
        SOCKET s = o->line = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == INVALID_SOCKET) continue;
        // This also makes the calls return at once.
        WSAEventSelect(s, o->news, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE);
        bool ok = !connect(s, a->ai_addr, (int)a->ai_addrlen);
        why = WSAGetLastError();
        if (!ok && why == WSAEWOULDBLOCK) {
            // Windows takes 2 seconds to see that nothing listens on this computer, and `localhost` often means two addresses.
            bool here = a->ai_family == AF_INET6 && IN6_IS_ADDR_LOOPBACK(&((struct sockaddr_in6 *)a->ai_addr)->sin6_addr);
            WSANETWORKEVENTS seen = { 0 };
            why = WSAETIMEDOUT;
            // The app can ring before that, when it has something to send.
            while (rest(p, false, true, !a->ai_next ? 60000 : here ? 300 : 3000)) {
                if (WSAEnumNetworkEvents(s, o->news, &seen) || !(seen.lNetworkEvents & FD_CONNECT)) continue;
                why = seen.iErrorCode[FD_CONNECT_BIT];
                ok = !why;
                break;
            }
        }
        if (!ok) { closesocket(s); o->line = INVALID_SOCKET; }
    }
    FreeAddrInfoW(list);
    if (o->line == INVALID_SOCKET) { end(p, why == WSAECONNREFUSED ? "refused" : "failed", ""); return false; }
    BOOL now = TRUE;
    setsockopt(o->line, IPPROTO_TCP, TCP_NODELAY, (const char *)&now, sizeof now);
    return true;
}

static bool secure(Pipe *p) {
    Own *o = p->own;
    // No list of versions, so Windows takes the best that it has.
    SCH_CREDENTIALS how = { .dwVersion = SCH_CREDENTIALS_VERSION, .dwFlags = SCH_USE_STRONG_CRYPTO | SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS };
    wchar_t pack[] = UNISP_NAME_W;
    SECURITY_STATUS s = AcquireCredentialsHandleW(NULL, pack, SECPKG_CRED_OUTBOUND, NULL, &how, NULL, NULL, &o->cred, NULL);
    if (s != SEC_E_OK) return refuse(p, s);
    o->has_cred = true;
    s = step(p, true);
    while (s == SEC_I_CONTINUE_NEEDED || s == SEC_E_INCOMPLETE_MESSAGE) {
        if (!o->have || s == SEC_E_INCOMPLETE_MESSAGE) {
            int n = more_raw(p);
            if (n == BLOCKED && rest(p, true, false, 60000)) continue;
            if (n < 0) { end(p, "encryption: closed", ""); return false; }
        }
        s = step(p, false);
        // The server would like a certificate. This goes on without one.
        if (s == SEC_I_INCOMPLETE_CREDENTIALS) s = step(p, false);
    }
    if (s != SEC_E_OK) return refuse(p, s);
    SecPkgContext_ApplicationProtocol spoken;
    if (p->h2 && (QueryContextAttributesW(&o->ctx, SECPKG_ATTR_APPLICATION_PROTOCOL, &spoken) != SEC_E_OK || spoken.ProtoNegoStatus != SecApplicationProtocolNegotiationStatus_Success)) { end(p, "encryption: no http/2", ""); return false; }
    if (QueryContextAttributesW(&o->ctx, SECPKG_ATTR_STREAM_SIZES, &o->sizes) != SEC_E_OK || o->sizes.cbHeader + PIECE + o->sizes.cbTrailer > sizeof o->block) { end(p, "encryption: failed", ""); return false; }
    return true;
}

static DWORD WINAPI work(void *at) {
    Pipe *p = at;
    Own *o = p->own;
    if (reach(p) && (!p->tls || secure(p))) carry(p);
    if (o->has_ctx) DeleteSecurityContext(&o->ctx);
    if (o->has_cred) FreeCredentialsHandle(&o->cred);
    if (o->line != INVALID_SOCKET) closesocket(o->line);
    end(p, "", "");
    leave(p);
    return 0;
}

static bool start(Pipe *p) {
    Own *o = p->own = calloc(1, sizeof *o);
    if (!o) return false;
    o->line = INVALID_SOCKET;
    // These two go back by themselves once the thread has seen them.
    o->news = CreateEventW(NULL, FALSE, FALSE, NULL);
    o->bell = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE thread = o->news && o->bell ? CreateThread(NULL, 0, work, p, 0, NULL) : NULL;
    if (thread) CloseHandle(thread);
    return thread != NULL;
}
