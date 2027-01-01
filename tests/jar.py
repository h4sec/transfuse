"""Compares src/jar.h with curl: both get the same cookies and have to send the same ones back.
No case has what the versions of curl disagree about: `n` and `N` for one cookie, an empty `Path=`, and `ALONE` over another cookie. Usage: jar.py [CLANG] [HOW MANY RANDOM CASES]"""
import concurrent.futures
import http.server
import os
import random
import ssl
import subprocess
import sys
import tempfile
import threading

here = os.path.dirname(os.path.abspath(__file__))
box = tempfile.mkdtemp()
exe = os.path.join(box, "jar")
subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "cc", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter", # The one for memory doesn't start on every Mac.
                "-fsanitize=" + ("undefined" if sys.platform == "darwin" else "address,undefined"), "-fno-sanitize-recover=all", os.path.join(here, "jar.c"), "-o", exe], check=True)
told = {}


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def do_GET(self):
        key = self.headers["X-Key"]
        out = (self.headers.get("Cookie") or "").encode("latin-1")
        self.send_response(200)
        for value in told.get(key, []):
            self.send_header("Set-Cookie", value)
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)


class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 128


pem = os.path.join(box, "pem")
subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=x", "-days", "2", "-keyout", pem, "-out", pem + ".crt"], check=True, stderr=subprocess.DEVNULL)
ports = []
for tls in (False, True):
    s = Server(("127.0.0.1", 0), Handler)
    if tls:
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.minimum_version = ssl.TLSVersion.TLSv1_2
        c.load_cert_chain(pem + ".crt", pem)
        s.socket = c.wrap_socket(s.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    ports.append(s.server_address[1])


def curl(key, url, jar):
    p = subprocess.run(["curl", "-q", "-sSkg", "--noproxy", "*", "--connect-to", f"::127.0.0.1:{ports[url.startswith('https')]}", "-H", "X-Key: " + key, "-b", jar, "-c", jar, url], stdout=subprocess.PIPE, check=True, timeout=30)
    return p.stdout.decode("latin-1")


def both(case):
    """A case has steps: an address, and the cookies that its reply sets. Then each address is asked for its cookies."""
    at, steps, asks = case
    jar = os.path.join(box, f"jar-{at}")
    open(jar, "w").close()
    lines = []
    for i, (url, values) in enumerate(steps):
        told[f"{at}-{i}"] = values
        curl(f"{at}-{i}", url, jar)
        lines += [f"set|{url}|{v}" for v in values]
    want = [curl("-", url, jar) for url in asks]
    p = subprocess.run([exe], input="\n".join(lines + ["get|" + url for url in asks]) + "\n", stdout=subprocess.PIPE, encoding="latin-1", check=True, timeout=30)
    got = p.stdout.split("\n")[:-1]

    # Two that are equally specific can go in any order.
    def parts(text):
        return sorted(text.split("; "))
    return [(steps, url, w, g) for url, w, g in zip(asks, want, got) if parts(w) != parts(g)]


HOSTS = ["a.test", "www.a.test", "b.www.a.test", "xa.test", "localhost", "127.0.0.1", "10.0.0.1", "test"]
PATHS = ["/", "/a", "/a/", "/a/b", "/ab", "/a/b/c?x=/q/r", "?q=1", "/A"]
ASKS = [f"{s}://{h}{p}" for s in ("http", "https") for h in HOSTS[:6] for p in ("/", "/a/b/c?d=/e")]
fixed = ["n=1", "n=", "n", "=v", " n = v w ", 'n="q;r"', "n=1; Path=/a", "n=1; Path=/a/", 'n=1; path="/a"', "n=1; Path=a", "n=1; Domain=a.test", "n=1; domain=.A.test", "n=1; Domain=test", "n=1; Domain=.test",
         "n=1; Domain=b.test", "n=1; Domain=www.a.test", "n=1; Domain=", "n=1; Domain=0.0.1", "n=1; Domain=127.0.0.1", "n=1; Domain=localhost", "n=1; Secure", "n=1; secure=x", "n=1; HttpOnly", "__Secure-n=1", "__Secure-n=1; Secure",
         "__Host-n=1; Secure; Path=/", "__Host-n=1; Secure; Path=/a", "__Host-n=1; Secure; Path=/; Domain=a.test", "n=1; Max-Age=100", "n=1; Max-Age=0", "n=1; Max-Age=-5", "n=1; Max-Age=x", 'n=1; Max-Age="90"', "n=1; max-age=99999999999999999999",
         "n=1; Max-Age=100; Expires=Thu, 01 Jan 1970 00:00:00 GMT", "n=1; Max-Age=0; Expires=Wed, 01 Jan 2031 00:00:00 GMT", "n=1; Expires=Wed, 01 Jan 2031 00:00:00 GMT", "n=1; Expires=Wed, 01-Jan-2031 00:00:00 GMT", "n=1; Expires=Wed, 01-Jan-31 00:00:00 GMT",
         "n=1; Expires=Thu, 01 Jan 1970 00:00:00 GMT", "n=1; Expires=Thu, 01-Jan-1970 00:00:01 GMT", "n=1; Expires=Wed Jan  1 00:00:00 2031", "n=1; Expires=Mon Jan  1 00:00:00 2024", "n=1; Expires=soon", "n=1; Expires=0", "n=1; Expires=Fri, 31 Dec 1999 23:59:59 GMT",
         "n=a\tb", "n=a=b=c", "n=1; SameSite=Lax; Priority=High", "n=1;;;Secure;", "n=" + "v" * 4000, "n=" + "v" * 4200, "n=\u00e9".encode().decode("latin-1")]
ALONE = ["n=1; Path=a", "n=1; Domain=localhost"]
cases = []
for v in fixed:
    for url in ("http://www.a.test/a/b", "https://www.a.test/a/b", "http://localhost/", "http://127.0.0.1/a"):
        cases.append(([(url, [v])], [url, "http://a.test/a/b", "https://b.www.a.test/a/b/c", "http://localhost/a", "http://xa.test/a"]))
        # Over one that is there already.
        if v not in ALONE:
            cases.append(([(url, ["n=old; Path=/", "n=two"]), (url, [v])], [url, "https://www.a.test/"]))
r = random.Random(7)
for _ in range(int(sys.argv[2]) if len(sys.argv) > 2 else 600):
    steps = []
    for _ in range(r.randint(1, 4)):
        values = []
        for _ in range(r.randint(1, 3)):
            v = r.choice(["n", "m", "__Secure-n", "__Host-n"]) + "=" + str(r.randint(0, 99))
            for name, some in [("Path", PATHS[:5] + ["/a/b"]), ("Domain", [h for h in HOSTS if h != "localhost"] + [".a.test", "A.TEST"]), ("Max-Age", ["0", "50", "-1"]), ("Expires", ["Wed, 01 Jan 2031 00:00:00 GMT", "Thu, 01 Jan 1970 00:00:00 GMT"])]:
                if r.random() < .35:
                    v += f"; {name}={r.choice(some)}"
            v += r.choice(["", "", "; Secure"]) + r.choice(["", "; HttpOnly"])
            values.append(v)
        steps.append((f"{r.choice(['http', 'https'])}://{r.choice(HOSTS)}{r.choice(PATHS)}", values))
    cases.append((steps, r.sample(ASKS, 4)))
with concurrent.futures.ThreadPoolExecutor(8) as pool:
    wrong = [w for found in pool.map(both, [(i, *c) for i, c in enumerate(cases)]) for w in found]
for steps, url, want, got in wrong[:25]:
    print(f"{steps}\n  to {url}\n  curl {want[:200]!r}\n  ours {got[:200]!r}")
print(f"{len(cases)} cases, {len(wrong)} differences")
assert not wrong
print("RESULT jar worked")
