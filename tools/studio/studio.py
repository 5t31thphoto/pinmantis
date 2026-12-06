#!/usr/bin/env python3
"""PINMANTIS Tuning Studio.

Play any table (or the TEST LAB) with the real game engine, move sliders for every physics,
camera, rules and synth handle, hear the sounds, and export the result as tuning.json:
put it on the SD card at /pinmantis/tuning.json and the game uses it, or hand the file over
so the numbers become the new defaults.

    python3 tools/studio/studio.py

Needs Python 3 with tkinter. The engine library is built automatically the first time
(see README.md for the compiler). Live game sound needs `pip install sounddevice`;
without it, sound previews still play through your system's player.
"""
import base64
import ctypes
import json
import math
import os
import platform
import struct
import subprocess
import sys
import tempfile
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import build_lib  # noqa: E402
sys.path.insert(0, os.path.join(ROOT, "tools", "art"))
try:   # the boss art tab needs Pillow (pip install pillow)
    from PIL import Image, ImageTk
    import make_boss_art  # noqa: E402
except ImportError:
    Image = None

TABLES = ["PIXEL PREY", "BREAK SHOT", "BACK NINE", "STRIKE LANE", "ROYAL DRAW", "TWENTY-ONE",
          "LEGEND OF THE MANTIS", "THE TOWER", "TEST LAB"]
TABLE_VOICE = [2, 1, 3, 4, 5, 6, 7, 8, 0]          # which synth voice each table uses
TABLE_GROUPS = {0: ["arcade"], 1: ["pool"], 2: ["golf"], 3: ["bowl"], 6: ["maze"], 7: [], 8: [], 4: [], 5: []}
VOICES = ["emchime", "pool", "arcade", "golf", "bowling", "poker", "blackjack", "legend", "tower"]
VOICE_LABEL = ["EM chime (test lab)", "BREAK SHOT", "PIXEL PREY", "BACK NINE", "STRIKE LANE",
               "ROYAL DRAW", "TWENTY-ONE", "LEGEND", "THE TOWER"]
INSTS = ["bell", "epiano", "guitar", "tonewheel", "analog", "brass", "marimba", "pipe"]
INST_LABEL = {"bell": "Slot-machine bells", "epiano": "Electric piano (FM)", "guitar": "Nylon guitar (plucked string)",
              "tonewheel": "Tonewheel organ", "analog": "Analog synth", "brass": "Brass section",
              "marimba": "Marimba + log drum", "pipe": "Pipe organ"}
# what p0..p11 mean for each instrument (unlisted ones are unused)
INST_PARAMS = {
    "bell": ["ring multiplier"],
    "epiano": ["FM index", "FM index per velocity", "FM index decay (s)", "tine bark", "tremolo rate (Hz)", "tremolo depth"],
    "guitar": ["pluck brightness", "brightness per velocity", "string damping"],
    "tonewheel": ["drawbar 16'", "drawbar 8'", "drawbar 5 1/3'", "drawbar 4'", "drawbar 2 2/3'", "drawbar 2'",
                  "percussion", "percussion decay (s)", "leslie rate (Hz)", "leslie vibrato", "leslie tremolo", "key click"],
    "analog": ["filter cutoff (Hz)", "filter sweep (Hz)", "resonance damping (low = more)", "sweep decay (s)",
               "laser drop ratio", "laser time (s)", "detune", "pulse level", "sub level", "vibrato rate (Hz)", "vibrato depth"],
    "brass": ["filter cutoff (Hz)", "breath opening (Hz)", "damping", "settle (s)", "scoop ratio", "scoop time (s)",
              "detune", "vibrato rate (Hz)", "vibrato depth", "mute (band-pass mix)"],
    "marimba": ["2nd mode ratio", "3rd mode ratio", "1st decay (s)", "2nd decay (s)", "3rd decay (s)",
                "mallet hardness (Hz)", "2nd level", "3rd level", "log drum level"],
    "pipe": ["rank 16'", "rank 8'", "rank 8' celeste", "rank 4'", "rank 2 2/3'", "rank 2'", "chiff",
             "chiff decay (s)", "tremulant rate (Hz)", "tremulant depth", "celeste detune"],
}
PARAM_RANGE = {  # sensible slider ranges for instrument params (the registry allows anything)
    "Hz": (20, 8000), "(s)": (0.001, 4), "ratio": (0.3, 12), "level": (0, 2), "detune": (0.98, 1.02),
    "drawbar": (0, 1), "rank": (0, 1), "depth": (0, 0.5), "damping": (0.05, 2),
}
PHYS_TABS = [("Ball & table", ["ball", "feel"]), ("Flippers", ["flip"]), ("Materials", ["mat"]), ("Camera", ["cam"])]
SOUND_GROUPS = ["snd"]
GROUP_TITLE = {"ball": "Ball and table", "feel": "Feel", "flip": "Flippers", "mat": "Materials (e = bounce, f = grip)",
               "cam": "Camera", "pool": "Pool (BREAK SHOT)", "bowl": "Bowling (STRIKE LANE)", "golf": "Golf (BACK NINE)",
               "maze": "Labyrinth (LEGEND)", "arcade": "Arcade (PIXEL PREY)", "snd": "Sound: shared"}
LIVE_GROUPS = {"cam", "maze", "golf", "snd", "voice", "inst", "arcade", "feel"}   # take effect without a restart


# ------------------------------------------------------------------------------------------
class Engine:
    def __init__(self):
        self.ok = False
        self.err = ""
        try:
            if build_lib.stale():
                build_lib.build()
            self.L = ctypes.CDLL(build_lib.lib_path())
        except Exception as e:  # noqa: BLE001
            self.err = str(e)
            return
        L = self.L
        L.pm_init.argtypes = [ctypes.c_char_p]
        L.pm_step.argtypes = [ctypes.c_double] + [ctypes.c_int] * 5 + [ctypes.c_float, ctypes.c_float, ctypes.c_int]
        L.pm_render.argtypes = [ctypes.c_void_p, ctypes.c_float]
        L.pm_audio.argtypes = [ctypes.c_void_p, ctypes.c_int]
        L.pm_touch.argtypes = [ctypes.c_int, ctypes.c_int]
        L.pm_shove.argtypes = [ctypes.c_float, ctypes.c_float]
        L.pm_info.argtypes = [ctypes.c_char_p, ctypes.c_int]
        for f in ("pm_tune_key", "pm_tune_help", "pm_sound_name"):
            getattr(L, f).restype = ctypes.c_char_p
            getattr(L, f).argtypes = [ctypes.c_int]
        for f in ("pm_tune_lo", "pm_tune_hi", "pm_tune_get"):
            getattr(L, f).restype = ctypes.c_float
            getattr(L, f).argtypes = [ctypes.c_int]
        L.pm_tune_set.argtypes = [ctypes.c_int, ctypes.c_float]
        L.pm_tune_apply.argtypes = [ctypes.c_char_p]
        L.pm_tune_json.argtypes = [ctypes.c_char_p, ctypes.c_int]
        L.pm_boss_load.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
        L.pm_set_floor.argtypes = [ctypes.c_int]
        L.pm_render_sound.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_float, ctypes.c_float, ctypes.c_int, ctypes.c_void_p, ctypes.c_int]
        L.pm_init(os.path.join(ROOT, "tools", "host", "assets").encode())
        self.rgb = (ctypes.c_uint8 * (320 * 240 * 3))()
        self.abuf = (ctypes.c_int16 * 32000)()
        self.rate = L.pm_audio_rate()
        self.ok = True

    def keys(self):
        L = self.L
        out = []
        for i in range(L.pm_tune_count()):
            out.append(dict(i=i, key=L.pm_tune_key(i).decode(), help=L.pm_tune_help(i).decode(),
                            lo=L.pm_tune_lo(i), hi=L.pm_tune_hi(i), isint=bool(L.pm_tune_isint(i)), value=L.pm_tune_get(i)))
        return out

    def info(self):
        b = ctypes.create_string_buffer(256)
        self.L.pm_info(b, 256)
        return json.loads(b.value.decode())

    def frame(self, dt):
        self.L.pm_render(self.rgb, dt)
        return bytes(self.rgb)

    def audio(self):
        n = self.L.pm_audio(self.abuf, 32000)
        return bytes(memoryview(self.abuf).cast("B")[: n * 2])

    def sound(self, voice, sid, amp=0.9, roll=0.0, surface=0):
        buf = (ctypes.c_int16 * (self.rate * 6))()
        n = self.L.pm_render_sound(voice, sid, amp, roll, surface, buf, self.rate * 6)
        return bytes(memoryview(buf).cast("B")[: n * 2])


# ------------------------------------------------------------------------------------------
class Player:
    """Live audio through sounddevice when installed; otherwise previews through the OS player."""

    def __init__(self, rate):
        self.rate = rate
        self.live = False
        self.buf = bytearray()
        self.lock = threading.Lock()
        try:
            import sounddevice as sd  # type: ignore
            self.sd = sd
            self.stream = sd.RawOutputStream(samplerate=rate, channels=1, dtype="int16", callback=self._cb, blocksize=256)
            self.stream.start()
            self.live = True
        except Exception:  # noqa: BLE001
            self.sd = None

    def _cb(self, out, frames, t, status):  # noqa: ARG002
        need = frames * 2
        with self.lock:
            chunk = bytes(self.buf[:need])
            del self.buf[:need]
        out[:] = chunk + b"\0" * (need - len(chunk))

    def feed(self, pcm):
        if not self.live:
            return
        with self.lock:
            self.buf += pcm
            if len(self.buf) > self.rate * 2 * 0.25:       # never run more than 250 ms behind
                del self.buf[: len(self.buf) - int(self.rate * 2 * 0.12)]

    def preview(self, pcm):
        if self.live:
            with self.lock:
                self.buf += pcm
            return
        wav = os.path.join(tempfile.gettempdir(), "pinmantis_preview.wav")
        with open(wav, "wb") as f:
            f.write(b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, self.rate, self.rate * 2, 2, 16))
            f.write(b"data" + struct.pack("<I", len(pcm)) + pcm)
        s = platform.system()
        try:
            if s == "Windows":
                import winsound
                winsound.PlaySound(wav, winsound.SND_FILENAME | winsound.SND_ASYNC)
            elif s == "Darwin":
                subprocess.Popen(["afplay", wav])
            else:
                for p in (["paplay", wav], ["aplay", "-q", wav]):
                    try:
                        subprocess.Popen(p)
                        break
                    except FileNotFoundError:
                        continue
        except Exception:  # noqa: BLE001
            pass


# ------------------------------------------------------------------------------------------
class Scroll(ttk.Frame):
    def __init__(self, parent):
        super().__init__(parent)
        self.canvas = tk.Canvas(self, highlightthickness=0, borderwidth=0)
        sb = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview)
        self.inner = ttk.Frame(self.canvas)
        self.inner.bind("<Configure>", lambda e: self.canvas.configure(scrollregion=self.canvas.bbox("all")))
        self.win = self.canvas.create_window((0, 0), window=self.inner, anchor="nw")
        self.canvas.bind("<Configure>", lambda e: self.canvas.itemconfigure(self.win, width=e.width))
        self.canvas.configure(yscrollcommand=sb.set)
        self.canvas.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        for w in (self.canvas, self.inner):
            w.bind("<Enter>", lambda e: self._wheel(True))
            w.bind("<Leave>", lambda e: self._wheel(False))

    def _wheel(self, on):
        if on:
            self.canvas.bind_all("<MouseWheel>", lambda e: self.canvas.yview_scroll(int(-e.delta / 120) or (-1 if e.delta > 0 else 1), "units"))
            self.canvas.bind_all("<Button-4>", lambda e: self.canvas.yview_scroll(-2, "units"))
            self.canvas.bind_all("<Button-5>", lambda e: self.canvas.yview_scroll(2, "units"))
        else:
            self.canvas.unbind_all("<MouseWheel>")
            self.canvas.unbind_all("<Button-4>")
            self.canvas.unbind_all("<Button-5>")


class Slider:
    """One handle: name, slider, exact value box, reset."""

    def __init__(self, parent, studio, k, label=None, lo=None, hi=None):
        self.studio, self.k = studio, k
        self.lo = k["lo"] if lo is None else lo
        self.hi = k["hi"] if hi is None else hi
        row = ttk.Frame(parent)
        row.pack(fill="x", pady=1)
        self.name = ttk.Label(row, text=label or k["key"].split(".", 1)[-1], width=26, anchor="w")
        self.name.pack(side="left")
        self.var = tk.DoubleVar(value=k["value"])
        self.scale = ttk.Scale(row, from_=self.lo, to=self.hi, variable=self.var, command=self._moved)
        self.scale.pack(side="left", fill="x", expand=True, padx=4)
        self.scale.bind("<ButtonRelease-1>", lambda e: studio.committed(k))
        self.entry = ttk.Entry(row, width=9)
        self.entry.pack(side="left")
        self.entry.bind("<Return>", self._typed)
        self.entry.bind("<FocusOut>", self._typed)
        ttk.Button(row, text="reset", width=6, command=self.reset).pack(side="left", padx=(4, 0))
        help_text = k.get("help") or ""
        for w in (self.name, self.scale, self.entry):
            w.bind("<Enter>", lambda e, h=help_text, key=k["key"]: studio.status(f"{key}   {h}"))
        self.show(k["value"])

    def fmt(self, v):
        if self.k["isint"]:
            return str(int(round(v)))
        return f"{v:.4g}"

    def show(self, v):
        self.var.set(v)
        self.entry.delete(0, "end")
        self.entry.insert(0, self.fmt(v))
        changed = abs(v - self.studio.defaults[self.k["key"]]) > 1e-6 * max(1.0, abs(v))
        self.name.configure(foreground="#c25700" if changed else "")

    def _moved(self, _):
        v = self.var.get()
        if self.k["isint"]:
            v = round(v)
        self.studio.set(self.k, v, commit=False)
        self.show(v)

    def _typed(self, _):
        try:
            v = float(self.entry.get())
        except ValueError:
            return
        self.studio.set(self.k, v, commit=True)
        self.show(self.studio.eng.L.pm_tune_get(self.k["i"]))

    def reset(self):
        v = self.studio.defaults[self.k["key"]]
        self.studio.set(self.k, v, commit=True)
        self.show(v)


# ------------------------------------------------------------------------------------------
BOSS_SLUGS = ["cockatrice", "skeleton_mage", "sorcerer", "wyrm"]
BOSS_LABEL = ["1  Cockatrice (floor 3)", "2  Skeleton mage (floor 6)", "3  Sorcerer (floor 9)", "4  Tower wyrm (floor 12)"]
ROLE_COL = {"core": "#ff3b6b", "guard": "#3bb0ff", "stun": "#ffc23b", "bonus": "#5ee07a"}


class BossArtTab:
    """Load your own boss pictures, place the hit circles on them, see them on the table,
    and write them to the SD card (or into the project as the new built-in art)."""

    PW, PH = 360, 420   # preview box

    def __init__(self, parent, studio):
        self.studio = studio
        self.parent = parent
        if Image is None:
            ttk.Label(parent, text="The boss art tab needs Pillow:  pip install pillow", foreground="#a00").pack(anchor="w")
            return
        self.boss = []   # per boss: {"png": path, "meta": dict}
        for n in range(4):
            png = os.path.join(ROOT, "tools", "art", "bosses", f"boss{n + 1}_{BOSS_SLUGS[n]}.png")
            with open(png[:-4] + ".json") as f:
                self.boss.append({"png": png, "meta": json.load(f)})
        self.cur = 0
        self.sel = 0
        top = ttk.Frame(parent)
        top.pack(fill="x")
        ttk.Label(top, text="Boss").pack(side="left")
        self.pick = ttk.Combobox(top, values=BOSS_LABEL, state="readonly", width=26)
        self.pick.current(0)
        self.pick.bind("<<ComboboxSelected>>", lambda e: self.show(self.pick.current()))
        self.pick.pack(side="left", padx=6)
        ttk.Button(top, text="Load picture...", command=self.load_png).pack(side="left")
        ttk.Button(top, text="See it on the table", command=self.try_it).pack(side="left", padx=6)

        body = ttk.Frame(parent)
        body.pack(fill="both", expand=True, pady=6)
        left = ttk.Frame(body)
        left.pack(side="left", fill="y")
        tools = ttk.Frame(left)
        tools.pack(fill="x", pady=(0, 4))
        ttk.Label(tools, text="Role").pack(side="left")
        self.brush = tk.StringVar(value="core")
        for role in ("core", "guard", "stun", "bonus"):
            tk.Radiobutton(tools, text=role, variable=self.brush, value=role, indicatoron=0, width=6, selectcolor=ROLE_COL[role],
                           command=self.brush_pick).pack(side="left", padx=1)
        ttk.Label(tools, text=" hits").pack(side="left")
        ttk.Button(tools, text="-", width=2, command=lambda: self.bump_hp(-1)).pack(side="left")
        ttk.Button(tools, text="+", width=2, command=lambda: self.bump_hp(1)).pack(side="left")
        self.canvas = tk.Canvas(left, width=self.PW, height=self.PH, background="#3a3040", highlightthickness=0, cursor="crosshair")
        self.canvas.pack()
        self.canvas.bind("<ButtonPress-1>", self.press)
        self.canvas.bind("<B1-Motion>", self.drag)
        self.canvas.bind("<ButtonRelease-1>", self.release)
        for b in ("<Button-3>", "<Button-2>", "<Control-Button-1>"):
            self.canvas.bind(b, self.context)
        self.canvas.bind("<Delete>", lambda e: self.del_hit())
        self.canvas.bind("<BackSpace>", lambda e: self.del_hit())
        self.canvas.bind("<MouseWheel>", lambda e: self.grow(1 if e.delta > 0 else -1))
        self.canvas.bind("<Button-4>", lambda e: self.grow(1))
        self.canvas.bind("<Button-5>", lambda e: self.grow(-1))
        ttk.Label(left, foreground="#555", justify="left", text=(
            "Drag on an empty spot to draw a new target (it gets the role picked above).\n"
            "Drag a target to move it, drag its rim to resize it, mouse wheel resizes too.\n"
            "Click a target, then a role button or +/- to change it. Right-click: all options.\n"
            "Delete key removes the selected target.\n"
            "core: beat every core to win   guard: break all of them first\n"
            "stun: freezes the boss            bonus: points")).pack(anchor="w", pady=4)
        ttk.Label(left, text="Where the targets land on the table (seen from above):").pack(anchor="w")
        self.tableView = tk.Canvas(left, width=self.PW, height=210, background="#221c18", highlightthickness=0)
        self.tableView.pack()
        self.gameLook = ttk.Label(left)
        self.gameLook.pack(anchor="w")

        right = ttk.Frame(body, padding=(10, 0, 0, 0))
        right.pack(side="left", fill="both", expand=True)
        g = ttk.Frame(right)
        g.pack(fill="x")
        self.name = tk.StringVar()
        self.height = tk.DoubleVar()
        self.move = tk.DoubleVar()
        self.tele = tk.BooleanVar()
        ttk.Label(g, text="Name on the DMD").grid(row=0, column=0, sticky="w")
        ttk.Entry(g, textvariable=self.name, width=24).grid(row=0, column=1, sticky="w")
        ttk.Label(g, text="Stands this tall (table px)").grid(row=1, column=0, sticky="w")
        ttk.Spinbox(g, from_=30, to=160, increment=2, textvariable=self.height, width=8).grid(row=1, column=1, sticky="w")
        ttk.Label(g, text="Side-to-side speed").grid(row=2, column=0, sticky="w")
        ttk.Spinbox(g, from_=0, to=120, increment=2, textvariable=self.move, width=8).grid(row=2, column=1, sticky="w")
        ttk.Checkbutton(g, text="Teleports when a core is hit", variable=self.tele).grid(row=3, column=0, columnspan=2, sticky="w")
        for v in (self.name, self.height, self.move, self.tele):
            v.trace_add("write", lambda *a: self.read_fields())

        ttk.Label(right, text="Hit circles").pack(anchor="w", pady=(10, 2))
        self.tree = ttk.Treeview(right, columns=("label", "role", "hp", "stun", "x", "y", "r"), show="headings", height=8, selectmode="browse")
        for c, w in (("label", 90), ("role", 60), ("hp", 36), ("stun", 70), ("x", 50), ("y", 50), ("r", 44)):
            self.tree.heading(c, text={"stun": "only stunned"}.get(c, c))
            self.tree.column(c, width=w, anchor="w")
        self.tree.pack(fill="x")
        self.tree.bind("<<TreeviewSelect>>", self.pick_hit)
        ed = ttk.Frame(right)
        ed.pack(fill="x", pady=4)
        self.hLabel = tk.StringVar()
        self.hRole = tk.StringVar()
        self.hHp = tk.IntVar(value=1)
        self.hStun = tk.BooleanVar()
        ttk.Label(ed, text="label").grid(row=0, column=0, sticky="w")
        ttk.Entry(ed, textvariable=self.hLabel, width=14).grid(row=0, column=1, sticky="w")
        ttk.Label(ed, text="role").grid(row=0, column=2, sticky="w", padx=(8, 0))
        ttk.Combobox(ed, textvariable=self.hRole, values=["core", "guard", "stun", "bonus"], state="readonly", width=7).grid(row=0, column=3)
        ttk.Label(ed, text="hits").grid(row=0, column=4, sticky="w", padx=(8, 0))
        ttk.Spinbox(ed, from_=1, to=20, textvariable=self.hHp, width=4).grid(row=0, column=5)
        ttk.Checkbutton(ed, text="only while stunned", variable=self.hStun).grid(row=1, column=0, columnspan=3, sticky="w")
        for v in (self.hLabel, self.hRole, self.hHp, self.hStun):
            v.trace_add("write", lambda *a: self.write_hit())
        bb = ttk.Frame(right)
        bb.pack(fill="x", pady=4)
        ttk.Button(bb, text="Add circle", command=self.add_hit).pack(side="left")
        ttk.Button(bb, text="Remove circle", command=self.del_hit).pack(side="left", padx=6)

        out = ttk.LabelFrame(right, text="Use it", padding=6)
        out.pack(fill="x", pady=(12, 0))
        ttk.Button(out, text="Write all bosses to SD card...", command=self.to_sd).pack(anchor="w")
        ttk.Label(out, foreground="#555", wraplength=380, text="Writes /pinmantis/art/boss1.pmi .. boss4.pmi. The Core2 loads them at boot, over the built-in art. No rebuild.").pack(anchor="w")
        ttk.Button(out, text="Make them the built-in art", command=self.to_project).pack(anchor="w", pady=(8, 0))
        ttk.Label(out, foreground="#555", wraplength=380, text="Copies your pictures and circles into tools/art/bosses and rewrites src/gen/boss_art.h, so the next firmware build has them.").pack(anchor="w")
        self.show(0)

    # ---- data ----
    def meta(self):
        return self.boss[self.cur]["meta"]

    def show(self, i):
        self.cur = i
        self.pick.current(i)
        m = self.meta()
        self._loading = True
        self.name.set(m.get("name", ""))
        self.height.set(m.get("height", 80))
        self.move.set(m.get("move", 20))
        self.tele.set(bool(m.get("teleport")))
        self._loading = False
        self.img = Image.open(self.boss[i]["png"]).convert("RGBA")
        self.sel = 0
        self.refresh_tree()
        self.draw()

    def read_fields(self):
        if getattr(self, "_loading", False):
            return
        m = self.meta()
        try:
            m["name"] = self.name.get()[:23]
            m["height"] = float(self.height.get())
            m["move"] = float(self.move.get())
        except (tk.TclError, ValueError):
            return
        m["teleport"] = bool(self.tele.get())
        self.apply_live()

    def refresh_tree(self):
        self.tree.delete(*self.tree.get_children())
        for k, h in enumerate(self.meta()["hits"]):
            self.tree.insert("", "end", iid=str(k), values=(h.get("label", ""), h.get("role", "core"), h.get("hp", 1),
                                                            "yes" if h.get("whileStunned") else "", round(h["x"]), round(h["y"]), round(h["r"])))
        hits = self.meta()["hits"]
        if hits:
            self.sel = min(self.sel, len(hits) - 1)
            self.tree.selection_set(str(self.sel))

    def pick_hit(self, _=None):
        s = self.tree.selection()
        if not s:
            return
        self.sel = int(s[0])
        h = self.meta()["hits"][self.sel]
        self._loading = True
        self.hLabel.set(h.get("label", ""))
        self.hRole.set(h.get("role", "core"))
        self.hHp.set(int(h.get("hp", 1)))
        self.hStun.set(bool(h.get("whileStunned")))
        self.brush.set(h.get("role", "core"))
        self._loading = False
        self.draw()

    def write_hit(self):
        if getattr(self, "_loading", False) or not self.meta()["hits"]:
            return
        h = self.meta()["hits"][self.sel]
        try:
            h["label"] = self.hLabel.get()[:12]
            h["role"] = self.hRole.get() or "core"
            h["hp"] = max(1, int(self.hHp.get()))
        except (tk.TclError, ValueError):
            return
        h["whileStunned"] = bool(self.hStun.get())
        self.refresh_row()
        self.draw()
        self.apply_live()

    def refresh_row(self):
        h = self.meta()["hits"][self.sel]
        self.tree.item(str(self.sel), values=(h.get("label", ""), h.get("role", "core"), h.get("hp", 1),
                                              "yes" if h.get("whileStunned") else "", round(h["x"]), round(h["y"]), round(h["r"])))

    def add_hit(self):
        hits = self.meta()["hits"]
        if len(hits) >= 8:
            self.studio.status("Eight hit circles at most.")
            return
        hits.append({"x": self.img.width / 2, "y": self.img.height / 2, "r": self.img.width / 10, "label": "spot", "role": "core", "hp": 2, "whileStunned": False})
        self.sel = len(hits) - 1
        self.refresh_tree()
        self.pick_hit()
        self.apply_live()

    def del_hit(self):
        hits = self.meta()["hits"]
        if hits:
            hits.pop(self.sel)
            self.sel = max(0, self.sel - 1)
            self.refresh_tree()
            self.draw()
            self.apply_live()

    def load_png(self):
        p = filedialog.askopenfilename(title="Your boss picture (transparent background)", filetypes=[("Pictures", "*.png *.webp *.gif *.bmp"), ("All", "*.*")])
        if not p:
            return
        old = self.img.size
        im = Image.open(p).convert("RGBA")
        if im.getextrema()[3][0] == 255:
            self.studio.status("That picture has no transparent pixels: the whole rectangle will show on the table.")
        bb = im.getbbox()
        if bb:
            im = im.crop(bb)
        safe = os.path.join(tempfile.gettempdir(), f"pinmantis_boss{self.cur + 1}.png")
        im.save(safe)
        self.boss[self.cur]["png"] = safe
        # keep the circles in the same places relative to the picture
        kx, ky = im.width / old[0], im.height / old[1]
        for h in self.meta()["hits"]:
            h["x"] *= kx; h["y"] *= ky; h["r"] *= kx
        self.img = im
        self.refresh_tree()
        self.draw()
        self.apply_live()

    # ---- preview ----
    def fit(self):
        k = min((self.PW - 20) / self.img.width, (self.PH - 20) / self.img.height)
        ox = (self.PW - self.img.width * k) / 2
        oy = (self.PH - self.img.height * k) / 2
        return k, ox, oy

    def draw(self, quick=False):
        k, ox, oy = self.fit()
        shown = self.img.resize((max(1, int(self.img.width * k)), max(1, int(self.img.height * k))), Image.LANCZOS)
        self.photo = ImageTk.PhotoImage(shown)
        c = self.canvas
        c.delete("all")
        c.create_image(ox, oy, image=self.photo, anchor="nw")
        for i, h in enumerate(self.meta()["hits"]):
            x, y, r = ox + h["x"] * k, oy + h["y"] * k, h["r"] * k
            col = ROLE_COL.get(h.get("role", "core"), "#fff")
            c.create_oval(x - r, y - r, x + r, y + r, outline=col, width=3 if i == self.sel else 2, dash=() if i == self.sel else (6, 4))
            c.create_text(x, y - r - 8, text=f"{i + 1} {h.get('label', '')}", fill=col, font=("TkDefaultFont", 9, "bold"))
            c.create_text(x, y, text=f"x{h.get('hp', 1)}" + (" S" if h.get("whileStunned") else ""), fill=col, font=("TkDefaultFont", 9, "bold"))
            if i == self.sel:
                c.create_rectangle(x + r - 4, y - 4, x + r + 4, y + 4, fill=col, outline="")   # rim handle
        self.draw_table()
        if quick:
            return
        # how it reads at the game's size
        try:
            a = make_boss_art.convert(self.boss[self.cur]["png"], self.meta())
            pal = a["pal"]
            g = Image.new("RGBA", (a["w"], a["h"]))
            g.putdata([(0, 0, 0, 0) if v == 0 else (((pal[v] >> 11) & 31) * 255 // 31, ((pal[v] >> 5) & 63) * 255 // 63, (pal[v] & 31) * 255 // 31, 255) for v in a["px"]])
            self.small = ImageTk.PhotoImage(g)
            self.gameLook.configure(image=self.small, text=f"  in the game: {a['w']} x {a['h']} px, {len(set(a['px'])) - 1} colours", compound="left")
        except Exception as e:  # noqa: BLE001
            self.gameLook.configure(text=str(e))

    # ---- drawing and editing targets right on the picture ----
    def to_img(self, e):
        k, ox, oy = self.fit()
        return (e.x - ox) / k, (e.y - oy) / k, k

    def find(self, ix, iy, k):
        """Which target is under the mouse, and is it the rim (resize) or the inside (move)."""
        best = None
        for i, h in enumerate(self.meta()["hits"]):
            d = math.hypot(ix - h["x"], iy - h["y"])
            if d <= h["r"] + 5 / k and (best is None or d - h["r"] < best[1]):
                best = (i, d - h["r"])
        if best is None:
            return None, None
        i, edge = best
        return i, ("size" if abs(edge) < 6 / k and edge > -0.4 * self.meta()["hits"][i]["r"] else "move")

    def press(self, e):
        self.canvas.focus_set()
        ix, iy, k = self.to_img(e)
        i, mode = self.find(ix, iy, k)
        hits = self.meta()["hits"]
        if i is None:
            if len(hits) >= 8:
                self.studio.status("Eight targets at most: delete one first.")
                self.drag_mode = None
                return
            role = self.brush.get()
            hits.append({"x": ix, "y": iy, "r": 4 / k, "label": role, "role": role,
                         "hp": {"core": 2, "guard": 1, "stun": 1, "bonus": 1}[role], "whileStunned": False})
            self.sel = len(hits) - 1
            self.drag_mode = "new"
            self.refresh_tree()
        else:
            self.sel = i
            self.drag_mode = mode
            h = hits[i]
            self.grab = (ix - h["x"], iy - h["y"])
            self.tree.selection_set(str(i))
        self.sync_editor()
        self.draw()

    def drag(self, e):
        if not getattr(self, "drag_mode", None) or not self.meta()["hits"]:
            return
        ix, iy, k = self.to_img(e)
        h = self.meta()["hits"][self.sel]
        if self.drag_mode == "move":
            h["x"] = min(max(ix - self.grab[0], 0), self.img.width)
            h["y"] = min(max(iy - self.grab[1], 0), self.img.height)
        else:
            h["r"] = max(3.0, math.hypot(ix - h["x"], iy - h["y"]))
        self.refresh_row()
        self.draw(quick=True)

    def release(self, e):
        if not getattr(self, "drag_mode", None):
            return
        hits = self.meta()["hits"]
        if self.drag_mode == "new" and hits and hits[self.sel]["r"] < 6 / self.fit()[0]:
            hits[self.sel]["r"] = self.img.width / 12   # a click without a drag: a medium target
            self.refresh_row()
        self.drag_mode = None
        self.draw()
        self.apply_live()

    def sync_editor(self):
        h = self.meta()["hits"][self.sel] if self.meta()["hits"] else None
        if not h:
            return
        self._loading = True
        self.hLabel.set(h.get("label", ""))
        self.hRole.set(h.get("role", "core"))
        self.hHp.set(int(h.get("hp", 1)))
        self.hStun.set(bool(h.get("whileStunned")))
        self.brush.set(h.get("role", "core"))
        self._loading = False

    def brush_pick(self):
        hits = self.meta()["hits"]
        if hits:   # the role buttons set the selected target (and the role of new ones)
            hits[self.sel]["role"] = self.brush.get()
            self.sync_editor()
            self.refresh_row()
            self.draw()
            self.apply_live()

    def bump_hp(self, d):
        hits = self.meta()["hits"]
        if hits:
            h = hits[self.sel]
            h["hp"] = max(1, min(20, int(h.get("hp", 1)) + d))
            self.sync_editor()
            self.refresh_row()
            self.draw()
            self.apply_live()

    def context(self, e):
        ix, iy, k = self.to_img(e)
        i, _ = self.find(ix, iy, k)
        if i is None:
            return
        self.sel = i
        self.tree.selection_set(str(i))
        self.sync_editor()
        self.draw()
        h = self.meta()["hits"][i]
        m = tk.Menu(self.canvas, tearoff=0)
        role = tk.StringVar(value=h.get("role", "core"))
        for r in ("core", "guard", "stun", "bonus"):
            m.add_radiobutton(label=r, variable=role, value=r, command=lambda r=r: self.set_field("role", r))
        hm = tk.Menu(m, tearoff=0)
        for n in range(1, 11):
            hm.add_command(label=str(n), command=lambda n=n: self.set_field("hp", n))
        m.add_separator()
        m.add_cascade(label=f"Hits to break ({h.get('hp', 1)})", menu=hm)
        stun = tk.BooleanVar(value=bool(h.get("whileStunned")))
        m.add_checkbutton(label="Only counts while stunned", variable=stun, command=lambda: self.set_field("whileStunned", stun.get()))
        m.add_command(label="Rename...", command=self.rename)
        m.add_separator()
        m.add_command(label="Delete", command=self.del_hit)
        m.tk_popup(e.x_root, e.y_root)
        self._menu = (m, role, stun)   # keep the variables alive while the menu is up

    def set_field(self, key, v):
        hits = self.meta()["hits"]
        if hits:
            hits[self.sel][key] = v
            self.sync_editor()
            self.refresh_row()
            self.draw()
            self.apply_live()

    def rename(self):
        from tkinter import simpledialog
        h = self.meta()["hits"][self.sel]
        n = simpledialog.askstring("Target name", "Name for this target:", initialvalue=h.get("label", ""), parent=self.canvas)
        if n is not None:
            self.set_field("label", n[:12])

    def grow(self, d):
        hits = self.meta()["hits"]
        if hits:
            h = hits[self.sel]
            h["r"] = max(3.0, h["r"] * (1.08 if d > 0 else 1 / 1.08))
            self.refresh_row()
            self.draw()
            self.apply_live()

    def draw_table(self):
        """Top-down: the targets where the ball meets them, the same placement the game uses."""
        c = self.tableView
        c.delete("all")
        m = self.meta()
        s, ox, oy = 0.5, (self.PW - 240 * 0.5) / 2, -14
        X = lambda x: ox + x * s
        Y = lambda y: oy + (y - 10) * s
        c.create_rectangle(X(16), Y(40), X(224), Y(420), outline="#6a5a48", fill="#3a3028")
        c.create_line(X(78), Y(390), X(110), Y(404), fill="#e0e0e0", width=3)    # flippers
        c.create_line(X(162), Y(390), X(130), Y(404), fill="#e0e0e0", width=3)
        aspect = self.img.width / max(1, self.img.height)
        H = float(m.get("height", 80)) * 1.5
        W = H * aspect
        if W > 150:
            H *= 150 / W
            W = 150
        D, bx, by = H * 0.4, 112.0, 212.0
        c.create_rectangle(X(bx - W / 2), Y(by - D), X(bx + W / 2), Y(by), outline="#8a7a9a", dash=(4, 3))
        mv = float(m.get("move", 0))
        if mv > 0:
            c.create_line(X(bx - 22), Y(by + 8), X(bx + 22), Y(by + 8), fill="#8a7a9a", arrow="both")
        pts = []
        for i, h in enumerate(m["hits"]):
            u, v = h["x"] / self.img.width, h["y"] / self.img.height
            x, y = bx + (u - 0.5) * W, by - (1 - v) * D
            r = max(4.5, h["r"] / self.img.width * W * 0.8)
            col = ROLE_COL.get(h.get("role", "core"), "#fff")
            c.create_oval(X(x - r), Y(y - r), X(x + r), Y(y + r), outline=col, width=3 if i == self.sel else 2)
            pts.append((x, y, r))
        # gaps the ball (12.6 px across) cannot get through
        tight = 0
        for i in range(len(pts)):
            for j in range(i + 1, len(pts)):
                (x1, y1, r1), (x2, y2, r2) = pts[i], pts[j]
                gap = math.hypot(x2 - x1, y2 - y1) - r1 - r2
                if 0 < gap < 12.6:
                    tight += 1
                    c.create_line(X(x1), Y(y1), X(x2), Y(y2), fill="#ff4040", dash=(2, 2))
        c.create_oval(X(214), Y(400), X(214 + 12.6), Y(412.6), outline="#cccccc")
        c.create_text(X(212), Y(406), text="ball", fill="#aaa", anchor="e", font=("TkDefaultFont", 8))
        if tight:
            c.create_text(6, 8, text=f"{tight} gap(s) too narrow for the ball (red)", fill="#ff6060", anchor="nw", font=("TkDefaultFont", 8))

    # ---- out ----
    def pmi(self, i):
        b = self.boss[i]
        return make_boss_art.pmi_bytes(make_boss_art.convert(b["png"], b["meta"]))

    def apply_live(self):
        try:
            data = self.pmi(self.cur)
            self.studio.eng.L.pm_boss_load(self.cur, data, len(data))
        except Exception as e:  # noqa: BLE001
            self.studio.status(f"Boss art: {e}")

    def try_it(self):
        for i in range(4):
            data = self.pmi(i)
            self.studio.eng.L.pm_boss_load(i, data, len(data))
        self.studio.eng.L.pm_set_floor(3 * (self.cur + 1))
        self.studio.start_table(7)
        self.studio.eng.L.pm_set_floor(-1)
        self.studio.status("THE TOWER, on this boss's floor. Click the game view, then play.")

    def to_sd(self):
        d = filedialog.askdirectory(title="Pick the SD card (its top folder)")
        if not d:
            return
        out = os.path.join(d, "pinmantis", "art")
        os.makedirs(out, exist_ok=True)
        for i in range(4):
            with open(os.path.join(out, f"boss{i + 1}.pmi"), "wb") as f:
                f.write(self.pmi(i))
        self.studio.status(f"Wrote boss1.pmi .. boss4.pmi to {out}. Put the card in the Core2 and restart it.")

    def to_project(self):
        if not messagebox.askyesno("Built-in art", "Replace the built-in boss art in the project with these four?"):
            return
        import shutil
        for i, b in enumerate(self.boss):
            dst = os.path.join(ROOT, "tools", "art", "bosses", f"boss{i + 1}_{BOSS_SLUGS[i]}.png")
            if os.path.abspath(b["png"]) != os.path.abspath(dst):
                shutil.copyfile(b["png"], dst)
                b["png"] = dst
            with open(dst[:-4] + ".json", "w") as f:
                json.dump(b["meta"], f, indent=2)
        make_boss_art.write_header(make_boss_art.load_all())
        self.studio.status("Saved into tools/art/bosses and src/gen/boss_art.h. Build and flash the firmware to make it permanent.")


# ------------------------------------------------------------------------------------------
class Studio:
    def __init__(self, root):
        self.root = root
        root.title("PINMANTIS Tuning Studio")
        self.eng = Engine()
        if not self.eng.ok:
            messagebox.showerror("Engine library", "The engine library could not be built or loaded:\n\n" + self.eng.err +
                                 "\n\nSee tools/studio/README.md. The studio needs it to play and to hear the sounds.")
            root.destroy()
            return
        self.keys = self.eng.keys()
        self.byKey = {k["key"]: k for k in self.keys}
        self.defaults = {k["key"]: k["value"] for k in self.keys}
        self.sliders = {}
        self.player = Player(self.eng.rate)
        self.table = 8
        self.running = True
        self.autoRestart = tk.BooleanVar(value=True)
        self.held = set()
        self.release = {}
        self.restartPending = None
        self.last = time.time()
        self._ui()
        self.start_table(8)
        self.root.after(16, self.tick)

    # ---------------- layout ----------------
    def _ui(self):
        r = self.root
        style = ttk.Style(r)
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        left = ttk.Frame(r, padding=8)
        left.pack(side="left", fill="y")
        right = ttk.Frame(r, padding=(0, 8, 8, 8))
        right.pack(side="left", fill="both", expand=True)

        top = ttk.Frame(left)
        top.pack(fill="x")
        ttk.Label(top, text="Table").pack(side="left")
        self.tableBox = ttk.Combobox(top, values=TABLES, state="readonly", width=24)
        self.tableBox.current(8)
        self.tableBox.bind("<<ComboboxSelected>>", lambda e: self.start_table(self.tableBox.current()))
        self.tableBox.pack(side="left", padx=6)
        ttk.Button(top, text="Restart table", command=lambda: self.start_table(self.table)).pack(side="left")
        self.runBtn = ttk.Button(top, text="Pause", command=self.toggle_run)
        self.runBtn.pack(side="left", padx=6)

        self.small = tk.PhotoImage(width=320, height=240)
        self.big = tk.PhotoImage(width=640, height=480)
        self.view = tk.Label(left, image=self.big, borderwidth=0, takefocus=1)
        self.view.pack(pady=6)
        self.view.bind("<Button-1>", lambda e: (self.view.focus_set(), self.eng.L.pm_touch(e.x // 2, e.y // 2)))
        self.readout = ttk.Label(left, text="", font=("TkFixedFont", 10))
        self.readout.pack(anchor="w")
        ttk.Checkbutton(left, text="Restart the table when a physics setting changes", variable=self.autoRestart).pack(anchor="w", pady=(4, 0))
        ttk.Label(left, justify="left", foreground="#555", text=(
            "Keys (click the view first):\n"
            "  Z or Left Shift   left flipper        / or Right Shift   right flipper\n"
            "  Space or Enter    plunger / drop the ball (hold to pull, tap = quick)\n"
            "  Arrow keys        tilt (labyrinth)    Q / W / E   shove left / up / right\n"
            "  Click the view    touch the screen (menus, pause)")).pack(anchor="w", pady=4)
        live = "Live game sound: on" if self.player.live else "Live game sound: off (pip install sounddevice). Previews still play."
        ttk.Label(left, text=live, foreground="#555").pack(anchor="w")

        nb = ttk.Notebook(right)
        nb.pack(fill="both", expand=True)
        self.nb = nb
        for title, groups in PHYS_TABS:
            sc = Scroll(nb)
            nb.add(sc, text=title)
            for g in groups:
                self._group(sc.inner, g)
        self.tableTab = Scroll(nb)
        nb.add(self.tableTab, text="This table")
        self.soundTab = ttk.Frame(nb, padding=6)
        nb.add(self.soundTab, text="Sound")
        self._sound_tab()
        self.bossTab = ttk.Frame(nb, padding=6)
        nb.add(self.bossTab, text="Boss art")
        self.boss = BossArtTab(self.bossTab, self)
        self.fileTab = ttk.Frame(nb, padding=8)
        nb.add(self.fileTab, text="Save / load")
        self._file_tab()
        self.statusVar = tk.StringVar(value="Hover a setting to see what it does.")
        ttk.Label(right, textvariable=self.statusVar, foreground="#444", wraplength=560).pack(fill="x", pady=(6, 0))

        for seq in ("<KeyPress>", "<KeyRelease>"):
            r.bind_all(seq, self._key)

    def _group(self, parent, g, title=None):
        keys = [k for k in self.keys if k["key"].split(".")[0] == g]
        if not keys:
            return
        box = ttk.LabelFrame(parent, text=title or GROUP_TITLE.get(g, g), padding=6)
        box.pack(fill="x", pady=4, padx=2)
        for k in keys:
            self.sliders.setdefault(k["key"], []).append(Slider(box, self, k))

    def _fill_table_tab(self):
        for w in self.tableTab.inner.winfo_children():
            w.destroy()
        for k in list(self.sliders):
            self.sliders[k] = [s for s in self.sliders[k] if s.name.winfo_exists()]
        groups = TABLE_GROUPS.get(self.table, [])
        ttk.Label(self.tableTab.inner, text=TABLES[self.table], font=("TkDefaultFont", 12, "bold")).pack(anchor="w", pady=(2, 6))
        if not groups:
            ttk.Label(self.tableTab.inner, text="This table uses the shared Ball / Flippers / Materials / Camera settings.\n"
                      "Its sound is on the Sound tab.", foreground="#555").pack(anchor="w")
        for g in groups:
            self._group(self.tableTab.inner, g)

    def _sound_tab(self):
        f = self.soundTab
        top = ttk.Frame(f)
        top.pack(fill="x")
        ttk.Label(top, text="Table voice").pack(side="left")
        self.voiceBox = ttk.Combobox(top, values=VOICE_LABEL, state="readonly", width=22)
        self.voiceBox.current(0)
        self.voiceBox.bind("<<ComboboxSelected>>", lambda e: self._fill_voice())
        self.voiceBox.pack(side="left", padx=6)
        ttk.Label(top, text="Instrument").pack(side="left", padx=(10, 0))
        self.instBox = ttk.Combobox(top, values=[INST_LABEL[i] for i in INSTS], state="readonly", width=26)
        self.instBox.bind("<<ComboboxSelected>>", lambda e: self._pick_inst())
        self.instBox.pack(side="left", padx=6)

        aud = ttk.LabelFrame(f, text="Listen (on this voice)", padding=6)
        aud.pack(fill="x", pady=6)
        names = [self.eng.L.pm_sound_name(i).decode() for i in range(self.eng.L.pm_sound_count())]
        cols = 4
        for i, n in enumerate(names):
            ttk.Button(aud, text=n.replace("_", " "), command=lambda i=i: self.audition(i)).grid(row=i // cols, column=i % cols, sticky="ew", padx=1, pady=1)
        for c in range(cols):
            aud.columnconfigure(c, weight=1)
        roll = ttk.Frame(aud)
        roll.grid(row=len(names) // cols + 1, column=0, columnspan=cols, sticky="ew", pady=(6, 0))
        ttk.Label(roll, text="Rolling ball").pack(side="left")
        self.rollSurf = ttk.Combobox(roll, values=["wood playfield", "steel shooter lane", "wire ramp"], state="readonly", width=18)
        self.rollSurf.current(0)
        self.rollSurf.pack(side="left", padx=4)
        ttk.Label(roll, text="speed").pack(side="left")
        self.rollSpeed = tk.DoubleVar(value=900)
        ttk.Scale(roll, from_=100, to=2000, variable=self.rollSpeed).pack(side="left", fill="x", expand=True, padx=4)
        ttk.Button(roll, text="Play 2 s", command=self.audition_roll).pack(side="left")
        ttk.Button(roll, text="All jingles", command=self.audition_jingles).pack(side="left", padx=4)

        self.voiceScroll = Scroll(f)
        self.voiceScroll.pack(fill="both", expand=True)
        self._fill_voice()

    def _fill_voice(self):
        for w in self.voiceScroll.inner.winfo_children():
            w.destroy()
        v = VOICES[self.voiceBox.current()]
        inst = INSTS[int(self.eng.L.pm_tune_get(self.byKey[f"voice.{v}.inst"]["i"]))]
        self.instBox.current(INSTS.index(inst))
        self._group(self.voiceScroll.inner, "snd")
        cab = ttk.LabelFrame(self.voiceScroll.inner, text="Cabinet: what answers every hit on this table", padding=6)
        cab.pack(fill="x", pady=4)
        bell = inst == "bell"
        for k in self.keys:
            if not k["key"].startswith(f"voice.{v}."):
                continue
            field = k["key"].split(".")[-1]
            if field == "inst" or (field.startswith(("bell", "harm")) and not bell):
                continue
            self.sliders.setdefault(k["key"], []).append(Slider(cab, self, k, label=field))
        ins = ttk.LabelFrame(self.voiceScroll.inner, text=f"Instrument: {INST_LABEL[inst]} (shared by every table that uses it)", padding=6)
        ins.pack(fill="x", pady=4)
        names = INST_PARAMS[inst]
        for k in self.keys:
            if not k["key"].startswith(f"inst.{inst}."):
                continue
            field = k["key"].split(".")[-1]
            label, lo, hi = field, None, None
            if field.startswith("p"):
                idx = int(field[1:])
                if idx >= len(names):
                    continue
                label = names[idx]
                for tag, rng in PARAM_RANGE.items():
                    if tag in label:
                        lo, hi = rng
                        break
                else:
                    lo, hi = 0, max(1.0, k["value"] * 3)
            self.sliders.setdefault(k["key"], []).append(Slider(ins, self, k, label=label, lo=lo, hi=hi))

    def _pick_inst(self):
        v = VOICES[self.voiceBox.current()]
        k = self.byKey[f"voice.{v}.inst"]
        self.set(k, INSTS.index(INSTS[self.instBox.current()]), commit=True)
        self._fill_voice()

    def _file_tab(self):
        f = self.fileTab
        ttk.Label(f, text="The game reads /pinmantis/tuning.json from the SD card at boot and uses every setting in it.",
                  wraplength=520).pack(anchor="w")
        b = ttk.Frame(f)
        b.pack(fill="x", pady=8)
        ttk.Button(b, text="Write tuning.json to SD card...", command=self.save_sd).pack(side="left")
        ttk.Button(b, text="Save changes as...", command=lambda: self.save(False)).pack(side="left", padx=6)
        ttk.Button(b, text="Save every setting as...", command=lambda: self.save(True)).pack(side="left")
        b2 = ttk.Frame(f)
        b2.pack(fill="x")
        ttk.Button(b2, text="Load a tuning file...", command=self.load).pack(side="left")
        ttk.Button(b2, text="Copy changes", command=self.copy).pack(side="left", padx=6)
        ttk.Button(b2, text="Reset everything", command=self.reset_all).pack(side="left")
        ttk.Label(f, text="Changes from the built-in defaults (this is what you send back to make them the new defaults):").pack(anchor="w", pady=(12, 2))
        self.diffText = tk.Text(f, height=24, width=70, font=("TkFixedFont", 9))
        self.diffText.pack(fill="both", expand=True)
        self._update_diff()

    # ---------------- tuning ----------------
    def status(self, t):
        self.statusVar.set(t)

    def set(self, k, v, commit):
        self.eng.L.pm_tune_set(k["i"], float(v))
        v = self.eng.L.pm_tune_get(k["i"])
        for s in self.sliders.get(k["key"], []):
            if s.name.winfo_exists() and abs(s.var.get() - v) > 1e-9:
                s.show(v)
        g = k["key"].split(".")[0]
        if g in ("voice", "inst"):
            self.eng.L.pm_refresh_voice()
        if commit:
            self.committed(k)

    def committed(self, k):
        self._update_diff()
        g = k["key"].split(".")[0]
        if g not in LIVE_GROUPS and self.autoRestart.get():
            if self.restartPending:
                self.root.after_cancel(self.restartPending)
            self.restartPending = self.root.after(250, lambda: self.start_table(self.table))

    def changes(self):
        out = {}
        for k in self.keys:
            v = self.eng.L.pm_tune_get(k["i"])
            d = self.defaults[k["key"]]
            if abs(v - d) > 1e-6 * max(1.0, abs(d)):
                out[k["key"]] = round(v, 6) if not k["isint"] else int(round(v))
        return out

    def everything(self):
        return {k["key"]: (round(self.eng.L.pm_tune_get(k["i"]), 6) if not k["isint"] else int(round(self.eng.L.pm_tune_get(k["i"]))))
                for k in self.keys}

    def _update_diff(self):
        if not hasattr(self, "diffText"):
            return
        self.diffText.delete("1.0", "end")
        ch = self.changes()
        self.diffText.insert("1.0", json.dumps(ch, indent=2) if ch else "(no changes yet)")

    def refresh_all(self):
        for key, lst in self.sliders.items():
            v = self.eng.L.pm_tune_get(self.byKey[key]["i"])
            for s in lst:
                if s.name.winfo_exists():
                    s.show(v)
        self.eng.L.pm_refresh_voice()
        self._update_diff()

    def save(self, everything):
        p = filedialog.asksaveasfilename(defaultextension=".json", initialfile="tuning.json", filetypes=[("JSON", "*.json")])
        if p:
            with open(p, "w") as f:
                json.dump(self.everything() if everything else self.changes(), f, indent=2)
            self.status(f"Saved {p}")

    def save_sd(self):
        d = filedialog.askdirectory(title="Pick the SD card (its top folder)")
        if not d:
            return
        os.makedirs(os.path.join(d, "pinmantis"), exist_ok=True)
        p = os.path.join(d, "pinmantis", "tuning.json")
        with open(p, "w") as f:
            json.dump(self.changes(), f, indent=2)
        self.status(f"Wrote {p}. Put the card in the Core2 and restart it.")

    def load(self):
        p = filedialog.askopenfilename(filetypes=[("JSON", "*.json"), ("All", "*.*")])
        if not p:
            return
        with open(p) as f:
            txt = f.read()
        n = self.eng.L.pm_tune_apply(txt.encode())
        self.refresh_all()
        self.status(f"Loaded {n} settings from {os.path.basename(p)}")
        self.start_table(self.table)

    def copy(self):
        self.root.clipboard_clear()
        self.root.clipboard_append(json.dumps(self.changes(), indent=2))
        self.status("Changes copied to the clipboard.")

    def reset_all(self):
        if not messagebox.askyesno("Reset", "Put every setting back to the built-in default?"):
            return
        self.eng.L.pm_tune_apply(json.dumps(self.defaults).encode())
        self.refresh_all()
        self.start_table(self.table)

    # ---------------- sound ----------------
    def audition(self, sid):
        self.player.preview(self.eng.sound(self.voiceBox.current(), sid))

    def audition_roll(self):
        self.player.preview(self.eng.sound(self.voiceBox.current(), 0, 0, self.rollSpeed.get(), self.rollSurf.current())[: self.eng.rate * 4])

    def audition_jingles(self):
        pcm = b""
        gap = b"\0\0" * (self.eng.rate // 3)
        for sid in (23, 19, 20, 21, 22):   # start, short, award, jackpot, game over
            pcm += self.eng.sound(self.voiceBox.current(), sid) + gap
        self.player.preview(pcm)

    # ---------------- play ----------------
    def start_table(self, t):
        self.restartPending = None
        self.table = t
        self.tableBox.current(t)
        self.eng.L.pm_start_table(t)
        self.voiceBox.current(TABLE_VOICE[t])
        self._fill_voice()
        self._fill_table_tab()

    def toggle_run(self):
        self.running = not self.running
        self.runBtn.configure(text="Pause" if self.running else "Run")

    def _key(self, e):
        if isinstance(e.widget, (tk.Entry, ttk.Entry, tk.Text)):
            return
        k = e.keysym.lower()
        if e.type == tk.EventType.KeyPress:
            if k in self.release:
                self.root.after_cancel(self.release.pop(k))
            if k in ("q", "w", "e") and k not in self.held:
                dx, dy = {"q": (-1, -0.3), "w": (0, -1), "e": (1, -0.3)}[k]
                self.eng.L.pm_shove(dx, dy)
            self.held.add(k)
        else:   # debounce key auto-repeat
            self.release[k] = self.root.after(30, lambda k=k: (self.held.discard(k), self.release.pop(k, None)))

    def tick(self):
        now = time.time()
        dt = min(0.05, now - self.last)
        self.last = now
        h = self.held
        if self.running:
            left = int("z" in h or "shift_l" in h)
            right = int("slash" in h or "shift_r" in h or "m" in h)
            b = int("space" in h or "return" in h)
            tx = (0.25 if "right" in h else 0) - (0.25 if "left" in h else 0)
            ty = (0.25 if "down" in h else 0) - (0.25 if "up" in h else 0)
            self.eng.L.pm_step(dt, left, right, b, 0, 0, tx, ty, 1)
            self.player.feed(self.eng.audio())
        else:
            self.eng.audio()
        rgb = self.eng.frame(dt if self.running else 0.0)
        ppm = b"P6 320 240 255\n" + rgb
        try:
            self.small.configure(data=ppm, format="PPM")
        except tk.TclError:
            self.small.configure(data=base64.b64encode(ppm), format="PPM")
        self.big.tk.call(self.big.name, "copy", self.small.name, "-zoom", 2, 2)
        try:
            inf = self.eng.info()
            self.readout.configure(text=f"{TABLES[self.table]}   score {inf['score']}   ball {inf['ball']}   {1 / max(dt, 1e-3):4.0f} fps")
        except Exception:  # noqa: BLE001
            pass
        self.root.after(15, self.tick)


def main():
    root = tk.Tk()
    Studio(root)
    root.mainloop()


if __name__ == "__main__":
    main()
