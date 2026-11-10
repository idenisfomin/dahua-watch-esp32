#!/usr/bin/env python3
"""T202 host CLI oracle. All invocations are DRY RUN or intentionally lack TTY.

No credentials, DNS, sockets, Dahua endpoints, or network access are used.
"""
import subprocess
import sys
import unittest


class ReadOnlyProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert len(sys.argv) == 2, "expected compiled probe executable"
        cls.exe = sys.argv[1]

    def invoke(self, *args):
        return subprocess.run(
            [self.exe, *args], capture_output=True, text=True, check=False,
            timeout=5,
        )

    def test_dry_run_empty(self):
        r = self.invoke("--dry-run")
        self.assertEqual(r.returncode, 0)
        self.assertIn("DRY_RUN_NO_ENDPOINT", r.stdout)
        self.assertEqual(r.stderr, "")
        self.assertNotIn("password", r.stdout.lower())

    def test_valid_private_ipv4_ranges(self):
        for ip in (
            "10.0.0.0", "10.255.255.255", "10.17.1.5",
            "172.16.0.0", "172.31.255.255", "172.28.2.3",
            "192.168.0.0", "192.168.255.255",
        ):
            with self.subTest(ip=ip):
                r = self.invoke(
                    "--dry-run", "--host", "nvr.example", "--ip", ip,
                    "--port", "443", "--ca", "/tmp/cert.pem",
                )
                self.assertEqual(r.returncode, 0, (ip, r.stderr))
                self.assertIn("DRY_RUN_SYNTAX_OK", r.stdout)
                self.assertNotIn(ip, r.stdout)

    def test_reject_other_ip_classes_and_literal_overflows(self):
        for ip in (
            "127.0.0.1", "169.254.169.254", "0.0.0.0",
            "8.8.8.8", "172.15.255.255", "172.32.0.0",
            "192.167.1.1", "192.169.1.1", "224.0.0.1",
            "255.255.255.255", "::1", "2001:db8::1",
            "010.1.1.1", "192.168.1.1:443", "192.168.1.256",
            "192.168.1", " 192.168.1.2", "192.168.1.2/",
            "localhost", "", "10.0.0.1\n",
        ):
            with self.subTest(ip=ip):
                r = self.invoke(
                    "--dry-run", "--host", "nvr.example", "--ip", ip,
                    "--port", "443", "--ca", "/tmp/cert.pem",
                )
                self.assertEqual(r.returncode, 2, (ip, r.stdout))
                self.assertNotIn("DRY_RUN_SYNTAX_OK", r.stdout)

    def test_host_injection_and_invalid_dns_labels(self):
        for host in (
            "", ".", ".foo", "foo.", "foo..bar", "-bad.example",
            "bad-.example", "good.-bad", "bad-.good", "foo/bar",
            "https://nvr.local", "test@evil.com", "host:443",
            "name?x=1", "host#fragment", "my host", "evil\nHost",
            "bad\\host", "a"*64 + ".test", "a"*128,
            "nvr.example\x01", "рекордер.local",
        ):
            with self.subTest(host=host):
                r = self.invoke(
                    "--dry-run", "--host", host, "--ip", "192.168.1.2",
                    "--port", "443", "--ca", "/tmp/cert.pem",
                )
                self.assertEqual(r.returncode, 2, host)

    def test_port_bounds(self):
        for port in ("1", "80", "443", "8443", "65535"):
            with self.subTest(port=port):
                r = self.invoke(
                    "--dry-run", "--host", "nvr.example", "--ip", "10.3.4.5",
                    "--port", port, "--ca", "/tmp/cert.pem",
                )
                self.assertEqual(r.returncode, 0, port)
        for port in ("", "0", "-1", "65536", "70000", "1.0", "0x1bb", "443 ",
                     "999999999999999999999999", "abc"):
            with self.subTest(port=port):
                r = self.invoke(
                    "--dry-run", "--host", "nvr.example", "--ip", "10.3.4.5",
                    "--port", port, "--ca", "/tmp/cert.pem",
                )
                self.assertEqual(r.returncode, 2, port)

    def test_invalid_options_and_no_implicit_live_mode(self):
        bad = (
            (), ("--allow-live", "--dry-run"),
            ("--host", "nvr.example"),
            ("--dry-run", "--host", "nvr.example"),
            ("--dry-run", "--ip", "10.0.0.1"),
            ("--dry-run", "--ca", "/tmp/ca.pem"),
            ("--dry-run", "--port", "443"),
            ("--dry-run", "--dry-run"),
            ("--dry-run", "--unknown"),
            ("--dry-run", "--host", "nvr", "--host", "other"),
            ("--allow-live",),
        )
        for args in bad:
            with self.subTest(args=args):
                r = self.invoke(*args)
                self.assertEqual(r.returncode, 2, args)

    def test_allow_live_requires_interactive_tty_before_network(self):
        # Captured stdio ensures that stdin and stderr are not a terminal.
        r = self.invoke(
            "--allow-live", "--host", "nvr.example",
            "--ip", "192.168.1.2", "--port", "443", "--ca", "/dev/null",
        )
        self.assertEqual(r.returncode, 2)
        self.assertIn("interactive local terminal required", r.stderr)
        self.assertIn("no requests sent", r.stderr)
        self.assertEqual(r.stdout, "")

    def test_no_credentials_in_output(self):
        args = (
            "--dry-run", "--host", "nvr.example",
            "--ip", "192.168.1.2", "--port", "443", "--ca", "/tmp/ca.pem",
        )
        r = self.invoke(*args)
        self.assertEqual(r.returncode, 0)
        for forbidden in ("nvr.example", "192.168.1.2", "/tmp/ca.pem",
                          "realm", "session", "token", "password"):
            self.assertNotIn(forbidden, r.stdout.lower())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
