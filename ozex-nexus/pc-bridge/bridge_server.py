#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
OZEX NEXUS - PC Bridge Server
Runs with Python stdlib only. pyautogui is optional (for type_text).

Usage:
    python bridge_server.py

Prints the LAN URL that you must paste into firmware/secrets.h
as PC_BRIDGE_URL_VALUE.
"""

import json
import subprocess
import webbrowser
import platform
import socket
import threading
import re
from http.server import BaseHTTPRequestHandler, HTTPServer

# optional
try:
    import pyautogui
    HAS_PYAUTOGUI = True
except ImportError:
    HAS_PYAUTOGUI = False

# ============================================================
# State
# ============================================================
notifications = []
notif_lock = threading.Lock()

APP_MAP = {
    "chrome": "chrome", "google chrome": "chrome", "كروم": "chrome", "جوجل كروم": "chrome",
    "firefox": "firefox", "فايرفوكس": "firefox",
    "edge": "msedge", "ايدج": "msedge", "مايكروسوفت ايدج": "msedge",
    "opera": "opera", "اوبرا": "opera",
    "brave": "brave", "برايف": "brave",
    "notepad": "notepad", "المفكرة": "notepad", "مفكرة": "notepad",
    "calculator": "calc", "calc": "calc", "الحاسبة": "calc", "حاسبة": "calc",
    "explorer": "explorer", "الملفات": "explorer", "مستكشف": "explorer",
    "cmd": "cmd", "موجه الاوامر": "cmd",
    "powershell": "powershell", "باور شل": "powershell",
    "terminal": "wt", "طرفية": "wt",
    "paint": "mspaint", "الرسام": "mspaint", "رسام": "mspaint",
    "vscode": "code", "vs code": "code", "كود": "code",
    "spotify": "spotify", "سبوتيفاي": "spotify",
    "discord": "discord", "ديسكورد": "discord",
    "telegram": "telegram", "تليجرام": "telegram",
    "whatsapp": "whatsapp", "واتساب": "whatsapp",
    "word": "winword", "وورد": "winword",
    "excel": "excel", "اكسل": "excel",
    "powerpoint": "powerpnt", "بوربوينت": "powerpnt",
    "outlook": "outlook", "اوتلوك": "outlook",
}


# ============================================================
# Helpers
# ============================================================
def get_local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


def push_notification(msg):
    with notif_lock:
        notifications.append(str(msg))
        if len(notifications) > 50:
            notifications.pop(0)


def pop_notification():
    with notif_lock:
        if notifications:
            return notifications.pop(0)
    return ""


# ============================================================
# Actions
# ============================================================
def launch_app(name):
    try:
        system = platform.system()
        if system == "Windows":
            subprocess.Popen(f'start "" "{name}"', shell=True,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return f"OK: launched {name}"
        elif system == "Darwin":
            subprocess.Popen(["open", "-a", name])
            return f"OK: opened {name}"
        else:
            subprocess.Popen([name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return f"OK: launched {name}"
    except Exception as e:
        return f"ERROR: {e}"


def media_control(value):
    v = value.lower()
    try:
        if platform.system() == "Windows":
            ps = None
            if any(k in v for k in ("play", "pause", "تشغيل")):
                ps = "$o=New-Object -ComObject WScript.Shell;$o.SendKeys([char]179)"
            elif any(k in v for k in ("next", "تالي")):
                ps = "$o=New-Object -ComObject WScript.Shell;$o.SendKeys([char]176)"
            elif any(k in v for k in ("prev", "سابق")):
                ps = "$o=New-Object -ComObject WScript.Shell;$o.SendKeys([char]177)"
            elif any(k in v for k in ("mute", "صامت")):
                ps = "$o=New-Object -ComObject WScript.Shell;$o.SendKeys([char]173)"
            elif any(k in v for k in ("vol", "صوت", "volume")):
                m = re.search(r"(\d+)", v)
                level = int(m.group(1)) if m else 50
                n = max(1, level // 2)
                ps = (f"$o=New-Object -ComObject WScript.Shell;"
                      f"1..{n}|%{{$o.SendKeys([char]175)}}")
            if ps:
                subprocess.Popen(["powershell", "-NoProfile", "-Command", ps],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                return f"OK: media {value}"
        return f"media: {value}"
    except Exception as e:
        return f"ERROR: media {e}"


def type_text(text):
    try:
        if HAS_PYAUTOGUI:
            pyautogui.write(text, interval=0.01)
            return "OK: typed"
        if platform.system() == "Windows":
            safe = text.replace('"', '""')
            subprocess.run(["powershell", "-NoProfile", "-Command",
                            f'Set-Clipboard -Value "{safe}"'],
                           check=False, stdout=subprocess.DEVNULL)
            ps = ("Add-Type -AssemblyName System.Windows.Forms;"
                  "Start-Sleep -Milliseconds 200;"
                  "[System.Windows.Forms.SendKeys]::SendWait('^v')")
            subprocess.Popen(["powershell", "-NoProfile", "-Command", ps],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return "OK: typed (clipboard)"
        return "ERROR: pyautogui not installed"
    except Exception as e:
        return f"ERROR: {e}"


def lock_pc():
    try:
        if platform.system() == "Windows":
            import ctypes
            ctypes.windll.user32.LockWorkStation()
            return "OK: locked"
        return "ERROR: not supported"
    except Exception as e:
        return f"ERROR: {e}"


def shutdown_pc(restart=False):
    try:
        if platform.system() == "Windows":
            args = ["shutdown", "/r" if restart else "/s", "/t", "10"]
            subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return f"OK: {'restart' if restart else 'shutdown'} in 10s"
        return "ERROR: not supported"
    except Exception as e:
        return f"ERROR: {e}"


def do_action(action, value):
    a = (action or "").strip().lower()
    v = (value or "").strip()
    try:
        if a == "open_url":
            if v.lower() in APP_MAP:
                return launch_app(APP_MAP[v.lower()])
            if not (v.startswith("http://") or v.startswith("https://")):
                v = "https://" + v
            webbrowser.open(v)
            return f"OK: opened {v}"
        if a == "search_web":
            q = v.replace(" ", "+")
            webbrowser.open(f"https://www.google.com/search?q={q}")
            return f"OK: searched {v}"
        if a == "run_command":
            if v.lower() in APP_MAP:
                return launch_app(APP_MAP[v.lower()])
            return launch_app(v)
        if a == "media":
            return media_control(v)
        if a == "type_text":
            return type_text(v)
        if a == "lock":
            return lock_pc()
        if a == "shutdown":
            return shutdown_pc(False)
        if a == "restart":
            return shutdown_pc(True)
        return f"unknown action: {a}"
    except Exception as e:
        return f"ERROR: {e}"


# ============================================================
# HTTP Handler
# ============================================================
class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass  # keep console clean

    def _send_json(self, code, obj):
        body = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/notification":
            self._send_json(200, {"message": pop_notification()})
        elif self.path in ("/", "/health"):
            self._send_json(200, {"status": "ok", "service": "OZEX PC Bridge"})
        else:
            self._send_json(404, {"error": "not found"})

    def do_POST(self):
        if self.path == "/execute":
            length = int(self.headers.get("Content-Length", 0))
            raw = self.rfile.read(length) if length else b"{}"
            try:
                data = json.loads(raw.decode("utf-8"))
            except Exception:
                self._send_json(400, {"result": "bad json"})
                return
            result = do_action(data.get("action", ""), data.get("value", ""))
            self._send_json(200, {"result": result})
        elif self.path == "/notify":
            length = int(self.headers.get("Content-Length", 0))
            raw = self.rfile.read(length) if length else b"{}"
            try:
                data = json.loads(raw.decode("utf-8"))
                push_notification(data.get("message", ""))
                self._send_json(200, {"status": "ok"})
            except Exception:
                self._send_json(400, {"status": "bad json"})
        else:
            self._send_json(404, {"error": "not found"})


# ============================================================
# Main
# ============================================================
def main():
    port = 8788
    ip = get_local_ip()
    print("=" * 52)
    print(" OZEX PC Bridge")
    print("=" * 52)
    print(f" URL       : http://{ip}:{port}")
    print(f" pyautogui : {'available' if HAS_PYAUTOGUI else 'NOT installed (clipboard fallback)'}")
    print(f" OS        : {platform.system()}")
    print("-" * 52)
    print(" Paste this into firmware/secrets.h:")
    print(f'   #define PC_BRIDGE_URL_VALUE  "http://{ip}:{port}"')
    print("=" * 52)
    server = HTTPServer(("0.0.0.0", port), Handler)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()