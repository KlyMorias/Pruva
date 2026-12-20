"""Type into Notes with a real virtual keyboard, then compare via mtools.
All USB trials disable i8042. The four controllers can run concurrently.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import random
import shutil
import subprocess
import time

from exchange import SHARE
from install import run
from interact import Desk
from machine import VM, WORK

CONTROLLERS = {
    "xhci": "qemu-xhci",
    "ehci": "usb-ehci",
    "ohci": "pci-ohci",
    "uhci": "piix3-usb-uhci",
}
TR = {
    "ş": "semicolon", "ı": "i", "i": "apostrophe", "ğ": "bracket_left",
    "ü": "bracket_right", "ö": "comma", "ç": "dot", " ": "spc", "\n": "ret",
}


class Keyboard(VM):
    launch = Desk.launch
    text = Desk.text

    def type_burst(self, message, interval):
        for ch in message:
            key = {"type": "qcode", "data": TR.get(ch, ch)}
            for down in (True, False):
                self.call("input-send-event", events=[
                    {"type": "key", "data": {"down": down, "key": key}}
                ])
                time.sleep(interval / 2)


def trial(bus, efi, interval, count):
    name = f'keyburst-{bus}-{"efi" if efi else "bios"}'
    disk = WORK / (name + ".raw")
    shutil.copyfile(WORK / "keyburst-install.raw", disk)
    opts = []
    if bus in CONTROLLERS:
        opts = ["-device", CONTROLLERS[bus] + ",id=host",
                "-device", "usb-kbd,bus=host.0,port=1,id=keyboard"]
    # Repeated keys require correctly observing both the press and release.
    # More than 510 reports also crosses the xHCI link TRB twice.
    keys = "aaaasssseeekkkkk 112233\nışığa doğru çiğ köfte\n"
    rng = random.Random(73)
    alphabet = "abcçdefgğhıijklmnoöprsştuüvyz0123456789   "
    keys = (keys + "".join(rng.choices(alphabet, k=count)))[:count]
    with Keyboard(name, efi=efi, source=None, disk=disk, extra=opts,
                  chipset="q35,i8042=off" if opts else "q35") as v:
        log = v.wait("graphics ready", 60)
        if opts:
            assert "PS/2 keyboard=1" not in log and "map=1 flags=1" in log, log[-900:]
        else:
            assert "PS/2 keyboard=1" in log
        v.key("meta_l-n", .58)
        v.wait("Window open: Notlar", 8)
        v.key("ctrl-n", .65)
        v.wait("Window open: Notlar arg=9", 8)
        start = time.monotonic()
        v.type_burst(keys, interval)
        elapsed = time.monotonic() - start
        v.shot("typed", .8)
        v.key("ctrl-s", .63)
        v.wait("PruvaFS: saved", 8)
        v.key("alt-f4", .6)
        v.launch("aktar")
        v.key("2", .38)
        v.key("end", .4)
        v.key("ret", .45)
        v.key("ret", .58)
        v.wait("Exchange: exported PRV00001.TXT", 9)
        assert not any(s in v.read() for s in (
            "PANIC", "transfer failed", "endpoint stopped", "completion mismatch"
        ))
    got = subprocess.check_output([
        "mtype", "-i", f"{disk}@@{SHARE}", "::/PRV00001.TXT"
    ])
    assert got == keys.encode(), (name, len(keys), len(got.decode()), keys, got.decode())
    print("PASS", name, count, "characters", len(got), "bytes",
          f"{elapsed:.2f}s", "verified through FAT", flush=True)
    disk.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bus", choices=[*CONTROLLERS, "ps2"], action="append")
    parser.add_argument("--all", action="store_true", help="BIOS and UEFI")
    parser.add_argument("--reuse", action="store_true", help="use the existing test install")
    parser.add_argument("--jobs", type=int, choices=range(1, 5), default=1)
    parser.add_argument("--ms", type=int, default=48, help="delay per character")
    parser.add_argument("--count", type=int, default=267)
    args = parser.parse_args()
    if not 4 <= args.ms <= 200 or not 1 <= args.count <= 8192:
        parser.error("expected 4..200 ms and 1..8192 characters")
    if not args.reuse:
        run("sata", 192, "keyburst")
    for efi in ([False, True] if args.all else [False]):
        with ThreadPoolExecutor(args.jobs) as pool:
            trials = [pool.submit(trial, bus, efi, args.ms / 1000, args.count)
                      for bus in dict.fromkeys(args.bus or CONTROLLERS)]
            for future in trials:
                future.result()


if __name__ == "__main__":
    main()
