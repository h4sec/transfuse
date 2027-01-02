// The cookies of requests that WinHTTP sends, by the rules of curl and in its file. tests/jar.py compares the two.
// Whoever includes this has `Text` and `add`. The time is in seconds since 1970.

typedef struct { const char *at; size_t n; } Bit;
typedef struct { Bit domain, path, name, value; bool hidden, tail, safe; long long until; } Cookie;

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same(Bit a, Bit b) {
    if (a.n != b.n) return false;
    for (size_t i = 0; i < a.n; i++) { if (lower(a.at[i]) != lower(b.at[i])) return false; }
    return true;
}

static Bit bit(const char *text) { return (Bit){ text, strlen(text) }; }
static bool equal(Bit a, Bit b) { return a.n == b.n && !memcmp(a.at, b.at, a.n); }

static Bit trim(Bit b) {
    while (b.n && (*b.at == ' ' || *b.at == '\t')) { b.at++; b.n--; }
    while (b.n && (b.at[b.n - 1] == ' ' || b.at[b.n - 1] == '\t')) b.n--;
    return b;
}

// Whether `host` is `domain` or a part of it.
static bool inside(Bit domain, Bit host) {
    if (domain.n > host.n || !same(domain, (Bit){ host.at + host.n - domain.n, domain.n })) return false;
    return domain.n == host.n || host.at[host.n - domain.n - 1] == '.';
}

static bool is_number(Bit host) {
    bool dots = host.n > 0;
    for (size_t i = 0; i < host.n; i++) {
        if (host.at[i] == ':') return true;
        if (host.at[i] != '.' && (host.at[i] < '0' || host.at[i] > '9')) dots = false;
    }
    return dots;
}

// What stays on this computer counts as encrypted.
static bool is_safe(Bit host, bool tls) { return tls || same(host, bit("localhost")) || same(host, bit("127.0.0.1")) || same(host, bit("::1")); }

static bool covers(Bit path, Bit asked) {
    if (path.n <= 1) return true;
    return asked.n >= path.n && !memcmp(path.at, asked.at, path.n) && (asked.n == path.n || asked.at[path.n] == '/');
}

static Bit path_only(Bit asked) {
    size_t n = 0;
    while (n < asked.n && asked.at[n] != '?' && asked.at[n] != '#') n++;
    return n ? (Bit){ asked.at, n } : bit("/");
}

// The next line of the file, without its end.
static bool next_line(const char **at, Bit *line) {
    if (!*at || !**at) return false;
    size_t n = strcspn(*at, "\n");
    *line = (Bit){ *at, n && (*at)[n - 1] == '\r' ? n - 1 : n };
    *at += n + ((*at)[n] == '\n');
    return true;
}

static bool read_cookie(Bit line, Cookie *c) {
    static const char mark[] = "#HttpOnly_";
    *c = (Cookie){ 0 };
    if (line.n >= sizeof mark - 1 && !memcmp(line.at, mark, sizeof mark - 1)) { c->hidden = true; line.at += sizeof mark - 1; line.n -= sizeof mark - 1; }
    else if (line.n && *line.at == '#') return false;
    Bit part[7] = { { 0 } };
    int k = 0;
    for (size_t i = 0, from = 0; i <= line.n && k < 7; i++) {
        if (i < line.n && line.at[i] != '\t') continue;
        part[k++] = (Bit){ line.at + from, i - from };
        from = i + 1;
    }
    if (k < 6) return false;
    c->domain = part[0];
    if (c->domain.n && *c->domain.at == '.') { c->domain.at++; c->domain.n--; }
    c->tail = same(part[1], bit("TRUE"));
    c->path = part[2];
    c->safe = same(part[3], bit("TRUE"));
    for (size_t i = 0; i < part[4].n && i < 18 && part[4].at[i] >= '0' && part[4].at[i] <= '9'; i++) c->until = c->until * 10 + (part[4].at[i] - '0');
    c->name = part[5];
    c->value = part[6];
    return true;
}

static bool is_over(const Cookie *c, long long now) { return c->until && c->until < now; }

// The longest path goes first, as servers expect.
static bool goes_first(const Cookie *a, const Cookie *b) {
    if (a->path.n != b->path.n) return a->path.n > b->path.n;
    if (a->domain.n != b->domain.n) return a->domain.n > b->domain.n;
    return a->name.n > b->name.n;
}

#define COOKIES_SENT 150

// Writes `a=1; b=2` for a request, or nothing.
static bool cookies_for(const char *jar, Bit host, Bit asked, bool tls, long long now, Text *out) {
    Cookie all[COOKIES_SENT], c;
    size_t k = 0, size = 0;
    Bit line, path = path_only(asked);
    while (k < COOKIES_SENT && next_line(&jar, &line)) {
        if (!read_cookie(line, &c) || is_over(&c, now) || !c.name.n || (c.safe && !is_safe(host, tls)) || !covers(c.path, path)) continue;
        if (c.tail && !is_number(host) ? !inside(c.domain, host) : !same(c.domain, host)) continue;
        size_t i = k++;
        for (; i && goes_first(&c, &all[i - 1]); i--) all[i] = all[i - 1];
        all[i] = c;
    }
    for (size_t i = 0; i < k; i++) {
        size += all[i].name.n + all[i].value.n + 3;
        // Servers refuse longer headers.
        if (size > 8190) break;
        if (!add(out, "; ", i ? 2 : 0) || !add(out, all[i].name.at, all[i].name.n) || !add(out, "=", 1) || !add(out, all[i].value.at, all[i].value.n)) return false;
    }
    return true;
}

// Days since 1970.
static long long days(long long y, int m, int d) {
    y -= m <= 2;
    long long era = y / 400, of = y - era * 400, day = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + of * 365 + of / 4 - of / 100 + day - 719468;
}

// The time of a text such as `Wed, 21 Oct 2015 07:28:00 GMT`, also with dashes. -1 if it isn't one.
static long long read_date(Bit b) {
    static const char names[] = "janfebmaraprmayjunjulaugsepoctnovdec";
    int day = -1, month = 0, h = -1, m = 0, s = 0;
    long long year = -1;
    for (size_t i = 0; i < b.n;) {
        char c = lower(b.at[i]);
        size_t from = i;
        if (c >= '0' && c <= '9') {
            long long v[3] = { 0 };
            int k = 0;
            for (; i < b.n && ((b.at[i] >= '0' && b.at[i] <= '9') || (b.at[i] == ':' && k < 2)); i++) { if (b.at[i] == ':') k++; else if (v[k] < 100000) v[k] = v[k] * 10 + (b.at[i] - '0'); }
            if (k) { if (h >= 0) return -1; h = (int)v[0]; m = (int)v[1]; s = (int)v[2]; }
            else if (day < 0 && i - from <= 2) day = (int)v[0];
            else if (year < 0) year = i - from <= 2 ? v[0] + (v[0] < 70 ? 2000 : 1900) : v[0];
            else return -1;
        } else if (c >= 'a' && c <= 'z') {
            while (i < b.n && lower(b.at[i]) >= 'a' && lower(b.at[i]) <= 'z') i++;
            for (int k = 0; i - from >= 3 && k < 12 && !month; k++) { if (same((Bit){ b.at + from, 3 }, (Bit){ names + k * 3, 3 })) month = k + 1; }
        } else i++;
    }
    if (day < 1 || day > 31 || !month || year < 1583 || h > 23 || m > 59 || s > 60) return -1;
    return days(year, month, day) * 86400 + (h < 0 ? 0 : h) * 3600 + m * 60 + s;
}

// Takes in the value of one `Set-Cookie` header. Says whether that changed `jar`.
static bool take_cookie(Text *jar, Bit text, Bit host, Bit asked, bool tls, long long now) {
    Cookie c = { 0 };
    Bit domain = { 0 }, age = { 0 }, date = { 0 };
    bool first = true, has_path = false, bare = false;
    for (size_t i = 0; i < text.n; i++) { if (((unsigned char)text.at[i] < 32 && text.at[i] != '\t') || text.at[i] == 127) return false; }
    for (size_t at = 0; at <= text.n;) {
        size_t end = at;
        while (end < text.n && text.at[end] != ';') end++;
        Bit part = { text.at + at, end - at }, value = { 0 };
        size_t eq = 0;
        while (eq < part.n && part.at[eq] != '=') eq++;
        if (eq < part.n) value = trim((Bit){ part.at + eq + 1, part.n - eq - 1 });
        Bit name = trim((Bit){ part.at, eq });
        at = end + 1;
        if (first) {
            first = false;
            if (eq == part.n || !name.n || name.n + value.n > 4096) return false;
            if (memchr(value.at, '\t', value.n) || memchr(name.at, '\t', name.n)) return false;
            c.name = name;
            c.value = value;
        } else if (eq == part.n && same(name, bit("secure"))) {
            if (!is_safe(host, tls)) return false;
            c.safe = true;
        } else if (eq == part.n && same(name, bit("httponly"))) c.hidden = true;
        else if (same(name, bit("path"))) {
            bool given = value.n > 0;
            if (value.n && *value.at == '"') { value.at++; value.n--; }
            if (value.n && value.at[value.n - 1] == '"') value.n--;
            if (!value.n || *value.at != '/') value = bit("/");
            if (value.n > 1 && value.at[value.n - 1] == '/') value.n--;
            if (memchr(value.at, '\t', value.n)) return false;
            c.path = value;
            has_path = true;
            bare = !given;
        } else if (same(name, bit("domain")) && value.n) {
            if (*value.at == '.') { value.at++; value.n--; }
            const char *dot = memchr(value.at, '.', value.n);
            // A cookie for all of `.com` would go to everybody.
            if (!same(value, bit("localhost")) && !(dot && dot + 1 < value.at + value.n)) return false;
            if (is_number(host) ? !same(value, host) : !inside(value, host)) return false;
            domain = value;
            c.tail = !is_number(host);
        } else if (same(name, bit("max-age")) && value.n) age = value;
        else if (same(name, bit("expires")) && value.n) date = value;
    }
    c.domain = domain.n ? domain : host;
    if (!has_path) {
        c.path = path_only(asked);
        while (c.path.n && c.path.at[c.path.n - 1] != '/') c.path.n--;
        if (c.path.n > 1) c.path.n--;
        if (!c.path.n || memchr(c.path.at, '\t', c.path.n)) c.path = bit("/");
    }
    if (c.name.n >= 9 && same((Bit){ c.name.at, 9 }, bit("__Secure-")) && !c.safe) return false;
    if (c.name.n >= 7 && same((Bit){ c.name.at, 7 }, bit("__Host-")) && !(c.safe && equal(c.path, bit("/")) && !bare && !c.tail)) return false;
    if (age.n) {
        if (*age.at == '"') { age.at++; age.n--; }
        long long n = 0;
        size_t i = 0;
        for (; i < age.n && age.at[i] >= '0' && age.at[i] <= '9'; i++) { if (n < 100000000000) n = n * 10 + (age.at[i] - '0'); }
        // Anything that isn't a number ends the cookie.
        c.until = n > 0 ? now + n : 1;
    } else if (date.n) {
        long long n = read_date(date);
        c.until = n < 0 ? 0 : n ? n : 1;
    }

    Text left = { 0 };
    Cookie old;
    Bit line;
    bool gone = false, ok = true;
    for (const char *at = jar->at; ok && next_line(&at, &line);) {
        if (read_cookie(line, &old)) {
            if (is_over(&old, now)) { gone = true; continue; }
            if (equal(old.name, c.name) && same(old.domain, c.domain) && old.tail == c.tail) {
                // Without encryption, nobody can put another one over an encrypted one.
                if (old.safe && !c.safe && !is_safe(host, tls) && covers(old.path, c.path)) { free(left.at); return false; }
                if (equal(old.path, c.path)) { gone = true; continue; }
            }
        }
        ok = add(&left, line.at, line.n) && add(&left, "\n", 1);
    }
    bool keep = !is_over(&c, now);
    if (ok && keep) {
        char until[40];
        if (!left.n) ok = add(&left, "# Netscape HTTP Cookie File\n\n", 29);
        int n = snprintf(until, sizeof until, "\t%s\t%lld\t", c.safe ? "TRUE" : "FALSE", c.until);
        ok = ok && add(&left, "#HttpOnly_", c.hidden ? 10 : 0) && add(&left, ".", c.tail ? 1 : 0) && add(&left, c.domain.at, c.domain.n) && add(&left, c.tail ? "\tTRUE\t" : "\tFALSE\t", c.tail ? 6 : 7)
            && add(&left, c.path.at, c.path.n) && add(&left, until, (size_t)n) && add(&left, c.name.at, c.name.n) && add(&left, "\t", 1) && add(&left, c.value.at, c.value.n) && add(&left, "\n", 1);
    }
    if (!ok || (!keep && !gone)) { free(left.at); return false; }
    free(jar->at);
    *jar = left;
    return true;
}
