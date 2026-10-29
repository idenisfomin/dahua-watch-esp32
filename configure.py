#!/usr/bin/env python3
"""USB configurator for Dahua Watch C3. Secrets are only sent to attached ESP32."""
import argparse
import getpass
import json
import sys
import time
import urllib.request
from serial import Serial
from serial.tools import list_ports

def locate(port):
    if port:
        return port
    for p in list_ports.comports():
        if (p.vid, p.pid) == (0x303A, 0x1001):
            return p.device
    raise SystemExit("ESP32-C3 USB not found. Connect cable and retry.")

def exchange(dev, instruction):
    # Do not print commands; they might contain credentials.
    dev.write((instruction + "\n").encode("utf-8"))
    dev.flush()
    time.sleep(0.32)
    response = dev.read_all().decode("utf-8", "replace")
    for line in response.splitlines():
        if line.startswith("Saved ") or line.startswith("Unknown key"):
            print(line)

def show(dev):
    dev.reset_input_buffer()
    dev.write(b"status\n")
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        line = dev.readline().decode("utf-8", "replace").rstrip()
        if line:
            print(line)
            if line.startswith("Passwords and tokens"): break

def get_updates(token):
    url = f"https://api.telegram.org/bot{token}/getUpdates"
    # Secret URL is never printed; system CA verifies TLS.
    try:
        with urllib.request.urlopen(url, timeout=10) as r:
            response = json.load(r)
    except Exception as exc:
        print("Cannot retrieve Telegram chat IDs:", type(exc).__name__)
        return
    if not response.get("ok"):
        print("Telegram getUpdates was not successful")
        return
    chats = {}
    for item in response.get("result", []):
        msg = item.get("message") or item.get("channel_post") or {}
        chat = msg.get("chat")
        if chat and chat.get("id") is not None:
            chats[chat["id"]] = chat.get("title") or chat.get("username") or chat.get("first_name") or ""
    if chats:
        print("Chat IDs (select YOUR private chat):")
        for chat_id, title in chats.items():
            print(f"  {chat_id}  {title}")
    else:
        print("No chats found. Send /start to your bot and rerun setup.")

def setup(dev):
    print("Configuration is saved on ESP32 flash (NVS), not on this Mac.")
    print("Press Enter to skip a setting. Never share passwords or tokens in chat.")
    fields = [
        ("Wi-Fi SSID (at workplace)", "ssid", False, "2.4 GHz Wi-Fi required"),
        ("Wi-Fi password", "wifi", True, ""),
        ("Dahua LAN IP (default 192.168.0.202)", "host", False, ""),
        ("Dahua HTTP port (default 8088)", "port", False, ""),
        ("Dahua login (default admin)", "user", False, ""),
        ("Dahua password", "pass", True, ""),
        ("Telegram bot token from @BotFather", "tg_token", True, ""),
    ]
    bot_token = None
    for title, key, is_secret, note in fields:
        prompt = f"{title}{' — ' + note if note else ''}: "
        value = getpass.getpass(prompt) if is_secret else input(prompt)
        if not value.strip():
            continue
        if key == "tg_token": bot_token = value.strip()
        exchange(dev, f"set {key} {value.strip()}")
    if bot_token:
        yes = input("Find your Telegram chat ID using getUpdates? [y/N] ").strip().lower()
        if yes == "y":
            print("Make sure you sent /start to your bot.")
            get_updates(bot_token)
    chat_id = input("Your Telegram chat ID (or Enter to skip): ").strip()
    if chat_id: exchange(dev, "set tg_chat "+chat_id)
    print("Current board settings:")
    show(dev)
    print("At workplace: connect board to work 2.4 GHz Wi-Fi; test via 'python3 configure.py test'.")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=("status","setup","test","poll","help"))
    ap.add_argument("--port", default=None)
    args = ap.parse_args()
    port = locate(args.port)
    with Serial(port,115200,timeout=0.35,write_timeout=3) as dev:
        time.sleep(1.5)
        dev.reset_input_buffer()
        if args.action=="setup": setup(dev)
        elif args.action=="status": show(dev)
        else:
            dev.write((args.action+"\n").encode())
            deadline=time.monotonic()+ (45 if args.action=="poll" else 12)
            while time.monotonic()<deadline:
                line=dev.readline().decode("utf-8","replace").rstrip()
                if line: print(line)
if __name__=="__main__":
    main()
