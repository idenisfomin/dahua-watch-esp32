#!/usr/bin/env python3
"""Dahua Guard S3: unattended, fail-closed verification on the user's Mac.

Default: offline host tests + ESP-IDF compile only.
Optional read-only serial inspection / LAN TCP reachability require explicit
single-action flags. No eFuse writes, Flash writes, Dahua RPC, tokens or OTA.
Python 3.9+, standard library only. See docs/S3_AUTOPILOT_SPEC.md.
"""
from __future__ import annotations

import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import fcntl
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, Iterator, List, Optional, Sequence

REPO = Path(__file__).resolve().parent.parent
S3 = REPO / "firmware" / "esp32s3"
IDF = Path.home() / "esp" / "esp-idf-v5.5.6"
IDF_PYTHON_SHIM = IDF.parent / ".idf-python311-bin"
REPORT_DIR = REPO / "build" / "s3-autopilot"

# These are the exact reviewed test runners, NOT a glob or dynamically
# downloaded list. Avoid accidental execution of unreviewed new files.
TEST_RUNNERS = (
    "firmware/esp32s3/tests/host/run.sh",
    "firmware/esp32s3/tests/host/run_snapshot.sh",
    "firmware/esp32s3/tests/host/run_default_auth.sh",
    "firmware/esp32s3/tests/host/run_rpc2.sh",
    "firmware/esp32s3/tests/host/run_t202_readonly_probe.sh",
    "firmware/esp32s3/tests/host/run_t202_oracle.sh",
    "firmware/esp32s3/tests/host/run_t202_probe_mock_https.sh",
    "firmware/esp32s3/tests/host/run_https_adapter.sh",
    "firmware/esp32s3/tests/host/run_wifi_retry.sh",
    "firmware/esp32s3/tests/host/run_wifi_link_state.sh",
    "firmware/esp32s3/tests/host/run_wifi_sta_service.sh",
    "firmware/esp32s3/tests/host/run_account_monitor.sh",
    "firmware/esp32s3/tests/host/run_autodelete_model.sh",
    "firmware/esp32s3/tests/host/run_telegram_m2a.sh",
    "firmware/esp32s3/tests/host/run_tg_commands.sh",
    "firmware/esp32s3/tests/host/run_tg_owner_cursor.sh",
    "firmware/esp32s3/tests/host/run_tg_bootstrap.sh",
    "firmware/esp32s3/tests/host/run_tg_recovery.sh",
    "firmware/esp32s3/tests/host/run_alert_outbox.sh",
    "firmware/esp32s3/tests/host/run_provisioning_policy.sh",
    "firmware/esp32s3/tests/host/run_n2_checkpoint.sh",
    "firmware/esp32s3/tests/host/run_n1b_security_gate.sh",
    "firmware/esp32s3/tests/host/run_n1b2_store_model.sh",
    "firmware/esp32s3/tests/host/run_n2b_recovery.sh",
    "firmware/esp32s3/tests/host/run_n2b1_codec.sh",
    "firmware/esp32s3/tests/host/run_n2b2_aead_tx.sh",
    "firmware/esp32s3/tests/host/run_t104d.sh",
    "firmware/esp32s3/tests/host/run_t201c.sh",
    "firmware/esp32s3/tests/host/run_t201f.sh",
    "experiments/fr01/tests/run.sh",
    "experiments/fr01/p6/tests/run.sh",
    "experiments/fr01/p6/tests/run_task_mock.sh",
)

# Truthful release gates; source changes do not imply hardware verification.
STAGES: Dict[str, str] = {
    "N1": "BLOCKED: authenticated owner pairing/protected keys/HIL",
    "N2": "BLOCKED: authenticated durable Flash journal/power-cut HIL",
    "N3": "BLOCKED: proven no-reboot Wi-Fi network-owner HIL",
    "N4": "NOT_RUN: Telegram from physical ESP32-S3",
    "N5": "NOT_VERIFIED: complete Dahua snapshot on exact model/firmware",
    "N6": "NOT_RUN: end-to-end monitored account change",
    "N7": "BLOCKED: independent security/OTA/rollback hardware gates",
}

RFC1918 = tuple(ipaddress.IPv4Network(cidr) for cidr in (
    "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
))


def lan_ipv4(value: str) -> bool:
    """Only literal RFC1918 IPv4. Never allow DNS-based SSRF or public IPs."""
    try:
        address = ipaddress.IPv4Address(value)
    except ipaddress.AddressValueError:
        return False
    return any(address in network for network in RFC1918)


def serial_port_valid(port: str) -> bool:
    """Explicit local serial device, no implicit USB device auto-selection."""
    if not port or "\x00" in port or ".." in port or "/" not in port:
        return False
    if not (port.startswith("/dev/cu.") or port.startswith("/dev/tty.")):
        return False
    try:
        return stat.S_ISCHR(os.stat(port).st_mode)
    except OSError:
        return False


def git_output(*args: str) -> str:
    completed = subprocess.run(
        ["git", "-C", str(REPO), *args],
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        timeout=15, check=True, text=True,
    )
    return completed.stdout.strip()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def sdkconfig_flags() -> Dict[str, bool]:
    """Build config is NOT a claim about actual eFuse or cryptographic state."""
    path = S3 / "sdkconfig"
    if not path.is_file():
        return {}
    watched = (
        "CONFIG_NVS_ENCRYPTION",
        "CONFIG_SECURE_BOOT",
        "CONFIG_SECURE_FLASH_ENC_ENABLED",
    )
    enabled = set()
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.endswith("=y") and line.split("=", 1)[0] in watched:
            enabled.add(line.split("=", 1)[0])
    return {flag: flag in enabled for flag in watched}


def end_process_group(process: subprocess.Popen) -> None:
    """Bounded cleanup of timeout process and its children."""
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except ProcessLookupError:
        pass
    try:
        process.wait(timeout=3)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        process.wait(timeout=3)


def execute_step(
    label: str, argv: Sequence[str], timeout_s: int, *,
    cwd: Optional[Path] = None, env: Optional[Dict[str, str]] = None,
) -> Dict[str, Any]:
    """Only fixed argv from callers; raw output never emitted or saved."""
    start = time.monotonic()
    try:
        process = subprocess.Popen(
            list(argv), cwd=str(cwd or REPO), env=env,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True, close_fds=True,
        )
        try:
            code = process.wait(timeout=timeout_s)
            status = "PASS" if code == 0 else "FAIL"
        except subprocess.TimeoutExpired:
            end_process_group(process)
            code = None
            status = "TIMEOUT"
    except OSError:
        code = None
        status = "ERROR"
    return {
        "test": label,
        "status": status,
        "exit_code": code,
        "elapsed_seconds": round(time.monotonic() - start, 2),
    }


@contextmanager
def exclusive_report_lock() -> Iterator[None]:
    """OS lock avoids stale-lock permanent denial on crashes."""
    parent = REPORT_DIR.parent
    if parent.is_symlink() or REPORT_DIR.is_symlink():
        raise RuntimeError("Symlinked build/report directory refused")
    REPORT_DIR.mkdir(parents=True, exist_ok=True, mode=0o700)
    descriptor = os.open(
        str(REPORT_DIR / "runner.lock"), os.O_CREAT | os.O_RDWR, 0o600,
    )
    try:
        try:
            fcntl.flock(descriptor, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise RuntimeError("Another autopilot process holds the lock") from error
        yield
    finally:
        os.close(descriptor)


def write_report(report: Dict[str, Any]) -> Path:
    # No device MAC, serial number, Dahua IP, token, password or raw log.
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    name = f"report-{stamp}-{os.getpid()}.json"
    temp_name = ""
    try:
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", prefix=".report-", suffix=".tmp",
            dir=str(REPORT_DIR), delete=False,
        ) as handle:
            temp_name = handle.name
            os.fchmod(handle.fileno(), 0o600)
            json.dump(report, handle, indent=2, ensure_ascii=False, sort_keys=True)
            handle.write("\n")
            handle.flush()
            os.fsync(handle.fileno())
        destination = REPORT_DIR / name
        os.replace(temp_name, destination)
        return destination
    finally:
        if temp_name:
            try:
                os.unlink(temp_name)
            except FileNotFoundError:
                pass


def validate_args(args: argparse.Namespace) -> None:
    if args.mode == "inspect-esp":
        if not args.allow_serial_reset or not serial_port_valid(args.port or ""):
            raise ValueError(
                "inspect-esp needs existing --port /dev/cu.* or /dev/tty.* "
                "and explicit --allow-serial-reset"
            )
    elif args.port or args.allow_serial_reset:
        raise ValueError("Serial flags are only valid for --mode inspect-esp")
    if args.mode == "probe-dahua":
        if not (args.allow_network_probe and
                args.dahua_ip and lan_ipv4(args.dahua_ip) and
                1 <= args.dahua_port <= 65535):
            raise ValueError(
                "probe-dahua requires explicit RFC1918 --dahua-ip, "
                "--dahua-port and --allow-network-probe"
            )
    elif args.dahua_ip or args.allow_network_probe or args.dahua_port != 443:
        raise ValueError("Dahua flags are only valid for --mode probe-dahua")
    if args.quick and args.mode != "offline":
        raise ValueError("--quick is valid only for offline tests")
    if args.skip_build and args.mode != "offline":
        raise ValueError("--skip-build is valid only for offline tests")


def run_offline(args: argparse.Namespace, report: Dict[str, Any]) -> None:
    required = (
        "AGENTS.md", "PRD.md", "SECURITY_PRODUCTION_PLAN.md",
        "docs/S3_UNIFIED_MASTER_PROMPT.md",
        "firmware/esp32s3/main/main.c",
    )
    if not all((REPO / name).is_file() for name in required):
        report["results"].append({"test": "repository_preflight", "status": "ERROR"})
        return
    selected = TEST_RUNNERS
    if args.quick:
        selected = (
            "firmware/esp32s3/tests/host/run_provisioning_policy.sh",
            "firmware/esp32s3/tests/host/run_n2_checkpoint.sh",
            "firmware/esp32s3/tests/host/run_n1b_security_gate.sh",
        )
    for relative in selected:
        path = REPO / relative
        if not path.is_file():
            report["results"].append({"test": relative, "status": "ERROR"})
            continue
        report["results"].append(execute_step(
            relative, ["/bin/sh", str(path)], args.timeout,
        ))
    if not args.skip_build:
        export = IDF / "export.sh"
        if not export.is_file() or not (IDF_PYTHON_SHIM / "python3").is_file():
            report["results"].append({"test": "esp_idf_build", "status": "ERROR"})
        else:
            # The only shell script executed is the pinned local SDK export.
            shell_code = (
                'set -euo pipefail; . "$IDF_ROOT/export.sh" >/dev/null; '
                'cd "$S3_ROOT"; idf.py -DIDF_TARGET=esp32s3 reconfigure build size'
            )
            env = dict(os.environ, IDF_ROOT=str(IDF), S3_ROOT=str(S3))
            # Mac default /usr/bin/python3 is 3.9, while this pinned IDF
            # environment is installed for Python 3.11. Use the already
            # verified project-local SDK Python shim, never run install.sh.
            # The remote Mac automation environment has a minimal PATH
            # (/usr/bin:/bin...). CMake and Ninja are in /usr/local/bin.
            env["PATH"] = os.pathsep.join((
                str(IDF_PYTHON_SHIM), "/usr/local/bin", "/opt/homebrew/bin",
                env.get("PATH", ""),
            ))
            report["results"].append(execute_step(
                "esp_idf_build", ["/bin/bash", "-c", shell_code],
                args.build_timeout, env=env,
            ))
            image = S3 / "build" / "dahua_guard_s3_lab.bin"
            if report["results"][-1]["status"] == "PASS" and image.is_file():
                report["firmware_binary_bytes"] = image.stat().st_size
                report["firmware_binary_sha256"] = sha256_file(image)


def run_esp_inspection(args: argparse.Namespace, report: Dict[str, Any]) -> None:
    # Module was verified present in repo's Python 3.11 virtualenv.
    python = REPO / ".venv311" / "bin" / "python"
    if not python.is_file():
        report["results"].append({"test": "esptool_dependency", "status": "ERROR"})
        return
    for operation in ("chip-id", "get-security-info"):
        result = execute_step(
            "esp32s3_readonly_" + operation,
            [str(python), "-m", "esptool",
             "--chip", "esp32s3", "--port", args.port, operation],
            args.timeout,
        )
        report["results"].append(result)
        if result["status"] != "PASS":
            break


def run_dahua_probe(args: argparse.Namespace, report: Dict[str, Any]) -> None:
    # Exactly one TCP connect/close. No HTTP, RPC, auth or device mutations.
    start = time.monotonic()
    status = "ERROR"
    try:
        with socket.create_connection(
            (args.dahua_ip, args.dahua_port), timeout=3.0,
        ):
            status = "PASS"
    except OSError:
        status = "FAIL"
    report["results"].append({
        "test": "private_lan_tcp_reachability_ONLY_not_dahua_api",
        "status": status,
        "elapsed_seconds": round(time.monotonic() - start, 2),
    })


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Dahua Guard S3 verification. No Flash/eFuse/Dahua mutations.",
    )
    parser.add_argument(
        "--mode", choices=("offline", "inspect-esp", "probe-dahua"),
        default="offline",
    )
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--allow-dirty", action="store_true")
    parser.add_argument("--quick", action="store_true",
                        help="run N1A/N2A tests instead of full regression")
    parser.add_argument("--skip-build", action="store_true")
    parser.add_argument("--timeout", type=int, default=90)
    parser.add_argument("--build-timeout", type=int, default=240)
    parser.add_argument("--port", help="exact /dev/cu.* or /dev/tty.*")
    parser.add_argument("--allow-serial-reset", action="store_true")
    parser.add_argument("--dahua-ip", help="RFC1918 IPv4 literal, no DNS names")
    parser.add_argument("--dahua-port", type=int, default=443)
    parser.add_argument("--allow-network-probe", action="store_true")
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if not 1 <= args.timeout <= 600 or not 10 <= args.build_timeout <= 1200:
        parser.error("Timeouts outside safe limits")
    try:
        validate_args(args)
        branch = git_output("branch", "--show-current")
        commit = git_output("rev-parse", "--verify", "HEAD")
        dirty = bool(git_output("status", "--porcelain", "--untracked-files=normal"))
    except (ValueError, subprocess.SubprocessError, OSError) as error:
        # Do not print paths or network secrets contained in exceptions.
        print(f"BLOCKED: invalid arguments or repository ({type(error).__name__})")
        return 2
    if dirty and not args.allow_dirty:
        print("BLOCKED: Git has uncommitted files; use --allow-dirty only for lab work.")
        return 2

    if args.dry_run:
        print("DRY_RUN_PASS: no test, build, serial or network actions performed.")
        print(f"Mode: {args.mode}; planned host tests: "
              f"{2 if args.quick else len(TEST_RUNNERS) if args.mode == 'offline' else 0}")
        return 0

    report: Dict[str, Any] = {
        "schema_version": 1,
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "mode": args.mode,
        "git_branch": branch,
        "git_commit": commit,
        "git_dirty": dirty,
        "sdkconfig_flags_not_hardware_proof": sdkconfig_flags(),
        "all_n1_to_n7_stages": STAGES.copy(),
        "scope": "offline/test-only; optional non-mutating inspection/probe",
        "hardware_hil": "NOT_RUN" if args.mode == "offline" else "NOT_VERIFIED",
        "esp32s3_monitoring": "NOT_VERIFIED",
        "efuse_flash_write_or_dahua_mutation": "NEVER_PERFORMED_BY_THIS_SCRIPT",
        "results": [],
    }

    try:
        with exclusive_report_lock():
            if args.mode == "offline":
                run_offline(args, report)
            elif args.mode == "inspect-esp":
                run_esp_inspection(args, report)
            else:
                run_dahua_probe(args, report)
            results = report["results"]
            success = bool(results) and all(
                item["status"] == "PASS" for item in results
            )
            report["overall"] = "PASS" if success else "FAIL"
            filename = write_report(report)
    except (RuntimeError, OSError) as error:
        print(f"BLOCKED: local runner prerequisite ({type(error).__name__})")
        return 2

    for result in report["results"]:
        print(f"{result['status']:7} {result['test']}")
    print(f"AUTOPILOT_{report['overall']}: {len(report['results'])} checks; "
          "hardware security and N1-N7 release gates remain BLOCKED.")
    print(f"Report: {filename}")
    return 0 if report["overall"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
