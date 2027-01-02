// Plain connections to servers, for WebSockets and gRPC. This is the part that is the same on every system.
// Each connection has its own thread or queue, which fills `in` and empties `out`. The app never waits for it.
// Whoever includes this has LOCK, UNLOCK, and after it `start` and `wake`.
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// How much can wait on either side.
#define ROOM ((size_t)2 << 20)
#define PIECE 16384

typedef struct { char *at; size_t n, room; } Bytes;

typedef struct Pipe {
    struct Pipe *next;
    long long id;
    // The app holds it, and so does each thread or call that can still use it.
    int holders;
    char host[256];
    unsigned port;
    bool tls, h2, over, stop;
    Bytes in, out;
    char why[256];
    OWN own;
} Pipe;

static Pipe *pipes;
static long long last_pipe;

static bool start(Pipe *p);
// Tells the thread to look at `out`, `in` and `stop` again. Called with the lock.
static void wake(Pipe *p);
static void clean(Pipe *p);

static bool append(Bytes *b, const void *from, size_t n) {
    if (!n) return true;
    if (b->n + n > b->room) {
        size_t room = (b->n + n) * 2;
        char *at = realloc(b->at, room);
        if (!at) return false;
        b->at = at;
        b->room = room;
    }
    memcpy(b->at + b->n, from, n);
    b->n += n;
    return true;
}

static void eat(Bytes *b, size_t n) {
    memmove(b->at, b->at + n, b->n - n);
    b->n -= n;
}

static void leave(Pipe *p) {
    LOCK();
    bool last = !--p->holders;
    UNLOCK();
    if (!last) return;
    clean(p);
    free(p->in.at);
    free(p->out.at);
    free(p);
}

// Ends it. `why` has the words that src/pipe.blood looks for, and is empty if there was a connection.
static void end(Pipe *p, const char *why, const char *more) {
    LOCK();
    if (!p->over && !p->why[0]) snprintf(p->why, sizeof p->why, "%s%s", why, more);
    p->over = true;
    UNLOCK();
}

static Pipe *find_pipe(long long id) {
    Pipe *p = pipes;
    while (p && p->id != id) p = p->next;
    return p;
}

// Starts a connection and gives its number. `way` is 1 for encryption and 2 more for HTTP/2.
long long transfuse_keys_dial(const unsigned char *host, size_t n, unsigned port, int way) {
    Pipe *p = calloc(1, sizeof *p);
    if (!p || n >= sizeof p->host) { free(p); return 0; }
    memcpy(p->host, host, n);
    p->port = port;
    p->tls = way & 1;
    p->h2 = way & 2;
    p->holders = 2;
    LOCK();
    long long id = p->id = ++last_pipe;
    p->next = pipes;
    pipes = p;
    UNLOCK();
    if (!start(p)) { end(p, "failed", ""); leave(p); }
    return id;
}

// Takes what has come. 0 means nothing new, and -1 that it is over.
long long transfuse_keys_take(long long id, unsigned char *out, size_t n) {
    LOCK();
    Pipe *p = find_pipe(id);
    long long got = -1;
    if (p) {
        bool full = p->in.n >= ROOM;
        if (n > p->in.n) n = p->in.n;
        if (n) { memcpy(out, p->in.at, n); eat(&p->in, n); }
        got = n || !p->over ? (long long)n : -1;
        if (full && p->in.n < ROOM && !p->over) wake(p);
    }
    UNLOCK();
    return got;
}

// Queues bytes to send, and says how many fit. -1 means that it is over.
long long transfuse_keys_give(long long id, const unsigned char *from, size_t n) {
    LOCK();
    Pipe *p = find_pipe(id);
    long long took = -1;
    if (p && !p->over) {
        size_t room = ROOM - p->out.n;
        if (n > room) n = room;
        if (!append(&p->out, from, n)) n = 0;
        took = (long long)n;
        if (n) wake(p);
    }
    UNLOCK();
    return took;
}

// Why there was no connection. Gives how long that is.
long long transfuse_keys_why(long long id, unsigned char *out, size_t n) {
    LOCK();
    Pipe *p = find_pipe(id);
    size_t length = p ? strlen(p->why) : 0;
    if (length > n) length = n;
    if (length) memcpy(out, p->why, length);
    UNLOCK();
    return (long long)length;
}

// Closes it, without waiting for what is still on its way.
void transfuse_keys_hang(long long id) {
    LOCK();
    Pipe **at = &pipes, *p;
    while (*at && (*at)->id != id) at = &(*at)->next;
    if ((p = *at)) {
        *at = p->next;
        p->stop = true;
        if (!p->over) wake(p);
    }
    UNLOCK();
    if (p) leave(p);
}

#ifndef __APPLE__
// What a system has for this. Each call says how far it got, or BLOCKED if it has to wait, or GONE.
enum { BLOCKED = -1, GONE = -2 };
// Adds what has come to `in`.
static int get(Pipe *p);
// Sends some of these bytes, and what is left from before.
static int put(Pipe *p, const char *from, size_t n);
// Waits until the connection or `wake` has something to do. Says no if the time is up, or the app has closed it.
static bool rest(Pipe *p, bool in, bool out, int ms);

static bool came(Pipe *p, const void *from, size_t n) {
    LOCK();
    bool ok = append(&p->in, from, n);
    UNLOCK();
    return ok;
}

// Carries bytes both ways until one side ends.
static void carry(Pipe *p) {
    char mine[PIECE];
    size_t n = 0;
    for (;;) {
        LOCK();
        bool full = p->in.n >= ROOM, stop = p->stop;
        if (!n && p->out.n) {
            n = p->out.n < PIECE ? p->out.n : PIECE;
            memcpy(mine, p->out.at, n);
            eat(&p->out, n);
        }
        UNLOCK();
        if (stop) return;
        int sent = put(p, mine, n), got = full ? BLOCKED : get(p);
        if (sent > 0) { memmove(mine, mine + sent, n - (size_t)sent); n -= (size_t)sent; }
        // What came before the end still counts, so a failed `put` waits for `get` to say so too.
        if (got == GONE || (sent == GONE && got <= 0)) return;
        if (sent <= 0 && got <= 0) rest(p, !full, sent == BLOCKED, -1);
    }
}
#endif
