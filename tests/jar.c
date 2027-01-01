// Uses src/jar.h from tests/jar.py. Each line of the input is one step, with `|` between its parts:
// set|URL|VALUE, get|URL, or new. It prints the cookies of each `get`.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct { char *at; size_t n, room; } Text;
static bool add(Text *t, const char *from, size_t n) {
    t->at = realloc(t->at, t->n + n + 1);
    if (n) memcpy(t->at + t->n, from, n);
    t->at[t->n += n] = 0;
    return true;
}
#include "../src/jar.h"

int main(void) {
    static char line[20000];
    Text jar = { 0 };
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        if (!strcmp(line, "new")) { free(jar.at); jar = (Text){ 0 }; continue; }
        char *url = line + 4, *value = strchr(url, '|');
        if (value) *value++ = 0;
        bool tls = !strncmp(url, "https", 5);
        char *host = strstr(url, "://") + 3;
        size_t n = strcspn(host, "/?");
        Bit h = { host, n }, path = bit(host + n);
        if (value) { take_cookie(&jar, bit(value), h, path, tls, time(NULL)); continue; }
        Text out = { 0 };
        cookies_for(jar.at ? jar.at : "", h, path, tls, time(NULL), &out);
        puts(out.at ? out.at : "");
        fflush(stdout);
        free(out.at);
    }
    free(jar.at);
}
