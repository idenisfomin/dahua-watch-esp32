#!/usr/bin/env python3
"""Independent negative/control tests for s3_autopilot; no device/network."""
import importlib.util
import io
import json
import os
from pathlib import Path
import stat
import subprocess
import tempfile
import unittest
from contextlib import redirect_stdout
from unittest import mock

MODULE_PATH = Path(__file__).resolve().with_name("s3_autopilot.py")
SPEC = importlib.util.spec_from_file_location("s3_autopilot", MODULE_PATH)
assert SPEC is not None and SPEC.loader is not None
autopilot = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(autopilot)


class AutopilotUnitTests(unittest.TestCase):
    def parse(self, *args):
        return autopilot.build_parser().parse_args(list(args))

    def test_all_test_runners_exist_and_exact_allowlist(self):
        self.assertEqual(len(autopilot.TEST_RUNNERS), 32)
        self.assertEqual(len(set(autopilot.TEST_RUNNERS)), 32)
        self.assertIn("firmware/esp32s3/tests/host/run_tg_recovery.sh", autopilot.TEST_RUNNERS)
        self.assertIn("firmware/esp32s3/tests/host/run_t202_oracle.sh", autopilot.TEST_RUNNERS)
        self.assertIn("firmware/esp32s3/tests/host/run_t202_probe_mock_https.sh", autopilot.TEST_RUNNERS)
        for relative in autopilot.TEST_RUNNERS:
            self.assertTrue((autopilot.REPO / relative).is_file(), relative)
            self.assertNotIn("..", relative)
            self.assertTrue(relative.endswith(".sh"))

    def test_ip_restriction(self):
        for value in (
            "10.0.0.1", "10.255.255.255",
            "172.16.0.1", "172.31.255.254",
            "192.168.0.1", "192.168.255.255",
        ):
            self.assertTrue(autopilot.lan_ipv4(value), value)
        for value in (
            "127.0.0.1", "8.8.8.8", "0.0.0.0", "169.254.1.2",
            "172.15.0.1", "172.32.0.1", "100.64.0.1",
            "localhost", "api.telegram.org", "192.168.1.1:80",
            "192.168.1.1/24", "::1", "fc00::1", "",
        ):
            self.assertFalse(autopilot.lan_ipv4(value), value)

    def test_serial_check(self):
        for bad in (
            "", "COM5", "dev/cu.usb0", "/tmp/serial", "/dev/../tmp/key",
            "/dev/cu.bad\x00",
        ):
            self.assertFalse(autopilot.serial_port_valid(bad), bad)
        fake = os.stat_result((stat.S_IFCHR | 0o600,) + (0,) * 9)
        with mock.patch.object(autopilot.os, "stat", return_value=fake):
            self.assertTrue(autopilot.serial_port_valid("/dev/cu.usbtest"))
            self.assertTrue(autopilot.serial_port_valid("/dev/tty.usbtest"))
        with mock.patch.object(autopilot.os, "stat", side_effect=FileNotFoundError):
            self.assertFalse(autopilot.serial_port_valid("/dev/cu.missing"))

    def test_explicit_gate_required(self):
        for args in (
            self.parse("--mode", "inspect-esp"),
            self.parse("--mode", "inspect-esp", "--port", "/dev/cu.test"),
            self.parse("--mode", "inspect-esp", "--allow-serial-reset"),
            self.parse("--mode", "probe-dahua"),
            self.parse("--mode", "probe-dahua", "--dahua-ip", "10.0.0.1"),
            self.parse("--mode", "probe-dahua", "--dahua-ip", "8.8.8.8",
                       "--allow-network-probe"),
            self.parse("--mode", "offline", "--port", "/dev/cu.test"),
            self.parse("--mode", "offline", "--allow-serial-reset"),
            self.parse("--mode", "offline", "--dahua-ip", "10.0.0.1"),
            self.parse("--mode", "inspect-esp", "--quick"),
            self.parse("--mode", "probe-dahua", "--skip-build"),
        ):
            with self.assertRaises(ValueError):
                autopilot.validate_args(args)

    def test_optional_explicit_esp_gate_accepted_without_opening_port(self):
        args = self.parse("--mode", "inspect-esp", "--port",
                          "/dev/cu.usbtest", "--allow-serial-reset")
        with mock.patch.object(autopilot, "serial_port_valid", return_value=True):
            autopilot.validate_args(args)

    def test_optional_private_network_gate(self):
        args = self.parse("--mode", "probe-dahua", "--dahua-ip",
                          "192.168.9.8", "--dahua-port", "8088",
                          "--allow-network-probe")
        autopilot.validate_args(args)

    def test_probe_one_connection_no_rpc_and_no_target_in_report(self):
        args = self.parse("--mode", "probe-dahua", "--dahua-ip",
                          "10.11.12.13", "--dahua-port", "8088",
                          "--allow-network-probe")
        connection = mock.MagicMock()
        connection.__enter__.return_value = connection
        report = {"results": []}
        with mock.patch.object(autopilot.socket, "create_connection",
                               return_value=connection) as connected:
            autopilot.run_dahua_probe(args, report)
        connected.assert_called_once_with(("10.11.12.13", 8088), timeout=3.0)
        self.assertEqual(report["results"][0]["status"], "PASS")
        self.assertNotIn("10.11.12.13", json.dumps(report))
        self.assertNotIn("8088", json.dumps(report))

    def test_probe_failure_is_fail_closed(self):
        args = self.parse("--mode", "probe-dahua", "--dahua-ip",
                          "172.16.1.1", "--allow-network-probe")
        report = {"results": []}
        with mock.patch.object(autopilot.socket, "create_connection",
                               side_effect=ConnectionRefusedError):
            autopilot.run_dahua_probe(args, report)
        self.assertEqual(report["results"][0]["status"], "FAIL")

    def test_esp_inspection_readonly_only(self):
        args = self.parse("--mode", "inspect-esp", "--port",
                          "/dev/cu.usbtest", "--allow-serial-reset")
        steps = []
        def fake_step(label, argv, timeout_s, **_kwargs):
            steps.append((label, list(argv)))
            return {"test": label, "status": "PASS", "exit_code": 0}
        with mock.patch.object(autopilot, "execute_step", side_effect=fake_step), \
             mock.patch.object(Path, "is_file", return_value=True):
            report = {"results": []}
            autopilot.run_esp_inspection(args, report)
        self.assertEqual([step[1][-1] for step in steps],
                         ["chip-id", "get-security-info"])
        for _, argv in steps:
            self.assertEqual(argv[1:5], ["-m", "esptool", "--chip", "esp32s3"])
            self.assertNotIn("write-flash", argv)
            self.assertNotIn("burn-efuse", argv)
        self.assertEqual(len(report["results"]), 2)

    def test_esp_inspection_aborts_on_failure(self):
        args = self.parse("--mode", "inspect-esp", "--port",
                          "/dev/cu.usbtest", "--allow-serial-reset")
        with mock.patch.object(
            autopilot, "execute_step", return_value={
                "test": "chip-id", "status": "FAIL", "exit_code": 1,
            }) as run, mock.patch.object(Path, "is_file", return_value=True):
            report = {"results": []}
            autopilot.run_esp_inspection(args, report)
        self.assertEqual(run.call_count, 1)

    def test_dry_run_never_touches_test_build_serial_or_network(self):
        with mock.patch.object(autopilot, "git_output", side_effect=[
            "lab/test", "abc123", "",
        ]), mock.patch.object(
            autopilot, "execute_step", side_effect=AssertionError("test command")
        ), mock.patch.object(
            autopilot, "run_esp_inspection", side_effect=AssertionError("serial")
        ), mock.patch.object(
            autopilot, "run_dahua_probe", side_effect=AssertionError("network")
        ), mock.patch.object(
            autopilot, "write_report", side_effect=AssertionError("report")
        ):
            output = io.StringIO()
            with redirect_stdout(output):
                self.assertEqual(autopilot.main(["--dry-run"]), 0)
            self.assertIn("DRY_RUN_PASS", output.getvalue())

    def test_git_dirty_blocks_unsafe_implicit_continuation(self):
        with mock.patch.object(autopilot, "git_output", side_effect=[
            "lab/test", "abc123", " M firmware/main.c",
        ]), mock.patch.object(
            autopilot, "execute_step", side_effect=AssertionError("should not run")
        ):
            with redirect_stdout(io.StringIO()):
                self.assertEqual(autopilot.main(["--quick"]), 2)

    def test_nonzero_command_fails(self):
        result = autopilot.execute_step(
            "synthetic_nonzero", ["/bin/sh", "-c", "exit 12"], 4,
        )
        self.assertEqual(result["status"], "FAIL")
        self.assertEqual(result["exit_code"], 12)

    def test_timeout_cleans_up_child_group(self):
        with mock.patch.object(autopilot, "end_process_group") as cleanup:
            process = mock.MagicMock()
            process.wait.side_effect = subprocess.TimeoutExpired(
                cmd="dummy", timeout=1)
            with mock.patch.object(autopilot.subprocess, "Popen",
                                   return_value=process):
                result = autopilot.execute_step(
                    "synthetic_timeout", ["/bin/sh", "-c", "sleep 10"], 1,
                )
        self.assertEqual(result["status"], "TIMEOUT")
        cleanup.assert_called_once_with(process)

    def test_write_report_mode_and_content(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.object(autopilot, "REPORT_DIR", Path(folder)):
                with autopilot.exclusive_report_lock():
                    path = autopilot.write_report({
                        "schema_version": 1,
                        "mode": "offline",
                        "results": [{"test": "synthetic", "status": "PASS"}],
                    })
                    self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600)
                    self.assertEqual(json.loads(path.read_text())["mode"],
                                     "offline")

    def test_second_concurrent_process_is_blocked(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.object(autopilot, "REPORT_DIR", Path(folder)):
                with autopilot.exclusive_report_lock():
                    with self.assertRaises(RuntimeError):
                        with autopilot.exclusive_report_lock():
                            pass

    def test_build_environment_has_pinned_python_cmake_ninja(self):
        args = self.parse("--quick")
        captured = []
        def fake_step(label, argv, timeout_s, **kwargs):
            captured.append((label, list(argv), kwargs))
            return {"test": label, "status": "PASS", "exit_code": 0}
        with mock.patch.object(autopilot, "execute_step", side_effect=fake_step), \
             mock.patch.object(autopilot, "sha256_file", return_value="synthetic"), \
             mock.patch.object(Path, "is_file", return_value=True):
            report = {"results": []}
            autopilot.run_offline(args, report)
        self.assertEqual(len(captured), 4)  # N1A + N2A + N1B0 + build
        self.assertEqual(
            [entry[0] for entry in captured[:-1]],
            ["firmware/esp32s3/tests/host/run_provisioning_policy.sh",
             "firmware/esp32s3/tests/host/run_n2_checkpoint.sh",
             "firmware/esp32s3/tests/host/run_n1b_security_gate.sh"])
        label, argv, kwargs = captured[-1]
        self.assertEqual(label, "esp_idf_build")
        self.assertEqual(argv[:2], ["/bin/bash", "-c"])
        self.assertIn("reconfigure build size", argv[-1])
        self.assertNotIn("idf.py flash", argv[-1])
        env_path = kwargs["env"]["PATH"].split(os.pathsep)
        self.assertEqual(env_path[0], str(autopilot.IDF_PYTHON_SHIM))
        self.assertIn("/usr/local/bin", env_path)
        self.assertIn("/opt/homebrew/bin", env_path)

    def test_stage_names_never_claim_release_or_hil(self):
        self.assertEqual(set(autopilot.STAGES), {
            "N1", "N2", "N3", "N4", "N5", "N6", "N7",
        })
        for label in autopilot.STAGES.values():
            self.assertNotIn("PASS", label)
        flags = autopilot.sdkconfig_flags()
        self.assertEqual(set(flags), {
            "CONFIG_NVS_ENCRYPTION", "CONFIG_SECURE_BOOT",
            "CONFIG_SECURE_FLASH_ENC_ENABLED",
        })
        self.assertTrue(all(isinstance(value, bool) for value in flags.values()))

    def test_no_hidden_mutations_in_runner_commands(self):
        source = MODULE_PATH.read_text()
        for forbidden in (
            '"write-flash"', '"erase-flash"', '"burn-efuse"',
            '"deleteUser"', '"addUser"', "sendMessage(",
        ):
            self.assertNotIn(forbidden, source)
        self.assertNotIn("subprocess.run([\"sudo\"", source)


if __name__ == "__main__":
    unittest.main(verbosity=2)
