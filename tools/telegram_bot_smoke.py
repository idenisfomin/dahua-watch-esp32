#!/usr/bin/env python3
"""One-time Telegram test on the owner's Mac. NO token/credentials persistence.

Runs only in a local interactive Terminal. No ESP32, Dahua or flash operations.
Never accept a token as a command-line argument or environment variable.
"""
import getpass
import json
import re
import ssl
import sys
import urllib.error
import urllib.request

HOST = "https://api.telegram.org"
DEFAULT_USERNAME = "DahuaGuardS3Test_bot"
TOKEN_PATTERN = re.compile(r"[0-9]{1,20}:[A-Za-z0-9_-]{20,128}\Z")
TEST_MESSAGE = "Dahua Guard S3: test message from Mac (ESP32-S3 is not connected)."


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def request_bot(token, method, payload=None):
    """Returns a parsed JSON object. All failures are intentionally redacted."""
    url = HOST + "/bot" + token + "/" + method
    data = None if payload is None else json.dumps(
        payload, ensure_ascii=True, separators=(",", ":")
    ).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        headers={"Content-Type": "application/json"} if data is not None else {},
        method="POST" if data is not None else "GET",
    )
    opener = urllib.request.build_opener(
        urllib.request.HTTPSHandler(context=ssl.create_default_context()),
        NoRedirect(),
    )
    try:
        with opener.open(req, timeout=10) as resp:
            if resp.status != 200:
                print("Telegram API returned a non-200 HTTP status.", file=sys.stderr)
                return None
            raw = resp.read(8193)
            if len(raw) > 8192:
                print("Telegram API reply too large.", file=sys.stderr)
                return None
            value = json.loads(raw.decode("utf-8"))
            return value if isinstance(value, dict) else None
    except urllib.error.HTTPError as exc:
        # Do not print exc/URL: Bot API tokens are embedded in request paths.
        print("Telegram API HTTP error: {}.".format(exc.code), file=sys.stderr)
    except (urllib.error.URLError, TimeoutError, OSError, ValueError,
            UnicodeError, json.JSONDecodeError):
        print("Telegram API request failed; details withheld to protect token.",
              file=sys.stderr)
    return None


def private_start_chats(updates):
    ids = set()
    if not isinstance(updates, list):
        return ids
    for update in updates:
        if not isinstance(update, dict):
            continue
        message = update.get("message")
        if not isinstance(message, dict):
            continue
        chat = message.get("chat")
        text = message.get("text")
        if not isinstance(chat, dict) or chat.get("type") != "private":
            continue
        chat_id = chat.get("id")
        if (type(chat_id) is int and chat_id != 0 and
                isinstance(text, str) and
                (text == "/start" or text.startswith("/start "))):
            ids.add(chat_id)
    return ids


def main():
    if not sys.stdin.isatty():
        print("Run this file directly in an interactive Terminal on your Mac.")
        return 2

    print("Dahua Guard S3 — one-time Telegram smoke test")
    print("The token will not be displayed, saved to files, Keychain or Git.")
    print("This does NOT configure or flash the ESP32-S3.")
    username = input("Bot @username [{}]: ".format(DEFAULT_USERNAME)).strip()
    if not username:
        username = DEFAULT_USERNAME
    username = username.lstrip("@")
    if not re.fullmatch(r"[A-Za-z0-9_]{5,32}", username):
        print("Invalid bot username.")
        return 2

    token = getpass.getpass("Token from @BotFather (hidden input): ").strip()
    if not TOKEN_PATTERN.fullmatch(token):
        print("Token format is invalid (token not sent).")
        return 2

    me = request_bot(token, "getMe")
    if not me or me.get("ok") is not True:
        print("Token verification failed.")
        return 1
    bot = me.get("result")
    if (not isinstance(bot, dict) or bot.get("is_bot") is not True
            or not isinstance(bot.get("username"), str)
            or bot["username"].lower() != username.lower()):
        print("Token belongs to a different bot; no message sent.")
        return 1
    print("Token accepted for the specified bot by Telegram getMe.")

    print("Send /start to @{} in Telegram before continuing.".format(username))
    answer = input("Have you done this? [y/N]: ").strip().lower()
    if answer != "y":
        print("No test message sent.")
        return 0

    info = request_bot(token, "getWebhookInfo")
    if info and info.get("ok") is True:
        details = info.get("result")
        if isinstance(details, dict) and details.get("url"):
            print("A webhook is configured. This test will not change it.")
            print("Use a dedicated new test bot with no webhook.")
            return 1

    updates = request_bot(token, "getUpdates", {"limit": 100, "timeout": 0})
    if not updates or updates.get("ok") is not True:
        print("Could not retrieve private /start chat. No message sent.")
        return 1
    choices = private_start_chats(updates.get("result"))
    if not choices:
        print("No private /start event found. Send /start, then rerun.")
        return 1

    # Never guess recipient when more than one private /start exists.
    if len(choices) == 1:
        chat_id = next(iter(choices))
    else:
        print("More than one /start chat found. Choose the exact chat locally.")
        typed = input("Your numeric private chat ID: ").strip()
        if not re.fullmatch(r"-?[0-9]{1,20}", typed):
            return 1
        chat_id = int(typed)
        if chat_id not in choices:
            print("That chat is not among private /start events. No send.")
            return 1

    print("Destination: private chat ID {}.".format(chat_id))
    answer = input("Send ONE test message to this chat? [y/N]: ").strip().lower()
    if answer != "y":
        print("No test message sent.")
        return 0

    result = request_bot(token, "sendMessage", {
        "chat_id": chat_id,
        "text": TEST_MESSAGE,
    })
    msg = result.get("result") if isinstance(result, dict) else None
    msg_chat = msg.get("chat") if isinstance(msg, dict) else None
    if (isinstance(result, dict) and result.get("ok") is True
            and isinstance(msg, dict)
            and type(msg.get("message_id")) is int and msg["message_id"] > 0
            and isinstance(msg_chat, dict)
            and msg_chat.get("id") == chat_id):
        print("PASS: Telegram Bot API accepted one test message.")
        print("Check Telegram on your phone to confirm you received it.")
        return 0

    print("FAIL: No verified Bot API delivery acknowledgement.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
