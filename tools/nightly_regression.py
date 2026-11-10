#!/usr/bin/env python3
"""Read-only-to-devices 150-minute general regression runner for Dahua Guard.

This is a HOST test scheduler only. It never flashes/reboots hardware,
reads device serial ports, accesses Dahua/Telegram or changes source.
It records failures as failures and never retries a failed command
to manufacture a successful result.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import time
from dataclasses import dataclass

ROOT = Path(__file__).resolve().parent.parent
BASE = ROOT / "build" / "nightly"
CYCLE_SECONDS = 15 * 60
DURATION_DEFAULT_MINUTES = 150
SAFETY_CONFIG = ROOT / "experiments" / "np09" / "idf" / "sdkconfig"
SAFE_AUTORUN_LINE = "# CONFIG_NP09_HIL_AUTORUN is not set"


@dataclass(frozen=True)
class Job:
    key: str
    argv: tuple[str, ...]
    max_seconds: int


def general_jobs() -> tuple[Job, ...]:
    """Only checked-in local test scripts: no open-ended shell input."""
    cases = tuple(
        Job(f"NP{index:02d}", ("/bin/sh", f"experiments/np{index:02d}/tests/run.sh"), 300)
        for index in range(1, 10)
    )
    return cases + (
        Job(
            "TGCM",
            (sys.executable, "-m", "unittest", "discover",
             "-s", "tools", "-p", "test_tgcm*.py", "-q"),
            120,
        ),
    )


def autopilot_job() -> Job:
    return Job(
        "S3_AUTOPILOT",
        (sys.executable, "tools/s3_autopilot.py", "--skip-build"),
        900,
    )


def idf_job(name: str, subdir: str) -> Job:
    # Exact constant command. No flash/monitor/espefuse command exists here.
    sdk_command = (
        'export PATH="$HOME/esp/.idf-python311-bin:$PATH"; '
        '. "$HOME/esp/esp-idf-v5.5.6/export.sh" >/dev/null 2>&1 && '
        f'cd "{subdir}" && '
        'idf.py -DIDF_TARGET=esp32s3 reconfigure build size'
    )
    return Job(name, ("/bin/zsh", "-c", sdk_command), 1100)


def build_jobs() -> tuple[Job, ...]:
    return (
        idf_job("NP09_IDF_COMPILE_ONLY", "experiments/np09/idf"),
        idf_job("S3_DIAGNOSTIC_BUILD", "firmware/esp32s3"),
    )


def stamp() -> str:
    return dt.datetime.now().astimezone().isoformat(timespec="seconds")


def git(*args: str) -> str:
    result = subprocess.run(
        ("git", *args), cwd=ROOT, text=True, capture_output=True,
        timeout=20, check=True,
    )
    return result.stdout.strip()


def assert_clean_pinned(expected_head: str) -> None:
    if git("rev-parse", "HEAD") != expected_head:
        raise RuntimeError("Git HEAD changed during unattended tests")
    status = git("status", "--porcelain")
    if status:
        raise RuntimeError("Git worktree became dirty: stop; do not ignore Git guard")
    if not SAFETY_CONFIG.exists():
        raise RuntimeError("NP09 sdkconfig missing; no verified inert default")
    if SAFE_AUTORUN_LINE not in SAFETY_CONFIG.read_text(encoding="utf-8"):
        raise RuntimeError("NP09 HIL autorun is not proven disabled")
    if git("branch", "--show-current") != "lab/np09-hil-preflight-20261106":
        raise RuntimeError("unexpected Git branch: unattended run refused")


def validate_plan() -> None:
    jobs = (*general_jobs(), autopilot_job(), *build_jobs())
    keys = [job.key for job in jobs]
    if len(keys) != len(set(keys)):
        raise ValueError("duplicate test jobs")
    for job in jobs:
        if not job.argv or not (0 < job.max_seconds <= 1200):
            raise ValueError("unbounded or empty job")
        command = " ".join(job.argv).lower()
        for forbidden in ("erase-flash", "erase_flash", "espefuse", "idf.py flash",
                          "idf.py monitor", "write_flash", "esptool.py", "esp_ota"):
            if forbidden in command:
                raise ValueError(f"forbidden hardware operation in {job.key}")
    if not all((ROOT / f"experiments/np{i:02d}/tests/run.sh").is_file()
               for i in range(1, 10)):
        raise ValueError("one or more required NP01..NP09 test suites missing")


def atomic_json(path: Path, obj: dict) -> None:
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n",
                         encoding="utf-8")
    os.replace(temporary, path)


class Nightly:
    def __init__(self, minutes: int, expected_head: str):
        self.duration = minutes * 60
        self.start_mono = time.monotonic()
        self.deadline = self.start_mono + self.duration
        self.head = expected_head
        self.stop_requested = False
        self.failed = 0
        self.passed = 0
        self.timed_out = 0
        self.cycles = 0
        self.started_at = stamp()
        self.run_id = dt.datetime.now().strftime("%Y%m%dT%H%M%S") + f"-{os.getpid()}"
        self.path = BASE / self.run_id
        self.path.mkdir(parents=True, exist_ok=False)
        self.records: list[dict] = []
        self.state = "RUNNING"
        self.caffeinate = None

    def elapsed(self) -> float:
        return time.monotonic() - self.start_mono

    def remaining(self) -> float:
        return max(0.0, self.deadline - time.monotonic())

    def snapshot(self) -> dict:
        return {
            "status": self.state,
            "run_id": self.run_id,
            "pid": os.getpid(),
            "git_head": self.head,
            "branch": "lab/np09-hil-preflight-20261106",
            "started_at": self.started_at,
            "last_updated": stamp(),
            "elapsed_seconds": int(self.elapsed()),
            "duration_seconds": self.duration,
            "remaining_seconds": int(self.remaining()),
            "cycles": self.cycles,
            "passed": self.passed,
            "failed": self.failed,
            "timeouts": self.timed_out,
            "hil": "NOT_RUN",
            "hardware_modified": False,
            "records": self.records,
        }

    def persist(self) -> None:
        atomic_json(self.path / "status.json", self.snapshot())
        atomic_json(BASE / "latest.json", {
            "run_id": self.run_id, "status": self.state,
            "status_file": str(self.path / "status.json"),
            "pid": os.getpid(), "last_updated": stamp(),
        })

    def say(self, message: str) -> None:
        print(f"{stamp()} {message}", flush=True)

    def interrupted(self, signum: int, _frame) -> None:
        self.stop_requested = True
        self.say(f"STOP_REQUESTED signal={signum}")

    def start_sleep_guard(self) -> None:
        path = shutil.which("caffeinate")
        if path:
            # No display wake; just prevent idle sleep while the runner exists.
            self.caffeinate = subprocess.Popen(
                (path, "-i", "-w", str(os.getpid())),
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )

    def stop(self) -> bool:
        return self.stop_requested or (self.path / "STOP").exists()

    def run_job(self, job: Job, cycle: int) -> None:
        if self.remaining() < 30 or self.stop():
            return
        assert_clean_pinned(self.head)
        timeout = max(1, min(job.max_seconds, int(self.remaining()) - 8))
        log_file = self.path / f"cycle-{cycle:02d}-{job.key}.log"
        self.say(f"BEGIN cycle={cycle} job={job.key} timeout={timeout}s")
        t0 = time.monotonic()
        timed_out = False
        rc = None
        with log_file.open("w", encoding="utf-8") as output:
            output.write(f"# host-only {job.key}; run={self.run_id}; git={self.head}\n")
            output.flush()
            proc = subprocess.Popen(
                job.argv, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT,
                start_new_session=True,
            )
            try:
                rc = proc.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                timed_out = True
                # Kill the entire test's process group, including child Ninja/
                # compiler workers, rather than leaving parallel builds alive.
                import os as _os
                try:
                    _os.killpg(proc.pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
                try:
                    proc.wait(timeout=6)
                except subprocess.TimeoutExpired:
                    try:
                        _os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    proc.wait(timeout=8)
        elapsed = round(time.monotonic() - t0, 2)
        status = "TIMEOUT" if timed_out else ("PASS" if rc == 0 else "FAIL")
        self.records.append({
            "cycle": cycle, "job": job.key, "status": status,
            "exit_code": rc, "duration_sec": elapsed,
            "log": str(log_file.relative_to(ROOT)),
        })
        self.passed += int(status == "PASS")
        self.failed += int(status != "PASS")
        self.timed_out += int(timed_out)
        self.say(f"END cycle={cycle} job={job.key} status={status} elapsed={elapsed}s")
        self.persist()

    def main(self) -> int:
        self.persist()
        self.start_sleep_guard()
        self.say(f"START run={self.run_id} head={self.head} duration=150min")
        cycle = 0
        try:
            while self.remaining() > 35 and not self.stop():
                target = self.start_mono + cycle * CYCLE_SECONDS
                while time.monotonic() < target and self.remaining() > 35:
                    if self.stop():
                        break
                    time.sleep(min(5.0, target - time.monotonic()))
                if self.stop() or self.remaining() < 35:
                    break
                self.say(f"CYCLE_START number={cycle}")
                assert_clean_pinned(self.head)
                for job in general_jobs():
                    if self.stop() or self.remaining() <= 35:
                        break
                    self.run_job(job, cycle)
                # S3 Autopilot is intentionally not run while Git is dirty and
                # does not build firmware; the diagnostic build is separate.
                if cycle % 3 == 0 and not self.stop():
                    self.run_job(autopilot_job(), cycle)
                if cycle % 4 == 0 and not self.stop():
                    for job in build_jobs():
                        self.run_job(job, cycle)
                self.cycles += 1
                self.persist()
                cycle += 1

            self.state = ("STOPPED" if self.stop()
                          else ("FAIL" if self.failed else "PASS"))
            self.say(f"FINISHED status={self.state} cycles={self.cycles}"
                     f" pass={self.passed} fail={self.failed}")
        except Exception as exc:
            self.failed += 1
            self.state = "ERROR"
            self.say(f"ABORTED {type(exc).__name__}: {exc}")
        finally:
            self.persist()
            summary = [
                f"run={self.run_id}",
                f"status={self.state}",
                f"head={self.head}",
                f"start={self.started_at}",
                f"end={stamp()}",
                f"duration_seconds={int(self.elapsed())}",
                f"cycles={self.cycles}",
                f"passed={self.passed}",
                f"failed={self.failed}",
                f"timed_out={self.timed_out}",
                "HIL=NOT_RUN",
                "FLASH=NOT_RUN",
                "PRODUCTION=BLOCKED",
            ]
            (self.path / "SUMMARY.txt").write_text("\n".join(summary) + "\n",
                                                   encoding="utf-8")
        return 0 if self.state == "PASS" else 1


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--duration-min", type=int, default=DURATION_DEFAULT_MINUTES)
    parser.add_argument("--expect-head", type=str, default=None)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)

    if not 120 <= args.duration_min <= 180:
        parser.error("duration must be between 120 and 180 minutes")
    validate_plan()
    if args.dry_run:
        print("HOST_ONLY_NIGHT_PLAN")
        print(f"duration_minutes={args.duration_min}; interval_seconds={CYCLE_SECONDS}")
        for job in (*general_jobs(), autopilot_job(), *build_jobs()):
            print(f"job={job.key} timeout_seconds={job.max_seconds}")
        print("NO_FLASH NO_ESPEFUSE NO_DAHUA NO_TELEGRAM")
        return 0

    os.umask(0o077)
    if args.expect_head is None:
        parser.error("--expect-head is required to pin Git revision")
    assert_clean_pinned(args.expect_head)
    BASE.mkdir(parents=True, exist_ok=True)
    instance = Nightly(args.duration_min, args.expect_head)
    signal.signal(signal.SIGINT, instance.interrupted)
    signal.signal(signal.SIGTERM, instance.interrupted)
    return instance.main()


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
