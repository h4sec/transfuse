"""Uses the app from a terminal, beside tests/server.py and tests/grpc. Usage: cli.py APP"""
import atexit
import concurrent.futures
import http.client
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree

home = tempfile.mkdtemp()
box = os.path.join(home, "Transfuse")
other = os.path.join(home, "repo", "api")
env = dict(os.environ, HOME=home, USERPROFILE=home)
# It has to work without a screen.
for name in ["DISPLAY", "WAYLAND_DISPLAY"]:
    env.pop(name, None)


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="", encoding="utf-8") as f:
        f.write(text)


def run(*words, cwd=home):
    p = subprocess.run([os.path.abspath(sys.argv[1]), *words], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, cwd=cwd, timeout=60)
    return p.returncode, p.stdout.decode(), p.stderr.decode()


put(box + "/Local.env", "host=localhost:8765\napi_token=s3cret\n")
put(box + "/Bad.env", "host=localhost:1\n")
put(box + "/.environment", "Local\n")
put(box + "/Shop/1 Sign in.http", "GET {{host}}/users\n# @set who = users[1].name\n\n")
put(box + "/Shop/2 é.http", "GET {{host}}/x?who={{who}}\nX-T: {{api_token}}\n\n")
put(box + "/Shop.http", "GET {{host}}/teapot\n\n")
put(box + "/Odd/Host.http", "GET {{api_token}}.invalid/\n\n")
put(box + "/Odd/In.http", "GET {{host}}/users\n# @set no = data.token\n\n")
put(box + "/Odd/Name.http", "GET {{nope}}/\n\n")
put(box + "/Odd/Oauth.http", "GET {{host}}/x\nAuthorization: OAuth2 grant=authorization_code token_url=localhost:8765/oauth/token auth_url=http://localhost:8765/oauth/authorize client_id=me\n\n")
put(box + "/Checks/Bad.http", "GET {{host}}/users\n# @check users[0].name is Bob\n# @check header Content-Type contains {{api_token}}\n\n")
put(box + "/Checks/Good.http", "GET {{host}}/teapot\n# @check status is 418\n# @check headers.Host is {{host}}\n\n")
put(box + "/Checks/Stream.http", "GET {{host}}/events\n# @check body contains [DONE]\n\n")
put(box + "/Rows/Get.http", "GET {{host}}/{{path}}\n\n")

for words in [["--help"], ["-h"], ["run", "Shop", "--help"]]:
    code, out, err = run(*words)
    assert code == 0 and "transfuse run NAME" in out and not err, (words, out, err)
for words in [["rnu"], ["run"], ["run", "Nope"], ["run", "Shop", "Rows"], ["run", "Shop", "--nope"], ["run", "Shop", "--env"], ["run", "Shop", "--env", "Nope"],
              ["run", "Shop", "--data", "nope.csv"], ["run", "Shop", "--dir", "nope"]]:
    code, out, err = run(*words)
    assert code == 2 and not out and "transfuse --help" in err, (words, code, out, err)

code, out, err = run("run", "shop/")
lines = out.splitlines()
assert code == 0 and not err and len(lines) == 3, out + err
assert lines[0].startswith("ok    200  GET  Shop/1 Sign in  ") and lines[1].startswith("ok    200  GET  Shop/2 é  ") and lines[2] == "2 requests, 0 failed. Environment: Local", out
code, out, err = run("run", "Shop")
assert code == 1 and out.startswith("FAIL  418  GET  Shop  ") and "1 request, 1 failed" in out, out
code, out, err = run("run", "Shop/", "--env=bad")
assert code == 1 and out.count("FAIL  ---") == 2 and "{{who}} has no value" in out and "Environment: Bad" in out, out
code, out, err = run("run", "Odd")
assert code == 1 and out.count("FAIL") == 4 and "s3cret" not in out + err and "(hidden)" in out, out
assert "FAIL  200  GET  Odd/In" in out and "{{no}} wasn't saved" in out and "{{nope}} has no value" in out and "needs a sign-in in the browser" in out, out

code, out, err = run("run", "Checks")
lines = out.splitlines()
assert code == 1 and lines[0].startswith("FAIL  200  GET  Checks/Bad") and "Check failed: users[0].name is Bob. It is Ada Lovelace." in out and "s3cret" not in out, out
assert lines[1].startswith("ok    418  GET  Checks/Good") and lines[1].endswith("  2 checks passed") and lines[2].startswith("ok    200") and lines[2].endswith("  1 check passed"), out

# Scripts run only when they are asked for here, or were turned on in the window.
put(box + "/Scripts/.before.js", "pm.variables.set('word', 'hey')")
put(box + "/Scripts/1 Set.http", "GET {{host}}/x?w={{word}}\n# @after\n# | pm.test('word', () => pm.expect(pm.response.text()).to.include('w=hey'));\n# | pm.environment.set('next', 'n1');\n\n")
put(box + "/Scripts/2 Use.http", "GET {{host}}/x?w={{next}}\n# @after\n# | pm.test('next ' + pm.environment.get('api_token'), () => pm.expect(pm.response.text()).to.include('w=n2'));\n\n")
code, out, err = run("run", "Scripts", "--scripts")
lines = out.splitlines()
assert code == 1 and lines[0].startswith("ok    200  GET  Scripts/1 Set") and lines[0].endswith("  1 test passed") and lines[1].startswith("FAIL  200") and "Test failed: next (hidden)." in lines[1] and "s3cret" not in out, out + err
code, out, err = run("run", "Scripts/2 Use")
assert code == 1 and "{{next}} has no value" in out, out + err
# What a script sends is listed too.
put(box + "/Scripts/3 Sign in.http", "GET {{host}}/x\n# @before\n# | const r = await pm.sendRequest(pm.variables.replaceIn('{{host}}/login?k={{api_token}}'));\n# | pm.request.headers.add({key: 'X-Path', value: CryptoJS.AES.decrypt(CryptoJS.AES.encrypt(r.json().path, 'p').toString(), 'p').toString(CryptoJS.enc.Utf8)});\n# @check body contains \"X-Path\": \"/login?k=\n\n")
code, out, err = run("run", "Scripts/3 Sign in", "--scripts")
lines = out.splitlines()
assert code == 0 and lines[0].startswith("ok    200") and lines[1].startswith("      Sent by the script: GET localhost:8765/login?k=(hidden): 200 in ") and len(lines) == 3, out + err
code, out, err = run("run", "Scripts/2 Use", "--scripts", "--env", "Bad")
assert code == 1 and "{{next}} has no value" in out, out + err
put(box + "/Scripts/2 Use.http", "GET {{host}}/x\n# @after\n# | 1\n\n")
code, out, err = run("run", "Scripts/2 Use")
assert code == 1 and "Use --scripts, or turn them on in the window." in out, out + err

# An address in another language.
put(box + "/Words/سلام.http", "GET {{host}}/سلام?q=日本&n=%D8%B3\n# @check path is /%D8%B3%D9%84%D8%A7%D9%85?q=%E6%97%A5%E6%9C%AC&n=%D8%B3\n\n")
code, out, err = run("run", "Words")
assert code == 0 and "Words/سلام" in out and "1 check passed" in out, out + err

# An order of your own, stopping at a failure, and reports.
put(box + "/Smoke.run", "\ufeff# Sign in first\r\n\r\nshop/2 é cleanup\r\nShop/1 Sign in\r\nShop\r\nRows/Get\r\n")
code, out, err = run("run", "Smoke.run", "--report", "r.xml")
lines = out.splitlines()
assert code == 1 and not err and [" ".join(l.split("  ")[-2:-1]) for l in lines[:2]] == ["Shop/1 Sign in", "Shop"], out + err
assert "Rows/Get" in lines[2] and lines[3].startswith("ok    200  GET  Shop/2 é  ") and lines[4] == "4 requests, 2 failed. Environment: Local", out
suite = xml.etree.ElementTree.parse(home + "/r.xml").getroot()[0]
assert suite.attrib == {"name": "Smoke.run", "tests": "4", "failures": "2", "errors": "0", "skipped": "0"} and [c.get("name") for c in suite] == ["Shop/1 Sign in", "Shop", "Rows/Get", "Shop/2 é"]
assert [len(c) for c in suite] == [0, 1, 1, 0] and "{{path}} has no value" in suite[2][0].get("message") and "s3cret" not in open(home + "/r.xml", encoding="utf-8").read()
code, out, err = run("run", "Smoke.run", "--bail", "--report=r.json", "--data", "rows.json") if not put(home + "/rows.json", '[{"path": "users"}, {"path": "x"}]') else None
lines = out.splitlines()
assert code == 1 and len(lines) == 4 and "FAIL  row 1  418  GET  Shop  " in lines[1] and "row 1  200  GET  Shop/2 é  " in lines[2], out + err
assert lines[3] == "3 requests for 2 rows, 1 failed, 5 not sent. Environment: Local", out
got = json.load(open(home + "/r.json", encoding="utf-8"))
assert (got["sent"], got["failed"], got["skipped"], got["environment"]) == (3, 1, 5, "Local") and [r["result"] for r in got["requests"]] == ["passed", "failed", "skipped", "passed"] + ["skipped"] * 4, got
code, out, err = run("run", "Odd", "--bail")
assert code == 1 and out.splitlines()[1] == "1 request, 1 failed, 3 not sent. Environment: Local", out
# More than once, with a pause, and scripts that choose what comes next.
start = time.time()
code, out, err = run("run", "Shop/1 Sign in", "--times", "3", "--delay=300", "--report", "r.xml")
assert code == 0 and time.time() - start >= 0.6 and out.splitlines()[2].startswith("ok    round 3  200  GET  Shop/1 Sign in") and out.splitlines()[3] == "3 requests for 3 rounds, 0 failed. Environment: Local", out + err
assert [c.get("name") for c in xml.etree.ElementTree.parse(home + "/r.xml").getroot()[0]] == [f"Shop/1 Sign in, row {i}" for i in (1, 2, 3)]
for name, path, part, code in [("1 a", "users", "after", "pm.execution.setNextRequest('3 c')"), ("2 b", "users", "after", ""), ("3 c", "teapot", "before", "pm.execution.skipRequest()"), ("4 d", "users", "after", "pm.execution.setNextRequest(null)"), ("5 e", "teapot", "after", "")]:
    put(box + f"/Flow/{name}.http", f"GET {{{{host}}}}/{path}\n# @{part}\n# | {code}\n\n")
code, out, err = run("run", "Flow", "--scripts", "--report", "r.json")
assert code == 0 and [l.split("Flow/")[1][0] for l in out.splitlines()[:-1]] == ["1", "3", "4"] and out.splitlines()[1] == "skip  Flow/3 c" and "2 requests, 0 failed, 1 not sent" in out, out + err
assert [r["result"] for r in json.load(open(home + "/r.json", encoding="utf-8"))["requests"]] == ["passed", "skipped", "passed"]
put(box + "/Flow/1 a.http", "GET {{host}}/users\n# @after\n# | pm.execution.setNextRequest('nope')\n\n")
code, out, err = run("run", "Flow", "--scripts")
assert code == 1 and "chose nope" in out and "1 request, 1 failed" in out, out + err
for words in [["--times", "0"], ["--times", "x"], ["--delay", "70000"], ["--times", "2", "--data", "rows.json"]]:
    code, out, err = run("run", "Shop", *words)
    assert code == 2 and not out, (words, code, out, err)

# Several at a time. The sixth one saves a value, so the last two wait for it.
for i in range(1, 9):
    put(box + f"/Many/{i}.http", f"GET {{{{host}}}}/slow?{i}{'&who={{who}}' if i > 6 else ''}\n" + ("# @set who = path\n\n" if i == 6 else "\n"))
start = time.time()
code, out, err = run("run", "Many", "--parallel", "5")
took = time.time() - start
assert code == 0 and [l.split("Many/")[1][0] for l in out.splitlines()[:-1]] == list("12345678") and "8 requests, 0 failed" in out, out + err
assert 0.9 <= took < 2.3, took
for words in [["--parallel", "0"], ["--parallel", "51"], ["--parallel", "2", "--bail"], ["--parallel", "2", "--delay", "5"]]:
    code, out, err = run("run", "Many", *words)
    assert code == 2 and not out, (words, code, out, err)
code, out, err = run("run", "Odd", "--parallel", "3")
assert code == 1 and out.count("FAIL") == 4 and "s3cret" not in out + err, out + err
code, out, err = run("run", "Smoke.run", "--parallel", "4")
assert [" ".join(l.split("  ")[-2:-1]) for l in out.splitlines()[:2]] == ["Shop/1 Sign in", "Shop"] and "Shop/2 é" in out.splitlines()[3], out + err

put(box + "/Wrong.run", "Shop\n\nNope cleanup\n")
put(box + "/Empty.run", "# nothing\n")
for words, why in [(["Wrong.run"], "line 3: there is no request named Nope"), (["Empty.run"], "line 1"), (["Nope.run"], "There is no file Nope.run"), (["Shop", "--report", "r.txt"], ".xml or .json"), (["Shop/", "--report", "no/r.xml"], "Could not save")]:
    code, out, err = run("run", *words)
    assert code == 2 and why in err, (words, code, out, err)

# gRPC, with the servers of tests/grpc. Go builds these first.
end = time.time() + 90
for port in (8771, 8774):
    while True:
        try:
            socket.create_connection(("127.0.0.1", port), 2).close()
            break
        except OSError:
            assert time.time() < end, "tests/grpc isn't running"
            time.sleep(0.2)
orders = "grpc://127.0.0.1:8771/shop.Orders"
proto = os.path.join(os.path.dirname(os.path.abspath(__file__)), "grpc", "shop.proto")
put(box + "/Rpc/1 Add.http", "POST " + orders + "/Add\n# @set sum = n\n# @check n is 42\n\n[{\"n\": 40}, {\"n\": 2}]")
put(box + "/Rpc/2 Count.http", "POST " + orders + "/Count\n\n{\"n\": 3}")
put(box + "/Rpc/3 Web.http", "GET {{host}}/x?sum={{sum}}\n\n")
put(box + "/Rpc/4 Proto.http", "POST grpc://127.0.0.1:8774/shop.Orders/Fail\n# @proto " + proto + "\n\n{}")
code, out, err = run("run", "Rpc")
lines = out.splitlines()
assert code == 0 and not err and len(lines) == 5, out + err
assert lines[0].startswith("ok    0 OK  gRPC  Rpc/1 Add  ") and lines[0].endswith("  1 check passed") and lines[1].startswith("ok    0 OK  gRPC  Rpc/2 Count  "), out
assert lines[2].startswith("ok    200  GET  Rpc/3 Web  ") and lines[3].startswith("ok    0 OK  gRPC  Rpc/4 Proto  "), out
put(box + "/Bad rpc/1 Fail.http", "POST " + orders + "/Fail\n\n{\"n\": 5}")
put(box + "/Bad rpc/2 None.http", "POST grpc://127.0.0.1:8771\n\n")
put(box + "/Bad rpc/3 Gone.http", "POST grpc://127.0.0.1:9/a.B/C\n\n")
code, out, err = run("run", "Bad rpc")
lines = out.splitlines()
assert code == 1 and lines[0].startswith("FAIL  5 NOT_FOUND  gRPC  Bad rpc/1 Fail  ") and "no order" not in out, out
assert lines[1].startswith("FAIL  ---  gRPC  ") and "The address has no method" in lines[1] and "refused the connection" in lines[2] and lines[3].startswith("3 requests, 3 failed"), out

put(box + "/Bad rpc.http", "POST " + orders + "/Nope\n\n")
assert "Choose one in the Message tab." in run("run", "Bad rpc")[1]
put(home + "/d.csv", '\ufeffpath\r\nusers\r\nteapot\r\n"a,b"\r\n')
code, out, err = run("run", "Rows", "--data", "d.csv")
lines = out.splitlines()
assert code == 1 and lines[0].startswith("ok    row 1  200  GET  Rows/Get") and lines[1].startswith("FAIL  row 2  418") and lines[2].startswith("ok    row 3  200"), out
assert lines[3] == "3 requests for 3 rows, 1 failed. Environment: Local", out

# A folder that came with a Git repository, without ~/Transfuse.
put(other + "/In/Get.http", "GET http://localhost:8765/users\n\n")
code, out, err = run("run", "In", "--dir", "api", cwd=home + "/repo")
assert code == 0 and "1 request, 0 failed. No environment was used." in out, out + err
assert os.listdir(other) == ["In"]
# It neither looks for updates nor keeps anything.
assert not [f for f in os.listdir(box) if f in (".updates", ".sent", ".history", ".tokens")]
# A mock server, with an example, a request without one, and clients that behave badly.
put(box + "/Mock/List.http", "GET {{host}}/users\n# @example 200\n# | [1, \"é\"]\n\n")
put(box + "/Mock/Big.http", "GET {{host}}/big\n# @example 200 text/plain\n# | " + "x" * 3_000_000 + "\n\n")
put(box + "/Mock/Add.http", "POST {{host}}/users\n# @example 201\n# | {}\n\n")
put(box + "/Mock/None.http", "GET {{host}}/none\n\n")
for words in [["mock"], ["mock", "Nope"], ["mock", "Shop", "--data", "x"], ["mock", "Mock", "--port", "0"], ["mock", "Mock", "--port", "8765"]]:
    code, out, err = run(*words)
    assert code == 2 and not out and "transfuse --help" in err, (words, code, out, err)
p = subprocess.Popen([os.path.abspath(sys.argv[1]), "mock", "mock/", "--port", "4123"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, env=env, cwd=home)
atexit.register(p.kill)
assert b"http://localhost:4123" in p.stdout.readline()


def ask(method, path, body=None, headers={}):
    c = http.client.HTTPConnection("127.0.0.1", 4123, timeout=10)
    c.request(method, path, body, headers, encode_chunked="Transfer-Encoding" in headers)
    r = c.getresponse()
    return r.status, r.read(), r


silent = [socket.create_connection(("127.0.0.1", 4123)) for _ in range(5)]
status, body, r = ask("GET", "/users?x=1", headers={"Origin": "http://localhost:3000"})
assert (status, body) == (200, '[1, "é"]'.encode()) and r.getheader("Content-Type") == "application/json" and r.getheader("Access-Control-Allow-Origin") == "http://localhost:3000"
assert p.stdout.readline().decode().split() == ["200", "GET", "/users?x=1", "Mock/List"]
# The server waits when nobody reads its lines, and a pipe on Windows holds only a few of them.
threading.Thread(target=p.stdout.read, daemon=True).start()
assert ask("GET", "/users", headers={"Origin": "https://evil.test"})[2].getheader("Access-Control-Allow-Origin") is None
assert ask("GET", "/users", headers={"Host": "evil.test"})[0] == 403
assert len(ask("GET", "/big")[1]) == 3_000_000
assert ask("POST", "/users", b"y" * 2_000_000)[:2] == (201, b"{}")
assert ask("POST", "/users", iter([b"a" * 70_000, b"b" * 10]), {"Transfer-Encoding": "chunked"})[:2] == (201, b"{}")
assert ask("GET", "/none")[0] == 501 and ask("GET", "/nope")[0] == 404 and ask("HEAD", "/users")[:2] == (200, b"")
with concurrent.futures.ThreadPoolExecutor(20) as many:
    assert all(x[0] == 200 for x in many.map(lambda _: ask("GET", "/users"), range(200)))
put(box + "/Mock/None.http", "GET {{host}}/none\n# @example 200\n# | new\n\n")
time.sleep(0.6)
assert ask("GET", "/none")[:2] == (200, b"new")
p.kill()

# Settings can name another folder, and a time limit that the server is too slow for.
silent_server = socket.create_server(("127.0.0.1", 0))
team = os.path.join(home, "team é")
put(team + "/Ours/Slow.http", f"GET 127.0.0.1:{silent_server.getsockname()[1]}/\n\n")
put(team + "/.view", "limit 10\n")
put(box + "/.folder", team + "\n")
began = time.time()
code, out, err = run("run", "Ours")
assert code == 1 and "time limit" in out + err and 9 < time.time() - began < 20, (code, out, err)
os.remove(box + "/.folder")
assert run("run", "Ours")[0] == 2
print("RESULT cli worked", flush=True)
