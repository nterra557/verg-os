"""What the TPM will have recorded by the time the next start asks for the
disk, worked out from the files that start will use.

A TPM key with no PIN is only as good as what it is tied to. Secure Boot's
state (PCR 7) is the same for any system that starts with Debian's signed
loader, a USB stick included, so that key is tied to the loader, the kernel,
its command line and the start-up image too (PCRs 4 and 9). Those change
with updates. So each start leaves a recipe: which file each entry in the
TPM's log came from. Following it again after an update gives the values
the next start will have, and the key is sealed to them before the restart.
"""

from __future__ import annotations

import glob
import hashlib
import os
import re
import struct
import subprocess

LOG = "/sys/kernel/security/tpm0/binary_bios_measurements"
PCRS = "/sys/class/tpm/tpm0/pcr-sha256"
GRUB_CFG = "/boot/grub/grub.cfg"
SHA256 = 0x000B
DIGEST_SIZES = {0x0004: 20, 0x000B: 32, 0x000C: 48, 0x000D: 64, 0x0012: 32}
TIED = (4, 9)


class Unknown(Exception):
    """This PC's start can't be worked out in advance."""


def current(pcr: int) -> str:
    with open(f"{PCRS}/{pcr}", encoding="ascii") as f:
        return f.read().strip().lower()


def events(path: str = LOG) -> list[tuple[int, bytes, bytes]]:
    """(PCR, SHA-256, data) of each entry, in order."""
    with open(path, "rb") as f:
        log = f.read()
    if len(log) < 32:
        raise Unknown("no TPM log")
    at = 32 + struct.unpack_from("<I", log, 28)[0]
    out = []
    while at + 12 <= len(log):
        pcr, _kind, count = struct.unpack_from("<III", log, at)
        at += 12
        if count > 8:
            raise Unknown("TPM log not understood")
        digests = {}
        for _ in range(count):
            algorithm, = struct.unpack_from("<H", log, at)
            at += 2
            size = DIGEST_SIZES.get(algorithm)
            if size is None:
                raise Unknown("TPM log not understood")
            digests[algorithm] = log[at:at + size]
            at += size
        size, = struct.unpack_from("<I", log, at)
        at += 4
        if SHA256 not in digests:
            raise Unknown("no SHA-256 in the TPM log")
        out.append((pcr, digests[SHA256], log[at:at + size]))
        at += size
    return out


def replay(digests: list[bytes]) -> str:
    value = bytes(32)
    for digest in digests:
        value = hashlib.sha256(value + digest).digest()
    return value.hex()


def file_hash(path: str) -> bytes:
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").digest()


def program_hash(path: str) -> bytes:
    """The Authenticode hash firmware records for an EFI program: the file
    without its checksum and its signature."""
    with open(path, "rb") as f:
        data = f.read()
    try:
        header, = struct.unpack_from("<I", data, 0x3C)
        optional = header + 24
        magic, = struct.unpack_from("<H", data, optional)
        entry = optional + (112 if magic == 0x20B else 96) + 4 * 8
        start, size = struct.unpack_from("<II", data, entry)
    except struct.error:
        raise Unknown(f"{path} isn't an EFI program") from None
    end = start if size else len(data)
    digest = hashlib.sha256(data[:optional + 64])
    digest.update(data[optional + 68:entry])
    digest.update(data[entry + 8:end])
    digest.update(data[end + size:] if size else bytes(-len(data) % 8))
    return digest.digest()


def grub_environment() -> dict[str, str]:
    out = subprocess.run(["grub-editenv", "/boot/grub/grubenv", "list"], capture_output=True, text=True).stdout
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


def next_start(cfg: str = GRUB_CFG, env: dict[str, str] | None = None) -> tuple[str, str, list[str]]:
    """The kernel, its command line and the start-up images of the entry the
    menu starts by itself, as GRUB will pass them on."""
    env = grub_environment() if env is None else env
    linux = initrd = None
    with open(cfg, encoding="utf-8") as f:
        lines = f.readlines()
    # With the start-up manager set to show at every start, GRUB goes by the
    # manager's entry (vergos-startup's 16_vergos_startup), which starts the
    # same system with one more option (#865). Otherwise it is the first.
    wanted = "menuentry "
    if env.get("wsm_mode") == "always":
        manager = [line for line in lines if re.match(r"menuentry .*'vergos-manager-(?!previous-)", line)]
        if manager:
            wanted = manager[0]
            env = env | {"wsm_how": "always"}
    inside = False
    for line in lines:
        words = line.split()
        if line.startswith("menuentry "):
            if inside:
                break
            inside = line.startswith(wanted)
        elif inside and words[:1] == ["linux"]:
            linux = words[1:]
        elif inside and words[:1] == ["initrd"]:
            initrd = words[1:]
    if not linux or not initrd:
        raise Unknown("no start-up entry")
    if any(c in " ".join(linux) for c in "\"'\\"):
        raise Unknown("quoted kernel options")
    text = " ".join(["BOOT_IMAGE=" + linux[0]] + linux[1:])
    text = re.sub(r"\$\{(\w+)\}|\$(\w+)", lambda m: env.get(m[1] or m[2], ""), text)
    root = "" if linux[0].startswith("/boot/") or os.path.exists(linux[0]) else "/boot"
    return root + linux[0], " ".join(text.split()), [root + i for i in initrd]


def local_path(name: str) -> str | None:
    """GRUB's (hd0,gpt1)/EFI/vergos/grub.cfg as this system's path."""
    path = re.sub(r"^\([^)]*\)", "", name)
    for root in ("/boot/efi", "/boot", ""):
        if os.path.isfile(root + path):
            return root + path
    return None


def images_hash(paths: list[str]) -> bytes:
    digest = hashlib.sha256()
    for path in paths:
        with open(path, "rb") as f:
            while chunk := f.read(1 << 20):
                digest.update(chunk)
    return digest.digest()


def command_line_hash(text: str) -> bytes:
    return hashlib.sha256(text.encode("utf-16-le")).digest()


def recipe() -> dict:
    """Where each entry of this start came from. Only right while the files
    it started with are still in place, so what it gives is checked against
    the TPM before it is used."""
    kernel, command_line, images = next_start()
    log = events()
    # The same loader is on the EFI partition twice, and only one copy was
    # used: the one beside the first menu file GRUB opened. It is hashed
    # last, so its path is the one kept.
    first = next((e[2] for e in log if e[0] == 9 and e[2].startswith(b"(")), b"")
    used = os.path.dirname(local_path(first.split(b"\0")[0].decode("utf-8", "replace")) or "")
    loaders = sorted(glob.glob("/boot/efi/EFI/*/*.[eE][fF][iI]"), key=lambda p: os.path.dirname(p) == used)
    programs = {program_hash(p): p for p in loaders}
    kernel_hash = program_hash(kernel)
    out: dict[str, list] = {}
    for pcr in TIED:
        steps = []
        for _, digest, data in (e for e in log if e[0] == pcr):
            if pcr == 4 and digest == kernel_hash:
                steps.append(["kernel"])
            elif pcr == 4 and digest in programs:
                steps.append(["program", programs[digest]])
            elif pcr == 9 and digest == command_line_hash(command_line):
                steps.append(["command-line"])
            elif pcr == 9 and data.startswith(b"("):
                path = local_path(data.split(b"\0")[0].decode("utf-8", "replace"))
                if path is None or file_hash(path) != digest:
                    raise Unknown(f"{path or data[:120]} has changed since this start")
                steps.append(["file", path])
            elif pcr == 9 and digest == images_hash(images):
                steps.append(["images"])
            elif pcr == 9 and b"LoadOptions" in data:
                with open("/proc/cmdline", encoding="utf-8") as f:
                    now = f.read().split()
                raise Unknown("this start's options aren't the menu's: "
                              + " ".join(sorted(set(now) ^ set(command_line.split())))[:400])
            elif pcr == 9:
                raise Unknown(f"entry {len(steps)} of PCR 9 isn't known: {data[:120]}")
            else:
                # The firmware's own entries, the same at every start.
                steps.append(["fixed", digest.hex()])
        out[str(pcr)] = steps
    # Without these the key would be tied to less than it says.
    if ["kernel"] not in out["4"] or ["command-line"] not in out["9"] or ["images"] not in out["9"]:
        raise Unknown("the kernel's part of the start isn't recorded: "
                      + ", ".join(step[0] for p in out.values() for step in p if step[0] != "fixed"))
    wrong = [p for p, v in predict(out).items() if v != current(int(p))]
    if wrong:
        raise Unknown("the TPM recorded something else in PCR " + " and ".join(wrong))
    return out


def predict(steps: dict) -> dict[str, str]:
    """PCR values of the next start, by the recipe."""
    kernel, command_line, images = next_start()
    out = {}
    for pcr, entries in steps.items():
        digests = []
        for kind, *value in entries:
            if kind == "fixed":
                digests.append(bytes.fromhex(value[0]))
            elif kind == "program":
                digests.append(program_hash(value[0]))
            elif kind == "file":
                digests.append(file_hash(value[0]))
            elif kind == "kernel":
                digests.append(program_hash(kernel))
            elif kind == "command-line":
                digests.append(command_line_hash(command_line))
            elif kind == "images":
                digests.append(images_hash(images))
        out[pcr] = replay(digests)
    return out
