#!/usr/bin/env python3
"""Real evdev input interaction test (QMP input-send-event -> USB HID -> /dev/input).

Boots the MAWAX desktop rootfs in QEMU under Secure Boot OVMF with a USB
keyboard and USB tablet, then drives real Linux evdev input through QMP
(absolute pointer events, buttons/wheel, and keyboard qcodes). Every action is
verified through the desktop's machine-readable `state` serial command:

  - Pointer calibration/remapping (absolute tablet -> 1280x720 logical canvas)
  - Dock clicks (Files, Settings, Calculator)
  - Editable Settings search with real typed keys, Backspace and Enter
  - Settings sidebar category click and slider click + drag (Display brightness)
  - Control Center toggle/slider clicks and drag (brightness + volume)
  - Window title-bar drag and bottom-right corner resize
  - Files wheel scrolling and scrolled-row click mapping
  - Menu-bar dropdown open and action click (View -> Light mode)
  - Calculator pointer keypad clicks (12 + 3 = 15)
  - Right-click context menu -> Terminal
  - Lock screen: serial lock, mouse click does not unlock, wrong typed input
    rejected, typed `unlock` + Enter unlocks, Super+L shortcut locks again
  - Keyboard shortcuts: Super+Space Spotlight typed query + Enter launch,
    Super+, (Settings), Super+W (close), Super+N (new editor document)
  - Editor typing + Enter save (verified on the ext4 image with e2fsck +
    debugfs)
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from qemu_boot_test import (  # noqa: E402
    accel_args,
    detect_ovmf_secboot,
    make_secureboot_vars,
    qemu_executable,
    sha256_file,
    write_text,
)
from qemu_m6a_test import capture_png, run_qemu_stage  # noqa: E402
from qemu_userland_test import GuestConsole  # noqa: E402

REPO_ROOT = SCRIPT_DIR.parent
ARTIFACT_DIR = Path(os.environ.get("MAWAX_ARTIFACT_DIR", str(REPO_ROOT / "build")))
ISO_DEFAULT = ARTIFACT_DIR / "mawax.iso"
ROOTFS_DESKTOP = ARTIFACT_DIR / "mawax-rootfs.ext4"
KEYS_DIR_DEFAULT = Path.home() / ".cache" / "mawax-os" / "build" / "secureboot-keys"

ABS_MAX = 32767
DISP_W = 1280
DISP_H = 720


def log(msg: str) -> None:
    print(f"[mawax-interaction] {msg}", flush=True)


class QmpClient:
    def __init__(self, path: Path, timeout: float = 10.0) -> None:
        deadline = time.monotonic() + timeout
        last_error: OSError | None = None
        sock: socket.socket | None = None
        while time.monotonic() < deadline:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                s.connect(str(path))
                sock = s
                break
            except OSError as exc:
                last_error = exc
                s.close()
                time.sleep(0.05)
        if sock is None:
            raise RuntimeError(f"could not connect to QMP socket {path}: {last_error}")
        self.sock = sock
        self.sock.settimeout(timeout)
        self.file = self.sock.makefile("rwb")
        self.next_id = 0
        greeting = self._read()
        if "QMP" not in greeting:
            raise RuntimeError(f"unexpected QMP greeting: {greeting!r}")
        self.cmd("qmp_capabilities")

    def _read(self) -> dict:
        line = self.file.readline()
        if not line:
            raise RuntimeError("QMP connection closed")
        return json.loads(line.decode("utf-8"))

    def cmd(self, name: str, arguments: dict | None = None):
        self.next_id += 1
        msg: dict[str, object] = {"execute": name, "id": self.next_id}
        if arguments is not None:
            msg["arguments"] = arguments
        self.file.write((json.dumps(msg) + "\n").encode("utf-8"))
        self.file.flush()
        while True:
            resp = self._read()
            if resp.get("id") != self.next_id:
                continue  # async event
            if "error" in resp:
                raise RuntimeError(f"QMP {name} failed: {resp['error']}")
            return resp.get("return")

    def events(self, events: list[dict]) -> None:
        self.cmd("input-send-event", {"events": events})

    def close(self) -> None:
        try:
            self.file.close()
        finally:
            self.sock.close()


def abs_value(px: int, span: int) -> int:
    if px <= 0:
        return 0
    if px >= span - 1:
        return ABS_MAX
    return int(round(px * ABS_MAX / (span - 1)))


def abs_events(x: int, y: int) -> list[dict]:
    return [
        {"type": "abs", "data": {"axis": "x", "value": abs_value(x, DISP_W)}},
        {"type": "abs", "data": {"axis": "y", "value": abs_value(y, DISP_H)}},
    ]


def move(q: QmpClient, x: int, y: int, settle: float = 0.09) -> None:
    q.events(abs_events(x, y))
    time.sleep(settle)


def button(q: QmpClient, name: str, down: bool, settle: float = 0.06) -> None:
    q.events([{"type": "btn", "data": {"down": down, "button": name}}])
    time.sleep(settle)


def click(q: QmpClient, x: int, y: int, name: str = "left") -> None:
    move(q, x, y, 0.09)
    button(q, name, True, 0.07)
    button(q, name, False, 0.10)


def drag(q: QmpClient, x1: int, y1: int, x2: int, y2: int, steps: int = 5) -> None:
    move(q, x1, y1, 0.09)
    button(q, "left", True, 0.08)
    for i in range(1, steps + 1):
        x = int(round(x1 + (x2 - x1) * i / steps))
        y = int(round(y1 + (y2 - y1) * i / steps))
        move(q, x, y, 0.06)
    button(q, "left", False, 0.12)


def wheel(q: QmpClient, up: bool = True, notches: int = 1) -> None:
    name = "wheel-up" if up else "wheel-down"
    for _ in range(notches):
        button(q, name, True, 0.05)
        button(q, name, False, 0.07)


QKEY = {" ": "spc", "\n": "ret", ".": "dot", ",": "comma", "-": "minus", "/": "slash"}


def qkey(ch: str) -> str:
    if ch in QKEY:
        return QKEY[ch]
    if ch.isalpha():
        return ch.lower()
    if ch.isdigit():
        return ch
    raise ValueError(f"unsupported test character: {ch!r}")


def key_event(code: str, down: bool) -> dict:
    return {"type": "key", "data": {"down": down, "key": {"type": "qcode", "data": code}}}


def key_down(q: QmpClient, code: str, settle: float = 0.05) -> None:
    q.events([key_event(code, True)])
    time.sleep(settle)


def key_up(q: QmpClient, code: str, settle: float = 0.05) -> None:
    q.events([key_event(code, False)])
    time.sleep(settle)


def tap(q: QmpClient, code: str, settle: float = 0.08) -> None:
    key_down(q, code, 0.04)
    key_up(q, code, settle)


def type_text(q: QmpClient, text: str, interval: float = 0.10) -> None:
    for ch in text:
        tap(q, qkey(ch), interval)


def chord(q: QmpClient, mod: str, key: str) -> None:
    key_down(q, mod, 0.06)
    key_down(q, key, 0.07)
    key_up(q, key, 0.05)
    key_up(q, mod, 0.10)


def get_state(g: GuestConsole) -> dict[str, str]:
    g.send_line("state", label="state")
    g.wait_for("MAWAX-DESKTOP: state ", 15.0, "state-line")
    g.wait_for("\n", 15.0, "state-eol")
    start = g.buffer.rfind("MAWAX-DESKTOP: state ", 0, g.cursor)
    end = g.buffer.find("\n", start)
    line = g.buffer[start:end].rstrip("\r")
    rest = line[len("MAWAX-DESKTOP: state "):]
    last = ""
    m = re.search(r"\blast=(.*)$", rest)
    if m:
        last = m.group(1)
        rest = rest[: m.start()]
    state: dict[str, str] = {}
    for tok in rest.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            state[k] = v
    state["last"] = last
    state["_line"] = line
    return state


def num(state: dict[str, str], key: str, default: int = -9999) -> int:
    try:
        return int(state.get(key, default))
    except (TypeError, ValueError):
        return default


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=ISO_DEFAULT)
    parser.add_argument("--rootfs", type=Path, default=ROOTFS_DESKTOP)
    parser.add_argument(
        "--keys-dir", type=Path,
        default=Path(os.environ.get("MAWAX_KEY_DIR", str(KEYS_DIR_DEFAULT))),
    )
    parser.add_argument("--memory", type=int,
                        default=int(os.environ.get("MAWAX_TEST_MEM", "2048")))
    parser.add_argument("--cpus", type=int, default=2)
    args = parser.parse_args()

    if not args.iso.is_file():
        log(f"FAIL: signed ISO not found: {args.iso}")
        return 2

    result_dir = ARTIFACT_DIR / "artifacts"
    result_dir.mkdir(parents=True, exist_ok=True)
    qemu = qemu_executable()
    ovmf_code, ovmf_vars_template = detect_ovmf_secboot()
    temp_dir = Path(tempfile.mkdtemp(prefix="mawax-interaction-"))
    serial_socket = temp_dir / "serial.sock"
    monitor_socket = temp_dir / "monitor.sock"
    qmp_socket = temp_dir / "qmp.sock"
    vars_fd = temp_dir / "OVMF_VARS.secboot.fd"
    rootfs_copy = temp_dir / "desktop-rootfs.ext4"
    started = time.monotonic()
    checks: list[dict[str, object]] = []
    shots: dict[str, object] = {}
    failure_reasons: list[str] = []

    def check(name: str, cond: bool, detail: object = "") -> bool:
        ok = bool(cond)
        checks.append({"name": name, "ok": ok, "detail": str(detail)})
        if not ok:
            log(f"FAIL {name}: {detail}")
        else:
            log(f"ok   {name}")
        return ok

    cmd = [
        qemu,
        "-name", "MAWAX OS real input interaction test",
        "-machine", "q35",
        *accel_args(),
        "-m", str(args.memory),
        "-smp", str(args.cpus),
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-drive", f"file={rootfs_copy},if=none,id=mawax-root,format=raw,cache=writeback",
        "-device", "virtio-blk-pci,drive=mawax-root",
        "-cdrom", str(args.iso.resolve()),
        "-boot", "d",
        "-device", "VGA,edid=on,xres=1280,yres=720",
        "-nic", "none",
        "-display", "none",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-device", "usb-tablet,bus=xhci.0",
        "-serial", f"unix:{serial_socket},server=on,wait=off",
        "-monitor", f"unix:{monitor_socket},server=on,wait=off",
        "-qmp", f"unix:{qmp_socket},server=on,wait=off",
    ]

    serial_holder: list[str] = []
    stage_error: list[BaseException] = []
    try:
        shutil.copyfile(args.rootfs, rootfs_copy)
        make_secureboot_vars(vars_fd, Path(ovmf_vars_template), args.keys_dir.resolve())

        def stage_fn(g: GuestConsole) -> None:
            q: QmpClient | None = None
            try:
                g.wait_for("mawax login: ", 120.0, "login")
                g.send_line("mawax", label="user")
                g.wait_for("Password: ", 30.0, "pass-prompt")
                g.send_line("mawax-user", secret=True, label="pass")
                g.wait_for("MAWAX-DESKTOP: compositor ready", 30.0, "ready")

                q = QmpClient(qmp_socket)
                run_interactions(g, q)
            except BaseException as exc:
                stage_error.append(exc)
            finally:
                if q is not None:
                    q.close()
                g.send_line("q", label="quit")
                try:
                    g.wait_for("MAWAX-DESKTOP: exit", 30.0, "exit")
                except Exception as exc:  # keep evidence even on failure
                    log(f"warning: quit wait failed: {exc}")
                serial_holder.append(g.buffer)

        def run_interactions(g: GuestConsole, q: QmpClient) -> None:
            # --- A. Pointer calibration (abs tablet -> 1280x720 canvas) -----
            s0 = get_state(g)
            check("boot: clean desktop", s0["app"] == "none" and s0["locked"] == "0", s0["_line"])
            frame0 = num(s0, "frame")
            move(q, 100, 100)
            s = get_state(g)
            check("pointer: abs x calibration", abs(num(s, "px") - 100) <= 2, f"px={s.get('px')} py={s.get('py')}")
            check("pointer: abs y calibration", abs(num(s, "py") - 100) <= 2, f"px={s.get('px')} py={s.get('py')}")
            check("pointer: motion increments frame", num(s, "frame") > frame0, f"{frame0} -> {s.get('frame')}")

            # --- B. Dock clicks --------------------------------------------
            click(q, 456, 678)
            s = get_state(g)
            check("dock: Files", s["app"] == "files" and s["last"] == "Files", s["_line"])
            click(q, 528, 678)
            s = get_state(g)
            check("dock: Terminal", s["app"] == "terminal" and s["last"] == "Terminal", s["_line"])
            click(q, 600, 678)
            s = get_state(g)
            check("dock: Settings", s["app"] == "settings" and s["last"] == "System Settings", s["_line"])

            # --- C. Settings search: real keyboard typing -------------------
            click(q, 342, 108)
            s = get_state(g)
            check("settings: search focus on click", s["focus"] == "1" and s["last"] == "SEARCH FOCUS", s["_line"])
            type_text(q, "wifi")
            s = get_state(g)
            check("settings: typed search query", s["search"] == "wifi" and s["last"] == "SEARCH EDITED", s["_line"])
            tap(q, "ret")
            s = get_state(g)
            check("settings: Enter selects filtered category",
                  s["cat"] == "1" and s["focus"] == "0" and s["last"] == "SETTINGS SEARCH", s["_line"])
            # Re-focus, clear with Backspace x4, Enter returns to Appearance.
            click(q, 342, 108)
            for _ in range(4):
                tap(q, "backspace")
            s = get_state(g)
            check("settings: Backspace clears search", s["search"] == "-", s["_line"])
            tap(q, "ret")
            s = get_state(g)
            check("settings: empty search Enter -> Appearance", s["cat"] == "0" and s["focus"] == "0", s["_line"])

            # --- D. Settings Display category click + brightness sliders ----
            click(q, 342, 369)
            s = get_state(g)
            check("settings: Display category click", s["cat"] == "4" and s["last"] == "SETTINGS CATEGORY", s["_line"])
            click(q, 924, 215)  # 64% of slider track (824..978)
            s = get_state(g)
            b1 = num(s, "brightness")
            check("settings: brightness click slider", 60 <= b1 <= 68 and s["last"] == "BRIGHTNESS", s["_line"])
            drag(q, 854, 215, 962, 215)  # 19% -> 89%
            s = get_state(g)
            b2 = num(s, "brightness")
            check("settings: brightness drag slider", 86 <= b2 <= 92 and s["last"] == "BRIGHTNESS", s["_line"])
            shots["m14-interaction-settings"] = capture_png(
                monitor_socket, temp_dir, result_dir, "m14-interaction-settings"
            )

            # --- E. Settings Sound category + volume slider ------------------
            click(q, 342, 407)
            s = get_state(g)
            check("settings: Sound category click", s["cat"] == "5" and s["last"] == "SETTINGS CATEGORY", s["_line"])
            click(q, 901, 160)  # 50% of volume track
            s = get_state(g)
            v1 = num(s, "volume")
            check("settings: volume click slider", 47 <= v1 <= 53 and s["last"] == "VOLUME", s["_line"])

            # --- F. Control Center open/toggles/sliders ----------------------
            click(q, 1060, 14)
            s = get_state(g)
            check("cc: status item opens Control Center", s["cc"] == "1" and s["last"] == "CONTROL CENTER OPEN", s["_line"])
            click(q, 1100, 70)
            s = get_state(g)
            check("cc: Wi-Fi toggle click", s["last"] in ("WIFI ON", "WIFI OFF"), s["_line"])
            wifi_first = s["last"]
            click(q, 1100, 70)
            s = get_state(g)
            check("cc: Wi-Fi toggles back", s["last"] != wifi_first and s["last"] in ("WIFI ON", "WIFI OFF"), s["_line"])
            click(q, 1146, 276)  # CC brightness 50%
            s = get_state(g)
            bc = num(s, "brightness")
            check("cc: brightness click slider", 47 <= bc <= 53 and s["last"] == "BRIGHTNESS", s["_line"])
            drag(q, 1086, 350, 1196, 350)  # CC volume 20% -> 75%
            s = get_state(g)
            vc = num(s, "volume")
            check("cc: volume drag slider", 72 <= vc <= 78 and s["last"] == "VOLUME", s["_line"])
            click(q, 80, 300)  # outside CC closes it
            s = get_state(g)
            check("cc: outside click closes", s["cc"] == "0", s["_line"])

            # --- G. Window drag + corner resize ------------------------------
            drag(q, 642, 64, 742, 144)
            s = get_state(g)
            check("window: title-bar drag moves window",
                  abs(num(s, "winx") - 342) <= 2 and abs(num(s, "winy") - 124) <= 2,
                  f"win={s.get('winx')},{s.get('winy')} {s.get('winw')}x{s.get('winh')}")
            drag(q, 1108, 680, 1168, 692)
            s = get_state(g)
            check("window: corner drag resizes window",
                  abs(num(s, "winw") - 826) <= 2 and abs(num(s, "winh") - 568) <= 2,
                  f"win={s.get('winx')},{s.get('winy')} {s.get('winw')}x{s.get('winh')}")

            # --- H. Files wheel scroll + scrolled row click ------------------
            click(q, 456, 678)
            s = get_state(g)
            check("dock: Files after move", s["app"] == "files", s["_line"])
            g.send_line("cd /etc/mawax", label="cd-etc-mawax")
            g.wait_for("app=files", 15.0, "files-etc")
            g.wait_for("last=FILES DIR UPDATED", 15.0, "files-etc-last")
            s = get_state(g)
            check("files: directory listing has scrollable rows", s["app"] == "files" and num(s, "filecount") > 8, s["_line"])
            move(q, 700, 400)
            wheel(q, up=True, notches=1)
            s = get_state(g)
            check("files: wheel-up scrolls list (natural)", num(s, "scroll") >= 1, f"scroll={s.get('scroll')} {s['_line']}")
            scroll_now = num(s, "scroll")
            click(q, 700, 243)  # first visible row after scroll
            s = get_state(g)
            if s["last"] == "OPENED FOLDER":
                check("files: scrolled row click opens folder", True, s["_line"])
            else:
                check("files: scrolled row click maps scrolled row",
                      s["last"] == "OPENED FILE" and num(s, "filesel") == scroll_now + 1,
                      f"scroll_now={scroll_now} {s['_line']}")

            # --- I. Right-click context menu -> Terminal ---------------------
            # Move to empty desktop first, then right-click at that position.
            move(q, 120, 300)
            button(q, "right", True, 0.07)
            button(q, "right", False, 0.10)
            s = get_state(g)
            check("context: right click opens menu", s["ctx"] == "1" and s["last"] == "CONTEXT MENU", s["_line"])
            click(q, 170, 349)  # row 1 = Terminal
            s = get_state(g)
            check("context: Terminal item activates", s["ctx"] == "0" and s["app"] == "terminal" and s["last"] == "Terminal", s["_line"])

            # --- J. Menu-bar dropdown click (View -> Light) ------------------
            click(q, 290, 14)
            s = get_state(g)
            check("menu: View opens dropdown", s["menu"] == "4", s["_line"])
            click(q, 320, 48)
            s = get_state(g)
            check("menu: Light action click works", s["menu"] == "0" and s["mode"] == "light" and s["last"] == "MENU ACTION", s["_line"])

            # --- K. Calculator keypad clicks: 1 + 2 = 3? use 12 + 3 = 15 ----
            click(q, 744, 678)  # dock slot 4 = Calculator
            s = get_state(g)
            check("dock: Calculator", s["app"] == "calc" and s["last"] == "Calculator", s["_line"])
            # Geometry is still win 342,124 826x568; keypad origin 378,332; cells 92x66
            click(q, 424, 497)  # '1' (row 2 col 0)
            click(q, 516, 497)  # '2' (row 2 col 1)
            click(q, 700, 563)  # '+' (row 3 col 3)
            click(q, 608, 497)  # '3' (row 2 col 2)
            click(q, 608, 563)  # '=' (row 3 col 2)
            s = get_state(g)
            check("calc: pointer keypad evaluates 12+3=15", s["calc"] == "15", f"calc={s.get('calc')} expr={s.get('calcexpr')} {s['_line']}")

            # --- L. Lock screen: click cannot unlock, keyboard can -----------
            g.send_line("l", label="lock")
            g.wait_for("last=SESSION LOCKED", 15.0, "locked")
            s = get_state(g)
            check("lock: serial lock state", s["locked"] == "1", s["_line"])
            click(q, 640, 360)
            s = get_state(g)
            check("lock: mouse click does not unlock", s["locked"] == "1" and s["last"] == "LOCKED", s["_line"])
            type_text(q, "abc")
            tap(q, "ret")
            s = get_state(g)
            check("lock: wrong typed input rejected", s["locked"] == "1" and s["last"] == "LOCKED", s["_line"])
            type_text(q, "unlock")
            tap(q, "ret")
            s = get_state(g)
            check("lock: typed unlock+Enter unlocks", s["locked"] == "0" and s["last"] == "SESSION UNLOCKED", s["_line"])

            # --- M. Keyboard shortcut: Super+L locks, typed unlock -----------
            chord(q, "meta_l", "l")
            s = get_state(g)
            check("shortcut: Super+L locks", s["locked"] == "1" and s["last"] == "SESSION LOCKED", s["_line"])
            type_text(q, "unlock")
            tap(q, "ret")
            s = get_state(g)
            check("lock: second keyboard unlock", s["locked"] == "0", s["_line"])

            # --- N. Super+Space Spotlight typed query + Enter ---------------
            chord(q, "meta_l", "spc")
            s = get_state(g)
            check("shortcut: Super+Space opens Spotlight", s["spot"] == "1" and s["last"] == "SPOTLIGHT OPEN", s["_line"])
            type_text(q, "calc")
            s = get_state(g)
            check("spotlight: typed query updates", s["spotq"] == "calc", s["_line"])
            tap(q, "ret")
            s = get_state(g)
            check("spotlight: Enter launches Calculator", s["spot"] == "0" and s["app"] == "calc" and s["last"] == "Calculator", s["_line"])

            # --- O. Super+, Settings and Super+W close -----------------------
            chord(q, "meta_l", "comma")
            s = get_state(g)
            check("shortcut: Super+, opens Settings", s["app"] == "settings" and s["cat"] == "0" and s["last"] == "System Settings", s["_line"])
            chord(q, "meta_l", "w")
            s = get_state(g)
            check("shortcut: Super+W closes window", s["app"] == "none" and s["last"] == "WINDOW CLOSED", s["_line"])

            # --- P. Super+N editor, typed text, Enter save -------------------
            chord(q, "meta_l", "n")
            s = get_state(g)
            check("shortcut: Super+N opens new editor doc", s["app"] == "editor" and s["last"] == "NEW DOCUMENT", s["_line"])
            type_text(q, "hello")
            s = get_state(g)
            check("editor: typed text received", num(s, "editlen") == 5, f"editlen={s.get('editlen')} {s['_line']}")
            tap(q, "ret")
            s = get_state(g)
            check("editor: Enter saves file", s["last"] == "FILE SAVED", s["_line"])

        serial_log, _ = run_qemu_stage(
            cmd, serial_socket, monitor_socket, temp_dir / "qemu.log", stage_fn
        )
        if stage_error:
            failure_reasons.append(f"stage exception: {stage_error[0]!r}")
        if serial_holder:
            serial_log = serial_holder[-1]
        write_text(result_dir / "m14-interaction-serial.log", serial_log)

        # Verify the editor save reached the persistent ext4 image.
        # Replay the guest ext4 journal first: QEMU is stopped right after the
        # save, before the guest's 5-second commit timer, so the new directory
        # entry/datablock may still be sitting in the journal.
        if not stage_error:
            try:
                fsck = subprocess.run(
                    ["e2fsck", "-fy", str(rootfs_copy)],
                    capture_output=True, text=True, timeout=60,
                )
                dbg = subprocess.run(
                    ["debugfs", "-R", "cat /home/mawax/Untitled.txt", str(rootfs_copy)],
                    capture_output=True, text=True, timeout=20,
                )
                ls = subprocess.run(
                    ["debugfs", "-R", "ls -l /home/mawax", str(rootfs_copy)],
                    capture_output=True, text=True, timeout=20,
                )
                saved = dbg.stdout.strip()
                check("editor: file persisted on ext4", saved == "hello",
                      f"content={saved!r} stderr={dbg.stderr.strip()[:120]} "
                      f"ls={ls.stdout.strip()[:300]!r} fsck_rc={fsck.returncode} "
                      f"fsck={fsck.stdout.strip()[-240:]!r}")
            except Exception as exc:
                check("editor: file persisted on ext4", False, str(exc))

        for bad in ("Kernel panic", "not syncing", "MAWAX BOOT FAILED"):
            if bad in serial_log:
                failure_reasons.append(f"unexpected failure text: {bad!r}")

        render_ms = [int(v) for v in re.findall(r"render_ms=(\d+)", serial_log)]
        failed_checks = [c for c in checks if not c["ok"]]
        for c in failed_checks:
            failure_reasons.append(f"{c['name']}: {c['detail']}")
        passed = not failure_reasons
        elapsed = round(time.monotonic() - started, 2)
        report = {
            "test": "MAWAX OS real evdev input interaction (QMP -> USB HID -> /dev/input)",
            "passed": passed,
            "elapsed_seconds": elapsed,
            "iso_sha256": sha256_file(args.iso),
            "checks_total": len(checks),
            "checks_failed": len(failed_checks),
            "checks": checks,
            "screenshots": shots,
            "render_ms_max": max(render_ms) if render_ms else None,
            "failure_reasons": failure_reasons,
        }
        write_text(result_dir / "m14-interaction-test.json", json.dumps(report, indent=2) + "\n")
        if passed:
            log(f"PASS: {len(checks)} real-input checks passed in {elapsed}s")
            return 0
        log(f"FAIL: {len(failed_checks)}/{len(checks)} checks failed")
        for reason in failure_reasons:
            log(f"  - {reason}")
        return 1
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
