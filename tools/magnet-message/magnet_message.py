"""Magnet Message - put a short message on the weather magnet's screen from anywhere.

The message goes into a secret GitHub gist (message.json); the magnet reads that gist
every time it refreshes the weather, so it works from any network.

First run: paste a GitHub token that can write gists (classic token with only the
"gist" scope). The app creates the gist and shows its ID - enter that ID on the
magnet's setup page under Messages.

Runs with Python 3: python magnet_message.py  (optional: pip install truststore,
which uses Windows' own certificate checks)
"""
import json
import os
import sys
import time
import tkinter as tk
import urllib.error
import urllib.request
from datetime import datetime, timedelta
from tkinter import messagebox, ttk

# Check GitHub's certificate with Windows' own certificate system (like a browser does)
# instead of OpenSSL's: works behind antivirus HTTPS scanning, proxies and missing
# intermediate certificates. Falls back to the default if truststore isn't installed.
try:
    import truststore
    truststore.inject_into_ssl()
except ImportError:
    pass

APP = "Magnet Message"
MAX_LEN = 64
FITS = 30  # about this many characters fit the top bar before it's cut short
API = "https://api.github.com"


def config_path():
    base = os.environ.get("APPDATA") or os.path.join(os.path.expanduser("~"), ".config")
    folder = os.path.join(base, "MagnetMessage")
    os.makedirs(folder, exist_ok=True)
    return os.path.join(folder, "config.json")


def load_config():
    try:
        with open(config_path(), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def save_config(cfg):
    with open(config_path(), "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2)


def github(method, path, token, body=None):
    req = urllib.request.Request(
        API + path,
        method=method,
        data=json.dumps(body).encode() if body is not None else None,
        headers={
            "Accept": "application/vnd.github+json",
            "Authorization": f"Bearer {token}",
            "User-Agent": "magnet-message",
            "Content-Type": "application/json",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=15) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        detail = e.read().decode(errors="replace")[:200]
        raise RuntimeError(f"GitHub said {e.code}: {detail}") from None
    except urllib.error.URLError as e:
        raise RuntimeError(f"Couldn't reach GitHub: {e.reason}") from None


def write_message(cfg, payload):
    github("PATCH", f"/gists/{cfg['gist']}", cfg["token"],
           {"files": {"message.json": {"content": json.dumps(payload)}}})


def read_message(cfg):
    g = github("GET", f"/gists/{cfg['gist']}", cfg["token"])
    content = g.get("files", {}).get("message.json", {}).get("content") or "{}"
    try:
        return json.loads(content)
    except ValueError:
        return {}


def ascii_only(text):
    # the magnet's fonts are plain ASCII: swap the common "smart" characters, drop the rest
    swaps = {"\u2019": "'", "\u2018": "'", "\u201c": '"', "\u201d": '"', "\u2013": "-",
             "\u2014": "-", "\u2026": "...", "\u00b0": " deg"}
    out = "".join(swaps.get(c, c) for c in text)
    return "".join(c for c in out if 32 <= ord(c) < 127)


class SetupDialog(tk.Toplevel):
    def __init__(self, parent, cfg):
        super().__init__(parent)
        self.title(f"{APP} - first-time setup")
        self.resizable(False, False)
        self.cfg, self.ok = cfg, False
        f = ttk.Frame(self, padding=16)
        f.pack(fill="both")
        ttk.Label(f, text="Paste a GitHub token that can write gists.", font=("", 10, "bold")).pack(anchor="w")
        ttk.Label(f, justify="left", text=(
            "On github.com: Settings > Developer settings > Personal access tokens >\n"
            "Tokens (classic) > Generate new token. Tick only the \"gist\" scope.\n"
            "The token is saved on this PC only.")).pack(anchor="w", pady=(4, 8))
        self.tok = ttk.Entry(f, width=56, show="*")
        self.tok.pack(fill="x")
        ttk.Label(f, text="Already have a message gist? Its ID (leave empty to create one):").pack(anchor="w", pady=(10, 2))
        self.gist = ttk.Entry(f, width=56)
        self.gist.pack(fill="x")
        ttk.Button(f, text="Save", command=self.save).pack(anchor="e", pady=(12, 0))
        self.tok.focus_set()
        self.grab_set()

    def save(self):
        token = self.tok.get().strip()
        gist = self.gist.get().strip().rstrip("/").split("/")[-1]
        if not token:
            messagebox.showerror(APP, "Paste a token first.", parent=self)
            return
        try:
            if gist:
                github("GET", f"/gists/{gist}", token)
            else:
                g = github("POST", "/gists", token, {
                    "description": "Weather magnet message",
                    "public": False,
                    "files": {"message.json": {"content": json.dumps({"text": "", "expires": 0})}},
                })
                gist = g["id"]
        except RuntimeError as e:
            messagebox.showerror(APP, str(e), parent=self)
            return
        self.cfg.update(token=token, gist=gist)
        save_config(self.cfg)
        self.ok = True
        self.destroy()


class App(tk.Tk):
    PRESETS = ["1 hour", "3 hours", "End of today", "Tomorrow morning (9 AM)", "1 day", "3 days",
               "1 week", "Custom..."]

    def __init__(self):
        super().__init__()
        self.title(APP)
        self.resizable(False, False)
        self.cfg = load_config()
        if not self.cfg.get("token") or not self.cfg.get("gist"):
            self.withdraw()
            d = SetupDialog(self, self.cfg)
            self.wait_window(d)
            if not d.ok:
                self.destroy()
                return
            self.deiconify()
        self.build()
        self.refresh()

    def build(self):
        f = ttk.Frame(self, padding=14)
        f.pack(fill="both")
        ttk.Label(f, text="Message").grid(row=0, column=0, sticky="w")
        self.text = tk.StringVar()
        self.text.trace_add("write", lambda *_: self.count())
        e = ttk.Entry(f, textvariable=self.text, width=44, font=("", 11))
        e.grid(row=1, column=0, columnspan=3, sticky="we")
        e.focus_set()
        self.counter = ttk.Label(f, text="", foreground="#777")
        self.counter.grid(row=2, column=0, columnspan=3, sticky="w")

        ttk.Label(f, text="Show until").grid(row=3, column=0, sticky="w", pady=(10, 0))
        self.preset = ttk.Combobox(f, values=self.PRESETS, state="readonly", width=24)
        self.preset.set("End of today")
        self.preset.grid(row=4, column=0, sticky="w")
        self.preset.bind("<<ComboboxSelected>>", lambda *_: self.preset_changed())
        self.custom = ttk.Entry(f, width=18)
        self.custom.insert(0, (datetime.now() + timedelta(days=1)).strftime("%Y-%m-%d %H:%M"))
        self.custom_hint = ttk.Label(f, text="YYYY-MM-DD HH:MM", foreground="#777")

        b = ttk.Frame(f)
        b.grid(row=6, column=0, columnspan=3, sticky="we", pady=(14, 0))
        ttk.Button(b, text="Send to magnet", command=self.send).pack(side="left")
        ttk.Button(b, text="Clear message", command=self.clear).pack(side="left", padx=8)

        self.status = ttk.Label(f, text="", justify="left", wraplength=380)
        self.status.grid(row=7, column=0, columnspan=3, sticky="w", pady=(12, 0))
        info = ttk.Frame(f)
        info.grid(row=8, column=0, columnspan=3, sticky="we", pady=(10, 0))
        ttk.Label(info, text=f"Gist ID for the magnet's setup page: {self.cfg['gist']}",
                  foreground="#777").pack(side="left")
        ttk.Button(info, text="Copy", width=6, command=self.copy_id).pack(side="left", padx=6)
        self.bind("<Return>", lambda *_: self.send())
        self.count()

    def count(self):
        t = ascii_only(self.text.get())
        n = len(t)
        note = f"{n}/{MAX_LEN}"
        if n > MAX_LEN:
            note += " - too long"
        elif n > FITS:
            note += f" - about {FITS} fit on the screen; the rest gets cut short"
        if t != self.text.get():
            note += " - emoji and special characters are left out"
        self.counter.config(text=note)

    def preset_changed(self):
        if self.preset.get() == "Custom...":
            self.custom.grid(row=5, column=0, sticky="w", pady=(4, 0))
            self.custom_hint.grid(row=5, column=1, sticky="w", padx=6, pady=(4, 0))
        else:
            self.custom.grid_remove()
            self.custom_hint.grid_remove()

    def expiry(self):
        now = datetime.now()
        p = self.preset.get()
        if p == "1 hour": return now + timedelta(hours=1)
        if p == "3 hours": return now + timedelta(hours=3)
        if p == "End of today": return now.replace(hour=23, minute=59, second=0, microsecond=0)
        if p.startswith("Tomorrow"):
            return (now + timedelta(days=1)).replace(hour=9, minute=0, second=0, microsecond=0)
        if p == "1 day": return now + timedelta(days=1)
        if p == "3 days": return now + timedelta(days=3)
        if p == "1 week": return now + timedelta(weeks=1)
        return datetime.strptime(self.custom.get().strip(), "%Y-%m-%d %H:%M")

    def send(self):
        text = ascii_only(self.text.get()).strip()
        if not text:
            messagebox.showerror(APP, "Type a message first.")
            return
        if len(text) > MAX_LEN:
            messagebox.showerror(APP, f"Keep it to {MAX_LEN} characters.")
            return
        try:
            until = self.expiry()
        except ValueError:
            messagebox.showerror(APP, "Custom time should look like 2026-12-24 18:00")
            return
        if until <= datetime.now():
            messagebox.showerror(APP, "That time has already passed.")
            return
        payload = {"text": text, "expires": int(until.timestamp()), "sent": int(time.time())}
        self.run(lambda: write_message(self.cfg, payload))

    def clear(self):
        self.run(lambda: write_message(self.cfg, {"text": "", "expires": 0, "sent": int(time.time())}))

    def run(self, action):
        self.status.config(text="Working...")
        self.update_idletasks()
        try:
            action()
        except RuntimeError as e:
            self.status.config(text=str(e))
            return
        self.refresh()

    def refresh(self):
        try:
            m = read_message(self.cfg)
        except RuntimeError as e:
            self.status.config(text=str(e))
            return
        exp = m.get("expires") or 0
        if m.get("text") and exp > time.time():
            when = datetime.fromtimestamp(exp).strftime("%a %b %d, %I:%M %p")
            self.status.config(text=f"On the magnet: \"{m['text']}\" until {when}.\n"
                                    "It appears at the magnet's next weather refresh.")
        else:
            self.status.config(text="No message is showing.")

    def copy_id(self):
        self.clipboard_clear()
        self.clipboard_append(self.cfg["gist"])
        self.status.config(text="Gist ID copied.")


if __name__ == "__main__":
    if "--reset" in sys.argv:
        try:
            os.remove(config_path())
        except OSError:
            pass
    app = App()
    if app.winfo_exists():
        app.mainloop()
