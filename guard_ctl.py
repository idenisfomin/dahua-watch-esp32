#!/usr/bin/env python3
"""Local USB control for Dahua Guard C3. No network/web control port."""
import argparse
import time

import serial
from serial.tools import list_ports


def port_autodetect():
    for info in list_ports.comports():
        if info.vid == 0x303A and info.pid == 0x1001:
            return info.device
    raise SystemExit("ESP32-C3 not found by USB")


def main():
    p=argparse.ArgumentParser(description="Dahua Guard C3 USB controls")
    p.add_argument("command",choices=("status","scan","test","allow","deny","arm","disarm","help"))
    p.add_argument("username",nargs="?",help="Dahua account name for allow/deny")
    p.add_argument("--port",default=None)
    args=p.parse_args()
    if args.command in ("allow","deny"):
        if not args.username: p.error("Username required")
        if not args.username.replace("_","").replace("-","").replace(".","").isalnum():
            p.error("Only letters, digits, underscore, dot and hyphen supported")
        command=f"{args.command} {args.username}"
    else:
        if args.username:p.error("Unexpected username")
        command="arm DELETE-UNKNOWN" if args.command=="arm" else args.command
    with serial.Serial(args.port or port_autodetect(),115200,timeout=.35) as s:
        time.sleep(0.8)
        s.reset_input_buffer()
        s.write((command+"\n").encode())
        print(f"Command: {args.command}")
        window=30 if args.command=="scan" else 17 if args.command=="arm" else 7
        limit=time.monotonic()+window
        while time.monotonic()<limit:
            line=s.readline().decode("utf-8","replace").rstrip()
            if line:print(line)
            if args.command=="status" and line.startswith("Credentials never printed."):break
            if args.command in ("arm","disarm","allow","deny") and (
                "ARMED" in line or "CANNOT ARM" in line or "DISARMED" in line or
                "Allowed:" in line or "Disallowed:" in line or "Invalid account" in line
            ):break


if __name__=="__main__":
    main()
