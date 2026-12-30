#!/usr/bin/env python3
"""Tests of Options > Check for updates (OpenClaw/Engine/Update/UpdateCore.cpp)
on a computer, against a small server that behaves like GitHub's releases.

  tests/update/run.py            needs a C++ compiler, libcurl and OpenSSL
  tests/update/run.py --online   also GitHub itself: its certificate
  tests/update/run.py --deps DIR    libcurl and OpenSSL (static) from DIR, and the
                                    certificates loaded the way the Vita does it
"""
import functools
import http.server
import os
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
FILES = {
    "eboot.bin": b"program 1" * 200000,
    "ASSETS.ZIP": b"assets 1" * 100000,
    "music/soundfont.sf3": b"music" * 100000,
    "config.xml": b"<config/>",
    "sce_sys/param.sfo": b"title",
}


BUNDLE = next((p for p in ("/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem") if os.path.exists(p)), None)
LOCKS = 150   # fewer than one for each certificate of a usual list, with what the rest needs


class Server(http.server.BaseHTTPRequestHandler):
    release, faults, asked = None, {}, []

    def do_GET(self):
        name = self.path.rsplit("/", 1)[-1]
        if self.path.startswith("/r/latest/download/") or self.path.startswith("/r/download/build-2/"):
            self.send_response(302)   # as GitHub does
            self.send_header("Location", "/storage/" + name)
            self.end_headers()
            return
        file = self.release / name
        if not self.path.startswith("/storage/") or not file.exists():
            self.send_error(404)
            return
        self.asked.append(name)
        data, fault = file.read_bytes(), self.faults.get(name)
        self.send_response(200)
        self.send_header("Content-Length", str(len(data) + (10 if fault == "long" else 0)))
        self.end_headers()
        if fault == "damaged":
            data = data[:-1] + b"?"
        elif fault == "long":
            data += b"0123456789"
        elif fault == "cut":
            data = data[:len(data) // 2]
        try:
            self.wfile.write(data)
        except OSError:
            pass

    def log_message(self, *args):
        pass


def flag(*command):
    return subprocess.run(command, capture_output=True, text=True).stdout.split()


def deps():
    return pathlib.Path(sys.argv[sys.argv.index("--deps") + 1]) if "--deps" in sys.argv else None


def build(folder):
    if deps():
        # (what the Vita has: curl 8.17.0 and OpenSSL 1.1.1)
        exe, lib = folder / "cli", deps() / "lib"
        frameworks = [w for n in ("CoreFoundation", "CoreServices", "SystemConfiguration") for w in ("-framework", n)]
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined", "-DRECLAW_UPDATER=1",
                        "-DRECLAW_UPDATE_OWN_TRUST=1", "-DCURL_STATICLIB", f"-I{deps()}/include",
                        str(HERE / "cli.cpp"), str(HERE / "locks.cpp"), str(REPO / "OpenClaw/Engine/Update/UpdateCore.cpp"),
                        str(lib / "libcurl.a"), str(lib / "libssl.a"), str(lib / "libcrypto.a"), "-lz", "-lpthread",
                        *(frameworks if sys.platform == "darwin" else ["-ldl"]), "-o", str(exe)], check=True)
        return exe
    prefix = flag("brew", "--prefix", "openssl@3") if sys.platform == "darwin" else []
    crypto = [f"-I{prefix[0]}/include", f"-L{prefix[0]}/lib"] if prefix else []
    exe = folder / "cli"
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined", "-DRECLAW_UPDATER=1", *crypto,
                    str(HERE / "cli.cpp"), str(REPO / "OpenClaw/Engine/Update/UpdateCore.cpp"),
                    "-lcurl", "-lcrypto", "-lpthread", "-o", str(exe)], check=True)
    return exe


def tree(folder):
    return {str(p.relative_to(folder)): p.read_bytes() for p in sorted(folder.rglob("*")) if p.is_file()}


class Case:
    """An installed build 1 and a release of build 2 with another program,
    other assets and one more file."""
    def __init__(self, root, exe, base):
        self.root, self.exe, self.base = root, exe, base
        self.app, self.stage, self.release = root / "app", root / "data/update", root / "release"
        (root / "data").mkdir(parents=True)
        for name, data in FILES.items():
            path = self.app / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        self.old = tree(self.app)
        new = {**FILES, "eboot.bin": b"program 2" * 210000, "ASSETS.ZIP": b"assets 2" * 90000,
               "extra/new.txt": b"new", "sce_sys/param.sfo": b"another title"}
        with zipfile.ZipFile(root / "new.vpk", "w") as vpk:
            for name, data in new.items():
                vpk.writestr(name, data)
        subprocess.run([sys.executable, str(REPO / "scripts/make_update.py"), str(root / "new.vpk"), "2", str(self.release)],
                       check=True, capture_output=True)
        self.new = {**new, "sce_sys/param.sfo": b"title"}   # (not part of an update)
        Server.release, Server.faults, Server.asked = self.release, {}, []

    def run(self, command, *more, build=1, releases=None, ca=os.devnull, protocols="http", locks=0):
        done = subprocess.run([str(self.exe), command, str(build), releases or self.base, f"{self.app}/", f"{self.stage}/",
                               str(ca), protocols, *map(str, more)], capture_output=True, text=True, timeout=50,
                              env={**os.environ, "LOCK_LIMIT": str(locks)})
        assert done.returncode == 0, done.stderr
        self.detail = done.stderr.strip()
        return done.stdout.split()

    def untouched(self):
        assert tree(self.app) == self.old, "the installed files changed"
        assert not (self.stage / "ready.txt").exists(), "marked as ready"


CHANGED = ["ASSETS.ZIP", "eboot.bin", "extra/new.txt"]


def test_update(c):
    assert c.run("check") == ["None", *CHANGED]
    assert c.run("download") == ["None", *CHANGED]
    assert sorted(set(Server.asked)) == ["ASSETS.ZIP", "eboot.bin", "extra_new.txt", "update.txt"], Server.asked
    assert tree(c.app) == c.old, "replaced before the restart"
    assert c.run("apply") == ["Done"]
    assert tree(c.app) == c.new
    assert not c.stage.exists(), "files left behind"
    assert c.run("apply") == ["Nothing"], "would start again for ever"


def test_newest_already(c):
    assert c.run("download", build=2) == ["None"]
    assert c.run("download", build=3) == ["None"]
    c.untouched()


def test_damaged_file(c):
    for fault in ("damaged", "long"):
        Server.faults = {"eboot.bin": fault}
        assert c.run("download")[0] == "Damaged", c.detail
        c.untouched()


def test_connection_lost_then_again(c):
    Server.faults = {"eboot.bin": "cut"}
    assert c.run("download")[0] == "Network", c.detail
    c.untouched()
    Server.faults, Server.asked = {}, []
    assert c.run("download")[0] == "None"
    assert "ASSETS.ZIP" not in Server.asked, "downloaded twice"
    assert c.run("apply") == ["Done"] and tree(c.app) == c.new


def test_cancel(c):
    assert c.run("download", 0)[0] == "Cancelled"
    c.untouched()


def test_nothing_published(c):
    (c.release / "update.txt").unlink()
    assert c.run("check") == ["NoRelease"]


def test_no_server(c):
    assert c.run("check", releases="http://127.0.0.1:1/") == ["Network"]


def test_only_https(c):
    assert c.run("check", protocols="https") == ["Network"]


def test_certificate(c):
    def make(name, host):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=" + name,
                        "-addext", "subjectAltName=" + host, "-keyout", str(c.root / (name + ".key")),
                        "-out", str(c.root / (name + ".pem"))], check=True, capture_output=True)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(c.root / (name + ".pem"), c.root / (name + ".key"))
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
        server.socket = context.wrap_socket(server.socket, server_side=True)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        return c.root / (name + ".pem"), f"https://127.0.0.1:{server.server_port}/r/"
    trusted, right = make("right", "IP:127.0.0.1")
    other, wrong = make("wrong", "DNS:example.org")
    assert c.run("check", releases=right, ca=trusted, protocols="https")[0] == "None", c.detail
    assert c.run("check", releases=right, ca=other, protocols="https") == ["Certificate"], c.detail
    assert c.run("check", releases=wrong, ca=other, protocols="https") == ["Certificate"], c.detail
    assert c.run("check", releases=right, protocols="https") == ["TrustList"], c.detail
    if deps():
        # one certificate that cannot be read does not take the others with it
        mixed = c.root / "mixed.pem"
        broken = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n"
        mixed.write_text("# comment\n" + broken + trusted.read_text() + broken + other.read_text())
        assert c.run("check", releases=right, ca=mixed, protocols="https")[0] == "None", c.detail
        assert c.run("check", releases=wrong, ca=mixed, protocols="https") == ["Certificate"], c.detail
        mixed.write_text(broken)
        assert c.run("check", releases=right, ca=mixed, protocols="https") == ["TrustList"], c.detail
        assert "0 read, 0 kept, 1 refused" in c.detail, c.detail
        # over 100 others in the list, and the console short of locks
        many = c.root / "many.pem"
        many.write_text(pathlib.Path(BUNDLE).read_text() + trusted.read_text())
        assert c.run("check", releases=right, ca=many, protocols="https", locks=LOCKS)[0] == "None", c.detail
        assert c.run("check", releases=wrong, ca=many, protocols="https", locks=LOCKS) == ["Certificate"], c.detail


def test_bad_lists(c):
    good = (c.release / "update.txt").read_text()
    line = next(l for l in good.splitlines() if l.endswith(" config.xml config.xml"))
    bad = [good.replace("end\n", ""), good.replace("build 2", "build 0"), good.replace("update 1", "update 9"),
           "<html>sign in to this Wi-Fi</html>", "", "\n".join(l for l in good.splitlines() if "eboot" not in l) + "\n"]
    for path in ("../config.xml", "/config.xml", "ux0:data/x", "a/../../x", "sce_sys/param.sfo", "a//b", ".x"):
        bad.append(good.replace(line, line.replace(" config.xml ", f" {path} ")))
    bad.append(good.replace(line, line[:-len("config.xml")] + "../config.xml"))
    for text in bad:
        assert text != good
        (c.release / "update.txt").write_text(text)
        assert c.run("download") == ["Damaged"], text[:80]
        c.untouched()


def test_memory_card_not_writable(c):
    c.stage.mkdir()
    c.stage.chmod(0o500)
    try:
        assert c.run("download")[0] == "Storage", c.detail
        c.untouched()
    finally:
        c.stage.chmod(0o700)


def test_downloaded_file_lost(c):
    c.run("download")
    (c.stage / "eboot.bin").write_bytes(b"half")
    assert c.run("apply") == ["Failed"]
    c.untouched()
    assert c.run("apply") == ["Nothing"]


def test_switched_off_while_replacing(c):
    c.run("download")
    os.replace(c.stage / "ASSETS.ZIP", c.app / "ASSETS.ZIP")   # one done, one with its old file moved away
    os.replace(c.app / "eboot.bin", c.app / "eboot.bin.old")
    assert c.run("apply") == ["Done"]
    now = tree(c.app)
    now.pop("eboot.bin.old", None)
    assert now == c.new


def test_file_cannot_be_moved(c):
    c.run("download")
    c.app.chmod(0o500)      # no renaming here, but the files can be written
    (c.stage / "extra_new.txt").unlink()
    text = (c.stage / "ready.txt").read_text().splitlines()
    (c.stage / "ready.txt").write_text("\n".join(l for l in text if "extra" not in l) + "\n")
    try:
        assert c.run("apply") == ["Done"], c.detail
    finally:
        c.app.chmod(0o700)
    assert {**tree(c.app), "extra/new.txt": b"new"} == c.new


def test_online(c, bundle):
    github = "https://github.com/eHerbaciarz/reclaw-engine/releases/"   # (has no update.txt)
    assert c.run("check", releases=github, ca=bundle, protocols="https") == ["NoRelease"], c.detail
    assert c.run("check", releases=github, protocols="https") == ["TrustList"], c.detail


def main():
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_port}/r/"
    tests = [(n, f) for n, f in globals().items() if n.startswith("test_") and n != "test_online"]
    if "--online" in sys.argv:
        tests.append(("test_online", functools.partial(test_online, bundle=BUNDLE)))
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        folder = pathlib.Path(folder)
        exe = build(folder)
        for name, test in tests:
            try:
                test(Case(folder / name, exe, base))
                print("ok    ", name)
            except (AssertionError, subprocess.TimeoutExpired) as error:
                failed += 1
                print("FAILED", name, "-", error)
    print(f"{len(tests) - failed} of {len(tests)} passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
