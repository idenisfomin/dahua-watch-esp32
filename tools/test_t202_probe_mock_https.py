#!/usr/bin/env python3
"""T-202 oracle M01-M19: the real Mac CLI against a loopback mock HTTPS Dahua.

  test_t202_probe_mock_https.py <test-build-probe> <production-probe> [--only ID,..]

The test build is compiled with -DT202_TEST_LOOPBACK (127.0.0.1 only).
Credentials are typed into a pseudo-terminal exactly like a real run.
Certificates are generated per run in a temporary directory; nothing touches
the network beyond 127.0.0.1 and nothing is written to the repository.
Exit 0 only if every selected scenario matches the frozen oracle.
"""
import fcntl
import json
import os
import select
import shutil
import subprocess
import sys
import tempfile
import termios
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SERVER = HERE / "t202_mock_dahua_https.py"
HOST = "nvr.t202.test"
USER = "lab_account"
PASSWORD = "fixture-only-password"
SECRETS = (PASSWORD, USER, "Test Realm 001", "123456789", "admin", "viewer",
           "127.0.0.1", HOST, "83A1640489FCAF5F9A9AF91B75CF4ED8")
OPENSSL = shutil.which("openssl") or "/usr/bin/openssl"


def sh(*args, cwd):
    subprocess.run(args, cwd=cwd, check=True, capture_output=True, timeout=60)


def make_pki(d):
    def ca(name):
        sh(OPENSSL, "req", "-x509", "-newkey", "rsa:2048", "-nodes",
           "-keyout", f"{name}.key", "-out", f"{name}.pem", "-days", "30",
           "-subj", f"/CN=T202 {name}", "-addext", "basicConstraints=critical,CA:TRUE",
           "-addext", "keyUsage=critical,keyCertSign,cRLSign", cwd=d)

    def leaf(name, cn, issuer, days=30):
        (d / f"{name}.ext").write_text(
            f"subjectAltName=DNS:{cn}\nbasicConstraints=CA:FALSE\n"
            "keyUsage=critical,digitalSignature,keyEncipherment\n"
            "extendedKeyUsage=serverAuth\n")
        sh(OPENSSL, "req", "-newkey", "rsa:2048", "-nodes", "-keyout",
           f"{name}.key", "-out", f"{name}.csr", "-subj", f"/CN={cn}", cwd=d)
        sh(OPENSSL, "x509", "-req", "-in", f"{name}.csr", "-CA", f"{issuer}.pem",
           "-CAkey", f"{issuer}.key", "-CAcreateserial", "-out", f"{name}.pem",
           "-days", str(days), "-sha256", "-extfile", f"{name}.ext", cwd=d)

    ca("ca_good")
    ca("ca_other")
    leaf("leaf_good", HOST, "ca_good")
    leaf("leaf_foreign", HOST, "ca_other")
    leaf("leaf_wrongname", "other.t202.test", "ca_good")
    leaf("leaf_longlived", HOST, "ca_good", days=3650)


def start_server(d, scenario, cert, plain=False):
    port_file = d / f"port-{scenario}-{time.monotonic_ns()}"
    log = d / f"log-{port_file.name}.json"
    args = [sys.executable, "-I", str(SERVER), "--scenario", scenario,
            "--port-file", str(port_file), "--log", str(log)]
    if plain:
        args.append("--plain")
    else:
        args += ["--cert", str(d / f"{cert}.pem"), "--key", str(d / f"{cert}.key")]
    proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 10
    while not port_file.exists():
        if time.monotonic() > deadline or proc.poll() is not None:
            proc.kill()
            raise RuntimeError("mock server did not start")
        time.sleep(0.05)
    return proc, int(port_file.read_text()), log


def free_port():
    import socket
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def run_probe(exe, mode, port, ca, password=PASSWORD, timeout=25):
    """Child: stdin/stderr = pty (controlling tty), stdout = pipe."""
    args = [exe, mode, "--host", HOST, "--ip", "127.0.0.1",
            "--port", str(port), "--ca", str(ca)]
    master, slave = os.openpty()
    out_r, out_w = os.pipe()
    pid = os.fork()
    if pid == 0:
        try:
            os.setsid()
            fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
            os.dup2(slave, 0)
            os.dup2(slave, 2)
            os.dup2(out_w, 1)
            for fd in (master, slave, out_r, out_w):
                os.close(fd)
            os.execv(exe, args)
        finally:
            os._exit(127)
    os.close(slave)
    os.close(out_w)
    tty_text, stdout = b"", b""
    sent_user = sent_pass = False
    deadline = time.monotonic() + timeout
    open_fds = {master, out_r}
    while open_fds and time.monotonic() < deadline:
        ready, _, _ = select.select(list(open_fds), [], [], 0.2)
        for fd in ready:
            try:
                chunk = os.read(fd, 4096)
            except OSError:
                chunk = b""
            if not chunk:
                open_fds.discard(fd)
                continue
            if fd == master:
                tty_text += chunk
                if not sent_user and b"username:" in tty_text:
                    os.write(master, USER.encode() + b"\n")
                    sent_user = True
                if not sent_pass and b"password (not echoed):" in tty_text:
                    os.write(master, password.encode() + b"\n")
                    sent_pass = True
            else:
                stdout += chunk
        if out_r not in open_fds:
            break
    try:
        _, status = os.waitpid(pid, 0)
    finally:
        os.close(master)
        if out_r in open_fds:
            os.close(out_r)
    return os.waitstatus_to_exitcode(status), stdout.decode(errors="replace"), \
        tty_text.decode(errors="replace")


def server_log(log):
    try:
        return json.loads(Path(log).read_text())
    except (OSError, ValueError):
        return {"events": [], "password_leaks": 0}


def methods(log):
    return [e.get("method") for e in server_log(log)["events"] if "post" in e]


FULL = ["global.login", "global.login", "userManager.getUserInfoAll", "global.logout"]


def expect(cond, msg, failures, sid):
    if not cond:
        failures.append(f"{sid}: {msg}")


def scenarios(d, test_exe, prod_exe):
    """Yield (id, callable) pairs; each callable returns list of failures."""
    ca = d / "ca_good.pem"

    def live(sid, scenario, *, cert="leaf_good", plain=False, password=PASSWORD,
             code=3, contains=(), m=None, posts=None, timeout=25):
        def check():
            f = []
            proc, port, log = start_server(d, scenario, cert, plain)
            try:
                t0 = time.monotonic()
                rc, out, _ = run_probe(test_exe, "--allow-live", port, ca, password, timeout)
                elapsed = time.monotonic() - t0
            finally:
                proc.kill()
                proc.wait()
            expect(rc == code, f"exit {rc} != {code}; out={out.strip()}", f, sid)
            for c in contains:
                expect(c in out, f"missing {c!r} in {out.strip()}", f, sid)
            if m is not None:
                expect(methods(log) == m, f"server methods {methods(log)} != {m}", f, sid)
            if posts is not None:
                expect(len(methods(log)) == posts, f"server POSTs {len(methods(log))} != {posts}", f, sid)
            expect(server_log(log)["password_leaks"] == 0, "password reached server", f, sid)
            for s in SECRETS:
                expect(s not in out, f"stdout leaks {s!r}", f, sid)
            expect(elapsed < 20, f"took {elapsed:.1f}s", f, sid)
            return f
        return sid, check

    def tls(sid, cert, code, contains):
        def check():
            f = []
            proc, port, log = start_server(d, "success", cert)
            try:
                rc, out, tty = run_probe(test_exe, "--tls-check", port, ca)
            finally:
                proc.kill()
                proc.wait()
            expect(rc == code, f"exit {rc} != {code}; out={out.strip()}", f, sid)
            for c in contains:
                expect(c in out, f"missing {c!r} in {out.strip()}", f, sid)
            expect(methods(log) == [], "tls-check produced an HTTP request", f, sid)
            expect("username" not in tty, "tls-check asked for credentials", f, sid)
            for s in SECRETS:
                expect(s not in out, f"stdout leaks {s!r}", f, sid)
            return f
        return sid, check

    yield live("M01", "success", code=0, m=FULL,
               contains=("USER_LIST_COMPLETENESS_NOT_VERIFIED", "RECORD_COUNT=2",
                         "LOGOUT=confirmed", "NO_BASELINE_UPDATE"))
    yield live("M02", "success", password="wrong-fixture-password",
               m=FULL[:2] + [FULL[3]],
               contains=("RESULT=auth_rejected", "DEVICE_ERROR_CODE=268632081",
                         "LOGOUT=confirmed", "FAILED_STAGE=auth"))
    yield live("M03", "success", cert="leaf_foreign", posts=0,
               contains=("RESULT=transport_error", "TRANSPORT=tls_verify"))
    yield live("M04", "success", cert="leaf_wrongname", posts=0,
               contains=("RESULT=transport_error", "TRANSPORT=tls_verify"))
    yield live("M05", "timeout", m=["global.login"],
               contains=("RESULT=transport_error", "TRANSPORT=timeout"))

    def refused():
        f = []
        rc, out, _ = run_probe(test_exe, "--allow-live", free_port(), ca)
        expect(rc == 3, f"exit {rc}", f, "M06")
        expect("TRANSPORT=connect" in out, out.strip(), f, "M06")
        return f
    yield "M06", refused
    yield live("M07", "http401", m=["global.login"],
               contains=("TRANSPORT=http_status", "HTTP_STATUS=401"))
    yield live("M08", "oversized", m=FULL,
               contains=("TRANSPORT=too_large", "FAILED_STAGE=list", "LOGOUT=confirmed"))
    yield live("M09", "drop", m=FULL,
               contains=("TRANSPORT=recv", "FAILED_STAGE=list", "LOGOUT=confirmed"))
    yield live("M10", "unsupported", m=FULL,
               contains=("RESULT=user_list_invalid", "SNAPSHOT=rpc_rejected",
                         "DEVICE_ERROR_CODE=268894210", "LOGOUT=confirmed"))
    yield live("M11", "empty", m=FULL, contains=("SNAPSHOT=invalid_fields",))
    yield live("M12", "duplicate", m=FULL, contains=("SNAPSHOT=duplicate_name",))
    yield live("M13", "badjson", m=FULL, contains=("SNAPSHOT=malformed",))
    yield live("M14", "success", plain=True, posts=0,
               contains=("RESULT=transport_error", "TRANSPORT=tls_handshake"))
    yield live("M15", "redirect", m=["global.login"],
               contains=("TRANSPORT=http_status", "HTTP_STATUS=302"))
    yield tls("M16", "leaf_good", 0, ("T202_TLS_CHECK_OK",))
    yield tls("M17", "leaf_foreign", 3, ("T202_TLS_CHECK_FAILED", "TRANSPORT=tls_verify"))

    def prod_rejects_loopback():
        f = []
        for mode in ("--tls-check", "--allow-live", "--dry-run"):
            r = subprocess.run([prod_exe, mode, "--host", HOST, "--ip", "127.0.0.1",
                                "--port", "443", "--ca", str(ca)],
                               capture_output=True, text=True, timeout=10)
            expect(r.returncode == 2, f"{mode} exit {r.returncode}", f, "M19")
        return f
    yield "M19", prod_rejects_loopback


def observe_longlived(d, test_exe):
    """Informational only: does macOS accept a 10-year device-style leaf?"""
    proc, port, _ = start_server(d, "success", "leaf_longlived")
    try:
        rc, out, _ = run_probe(test_exe, "--tls-check", port, d / "ca_good.pem")
    finally:
        proc.kill()
        proc.wait()
    return "ACCEPTED" if rc == 0 else f"REJECTED ({out.strip()})"


def main(argv):
    if len(argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    test_exe, prod_exe = argv[1], argv[2]
    only = None
    if len(argv) == 5 and argv[3] == "--only":
        only = set(argv[4].split(","))
    with tempfile.TemporaryDirectory(prefix="t202-mock-") as tmp:
        d = Path(tmp)
        make_pki(d)
        all_failures = []
        for sid, check in scenarios(d, test_exe, prod_exe):
            if only and sid not in only:
                continue
            failures = check()
            print(f"{sid} {'PASS' if not failures else 'FAIL'}")
            for item in failures:
                print("   ", item)
            all_failures += failures
        if only is None:
            print("OBSERVATION long-lived (3650 d) leaf on this Mac:",
                  observe_longlived(d, test_exe))
    if all_failures:
        print(f"T202_PROBE_MOCK_HTTPS_FAIL ({len(all_failures)} deviations)")
        return 1
    print("T202_PROBE_MOCK_HTTPS_PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
