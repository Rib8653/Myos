#!/usr/bin/env python3
"""Headless QEMU driver for RibOS: boots the kernel, sends keys and mouse
input through the QEMU monitor (and QMP) and saves screenshots.

    tools/qemu-test.py --arch arm64 build/arm64/ribos.img build/arm64/test
    tools/qemu-test.py --arch x86 build/x86/kernel.elf out --script steps.txt
    tools/qemu-test.py --arch arm64 --uefi --devices utm build/arm64/ribos-arm64.iso out

--uefi boots an ISO through UEFI firmware. --devices picks the hardware:
"mmio" (virtio-mmio devices and ramfb, the default), "pci" (virtio-gpu,
keyboard, tablet, network and disk on PCI) or "utm" (what UTM gives an arm64
VM: USB keyboard/tablet on xHCI, virtio-gpu, virtio-net/blk on PCI).

Script lines:  wait <seconds> | desktop (wait until RibOS shows its desktop)
               | keys <text> | key <qemu-key> | move <x> <y>
               | click [x y] | dblclick [x y] | rclick x y | drag x1 y1 x2 y2
               | press x y | release (hold the left button for several moves) | shot <name>
"""
import argparse
import glob
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

KEYMAP = {
    " ": "spc", "\n": "ret", ".": "dot", "-": "minus", "/": "slash", "=": "equal",
    ",": "comma", ";": "semicolon", "'": "apostrophe", "\\": "backslash", "[": "bracket_left",
    "]": "bracket_right", "`": "grave_accent", ":": "shift-semicolon", "+": "shift-equal",
    "*": "shift-8", "_": "shift-minus", "?": "shift-slash", "!": "shift-1", "(": "shift-9",
    ")": "shift-0", '"': "shift-apostrophe", ">": "shift-dot", "<": "shift-comma",
    "~": "shift-grave_accent", "|": "shift-backslash", "{": "shift-bracket_left",
    "}": "shift-bracket_right", "@": "shift-2", "#": "shift-3", "$": "shift-4", "%": "shift-5",
    "^": "shift-6", "&": "shift-7",
}


SCREEN_W, SCREEN_H = 800, 600


class Qemu:
    def __init__(self, kernel, outdir, arch="arm64", nic=None, disk=None, machine="virt",
                 cpu="cortex-a72", extra=(), uefi=False, devices="mmio", no_cd=False):
        self.arch = arch
        self.outdir = outdir
        os.makedirs(outdir, exist_ok=True)
        self.tmp = tempfile.mkdtemp(prefix="ribos-")
        self.uefi = uefi
        self.sock_path = os.path.join(self.tmp, "monitor.sock")
        self.qmp_path = os.path.join(self.tmp, "qmp.sock")
        self.serial = os.path.join(outdir, "serial.log")
        common = ["-display", "none", "-serial", "file:" + self.serial,
                  "-monitor", "unix:%s,server,nowait" % self.sock_path,
                  "-qmp", "unix:%s,server,nowait" % self.qmp_path, "-no-reboot"]
        if arch == "arm64":
            cmd = ["qemu-system-aarch64", "-M", machine, "-cpu", cpu, "-m", "1024" if uefi else "256", "-smp", "4",
                   "-device", "qemu-xhci,id=usb"]
            if uefi:
                code = next(iter(sorted(glob.glob("/usr/share/AAVMF/AAVMF_CODE.fd") +
                                        glob.glob("/usr/share/qemu-efi-aarch64/QEMU_EFI.fd") +
                                        glob.glob("/opt/homebrew/share/qemu/edk2-aarch64-code.fd"))), None)
                if not code:
                    sys.exit("no arm64 UEFI firmware found (install qemu-efi-aarch64)")
                varsfile = os.path.join(self.tmp, "vars.fd")
                with open(varsfile, "wb") as f:
                    f.truncate(os.path.getsize(code))
                cmd += ["-drive", "if=pflash,format=raw,readonly=on,file=" + code,
                        "-drive", "if=pflash,format=raw,file=" + varsfile]
                if not no_cd:
                    cmd += ["-drive", "if=none,id=cd,media=cdrom,readonly=on,file=" + kernel,
                            "-device", "usb-storage,drive=cd,bus=usb.0,bootindex=0"]
            else:
                cmd += ["-kernel", kernel]
            if devices == "pci":
                cmd += ["-device", "virtio-gpu-pci", "-device", "virtio-keyboard-pci",
                        "-device", "virtio-tablet-pci",
                        "-netdev", "user,id=net0", "-device", "virtio-net-pci,netdev=net0"]
                if disk:
                    cmd += ["-drive", "file=%s,if=none,format=raw,id=hd0" % disk,
                            "-device", "virtio-blk-pci,drive=hd0"]
            elif devices == "utm":
                cmd += ["-device", "virtio-gpu-pci", "-device", "usb-kbd,bus=usb.0",
                        "-device", "usb-tablet,bus=usb.0",
                        "-netdev", "user,id=net0", "-device", "virtio-net-pci,netdev=net0"]
                if disk:
                    cmd += ["-drive", "file=%s,if=none,format=raw,id=hd0" % disk,
                            "-device", "virtio-blk-pci,drive=hd0"]
            else:
                cmd += ["-device", "ramfb",
                        "-device", "virtio-keyboard-device", "-device", "virtio-tablet-device",
                        "-netdev", "user,id=net0", "-device", "virtio-net-device,netdev=net0"]
                if disk:
                    cmd += ["-drive", "file=%s,if=none,format=raw,id=hd0" % disk,
                            "-device", "virtio-blk-device,drive=hd0"]
        else:
            cmd = ["qemu-system-i386", "-m", "128", "-vga", "std", "-kernel", kernel,
                   "-nic", "user,model=%s" % (nic or "e1000")]
            if disk:
                cmd += ["-drive", "file=%s,format=raw,if=ide,index=0" % disk]
        self.proc = subprocess.Popen(cmd + common + list(extra))
        for _ in range(100):
            if os.path.exists(self.sock_path) and os.path.exists(self.qmp_path):
                break
            time.sleep(0.05)
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.connect(self.sock_path)
        self.sock.settimeout(2)
        self._read()
        self.qmp = socket.socket(socket.AF_UNIX)
        self.qmp.connect(self.qmp_path)
        self.qmp.settimeout(2)
        self.qmp_file = self.qmp.makefile("rw")
        self.qmp_file.readline()                       # greeting
        self.qmp_cmd("qmp_capabilities")
        self.mx, self.my = None, None

    def qmp_cmd(self, name, **args):
        self.qmp_file.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.qmp_file.flush()
        while True:
            reply = json.loads(self.qmp_file.readline())
            if "return" in reply or "error" in reply:
                return reply

    def input_events(self, events):
        self.qmp_cmd("input-send-event", events=events)

    def _read(self):
        data = b""
        try:
            while not data.endswith(b"(qemu) "):
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                data += chunk
        except socket.timeout:
            pass
        return data.decode(errors="replace")

    def cmd(self, line):
        self.sock.sendall((line + "\n").encode())
        return self._read()

    def key(self, k):
        self.cmd("sendkey " + k)
        time.sleep(0.06)

    def type(self, text):
        for ch in text:
            if ch in KEYMAP:
                self.key(KEYMAP[ch])
            elif ch.isupper():
                self.key("shift-" + ch.lower())
            else:
                self.key(ch)

    def abs_move(self, x, y):
        ax = round(x * 32767 / (SCREEN_W - 1))
        ay = round(y * 32767 / (SCREEN_H - 1))
        self.input_events([{"type": "abs", "data": {"axis": "x", "value": ax}},
                           {"type": "abs", "data": {"axis": "y", "value": ay}}])
        self.mx, self.my = x, y
        time.sleep(0.05)

    def button(self, down, which="left"):
        if self.arch == "arm64":
            self.input_events([{"type": "btn", "data": {"down": down, "button": which}}])
        else:
            self.cmd("mouse_button %d" % ((1 if which == "left" else 2) if down else 0))

    def home(self):
        for _ in range(8):
            self.cmd("mouse_move -200 -200")
            time.sleep(0.02)
        self.mx, self.my = 0, 0
        time.sleep(0.1)

    def move(self, x, y):
        if self.arch == "arm64":
            return self.abs_move(x, y)
        if self.mx is None:
            self.home()
        while (self.mx, self.my) != (x, y):
            dx = max(-8, min(8, x - self.mx))
            dy = max(-8, min(8, y - self.my))
            self.cmd("mouse_move %d %d" % (dx, dy))
            self.mx += dx
            self.my += dy
            time.sleep(0.015)
        time.sleep(0.05)

    def click(self, x=None, y=None, double=False):
        if x is not None:
            self.move(x, y)
        for _ in range(2 if double else 1):
            self.button(True)
            time.sleep(0.05)
            self.button(False)
            time.sleep(0.08)
        time.sleep(0.2)

    def drag(self, x1, y1, x2, y2):
        self.move(x1, y1)
        self.button(True)
        time.sleep(0.05)
        if self.arch == "arm64":       # glide, so programs see the path
            steps = max(abs(x2 - x1), abs(y2 - y1)) // 8 + 1
            for i in range(1, steps + 1):
                self.abs_move(x1 + (x2 - x1) * i // steps, y1 + (y2 - y1) * i // steps)
        else:
            self.move(x2, y2)
        self.button(False)
        time.sleep(0.2)

    def shot(self, name):
        ppm = os.path.join(self.tmp, name + ".ppm")
        self.cmd("screendump " + ppm)
        time.sleep(0.3)
        png = os.path.join(self.outdir, name + ".png")
        try:
            from PIL import Image
            Image.open(ppm).save(png)
        except ImportError:
            shutil.copy(ppm, os.path.join(self.outdir, name + ".ppm"))
        print("screenshot:", png)

    def wait_desktop(self, timeout=180):
        """Wait for the log line printed just before the desktop appears."""
        start = time.time()
        while time.time() - start < timeout:
            try:
                if "Starting the RibOS desktop" in open(self.serial, errors="replace").read():
                    time.sleep(3)           # splash screen fade-out and first paint
                    return
            except OSError:
                pass
            if self.proc.poll() is not None:
                return
            time.sleep(0.5)

    def close(self):
        try:
            self.cmd("quit")
        except OSError:
            pass
        self.proc.wait(timeout=10)
        shutil.rmtree(self.tmp, ignore_errors=True)


# Boot, open the Terminal from Program Manager's Main group and use the network.
DEFAULT_SCRIPT = """
desktop
wait 1
shot 00-start
key t
wait 2
shot 01-desktop
key esc
key ctrl-esc
wait 1
keys terminal
wait 1
key ret
wait 1
keys ipconfig
key ret
keys ping 10.0.2.2 2
key ret
wait 4
shot 02-terminal
"""


def run_script(q, script):
    for line in script.strip().splitlines():
        parts = line.split(None, 1)
        if not parts or parts[0].startswith("#"):
            continue
        op, arg = parts[0], parts[1] if len(parts) > 1 else ""
        if op == "wait":
            time.sleep(float(arg))
        elif op == "desktop":
            q.wait_desktop()
        elif op == "keys":
            q.type(arg)
        elif op == "key":
            q.key(arg)
        elif op == "move":
            q.move(*map(int, arg.split()))
        elif op in ("click", "dblclick"):
            coords = list(map(int, arg.split())) if arg else [None, None]
            q.click(*coords, double=(op == "dblclick"))
        elif op == "drag":
            q.drag(*map(int, arg.split()))
        elif op == "press":
            q.move(*map(int, arg.split()))
            q.button(True)
            time.sleep(0.05)
        elif op == "release":
            q.button(False)
            time.sleep(0.2)
        elif op == "rclick":
            q.move(*map(int, arg.split()))
            q.button(True, "right")
            time.sleep(0.05)
            q.button(False, "right")
            time.sleep(0.2)
        elif op == "shot":
            q.shot(arg)
        else:
            sys.exit("unknown script command: " + line)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("kernel")
    ap.add_argument("outdir")
    ap.add_argument("--script")
    ap.add_argument("--arch", default="arm64", choices=["arm64", "x86"])
    ap.add_argument("--nic")
    ap.add_argument("--disk")
    ap.add_argument("--no-cd", action="store_true", help="--uefi: boot from --disk alone (an installed RibOS)")
    ap.add_argument("--machine", default="virt", help="arm64 machine, e.g. virt,gic-version=3")
    ap.add_argument("--cpu", default="cortex-a72")
    ap.add_argument("--qemu-arg", action="append", default=[], help="extra QEMU argument (repeatable)")
    ap.add_argument("--uefi", action="store_true", help="arm64: boot the given ISO with UEFI firmware")
    ap.add_argument("--devices", default="mmio", choices=["mmio", "pci", "utm"])
    args = ap.parse_args()
    script = open(args.script).read() if args.script else DEFAULT_SCRIPT
    q = Qemu(args.kernel, args.outdir, arch=args.arch, nic=args.nic, disk=args.disk,
             machine=args.machine, cpu=args.cpu, extra=args.qemu_arg, uefi=args.uefi, devices=args.devices,
             no_cd=args.no_cd)
    try:
        run_script(q, script)
    finally:
        q.close()
    log = open(q.serial, errors="replace").read()
    print(log)
    if "Starting the RibOS desktop" not in log or "PANIC" in log:
        sys.exit("FAILED: RibOS did not reach the desktop (see %s)" % q.serial)
    print("PASSED: RibOS reached the desktop")


if __name__ == "__main__":
    main()
