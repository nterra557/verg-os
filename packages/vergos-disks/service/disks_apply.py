"""Makes the changes someone agreed to in Disks, one after another.

Everything is checked here again, whatever the window said: which drive it
is, that it is still laid out as it was shown, that nothing on the list
touches the running system, and that each size fits. The whole list is
tried on paper first, so a list with a mistake in it changes nothing. Then
each step takes the drive's lock and looks at it once more, and only what it
sees while it holds the lock counts. The first step that fails ends the run,
and nothing after it is started.
"""

import array
import copy
import fcntl
import json
import os
import pwd
import re
import stat
import subprocess
import tempfile
import time

import disks_look as look
from disks_look import MIB, tool_env

# Kinds of file system: what makes them, what can grow and shrink them, and
# how long a name each has room for.
SHRINKS = {"ext2", "ext3", "ext4", "ntfs", "btrfs"}
GROWS = SHRINKS | {"xfs"}
NAMED = {"ext2", "ext3", "ext4", "ntfs", "btrfs", "xfs", "exfat", "vfat"}
CHECKED = NAMED
MADE = {"ext4", "ntfs", "exfat"}
NAME_BYTES = {"ext2": 16, "ext3": 16, "ext4": 16, "xfs": 12, "btrfs": 255, "ntfs": 128, "vfat": 11, "exfat": 30}
GPT_TYPES = {"ext4": "0FC63DAF-8483-4772-8E79-3D69D8477DE4", "ntfs": "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7",
             "exfat": "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"}
DOS_TYPES = {"ext4": "83", "ntfs": "7", "exfat": "7"}
BACKUPS = "/var/lib/vergos-disks"
BLKGETDISKSEQ = 0x80081280


class Refused(Exception):
    """The list asks for something that isn't allowed, or isn't so any more."""

    def __init__(self, code, detail=""):
        super().__init__(code)
        self.code = code
        self.detail = detail


class Failed(Exception):
    """A step didn't work. `code` is one the window has words for."""

    def __init__(self, code, detail=""):
        super().__init__(code)
        self.code = code
        self.detail = detail


def tool(*command, data=None, ok=(0,), code="tool"):
    """Runs one of the disk tools, and says what it said if it fails."""
    try:
        done = subprocess.run(command, input=data, stdin=subprocess.DEVNULL if data is None else None, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, env=tool_env())
    except OSError as error:
        raise Failed("missing", f"{command[0]}: {error.strerror}") from error
    said = done.stdout.decode("utf-8", "replace")
    if done.returncode not in ok:
        last = [line.strip() for line in re.split(r"[\r\n]+", said) if line.strip()][-4:]
        raise Failed(code, f"{command[0]} ({done.returncode}): " + " ".join(last))
    return said


def settle():
    subprocess.run(["udevadm", "settle", "--timeout=20"], env=tool_env(), stdin=subprocess.DEVNULL, check=False)


# The list on paper


def volume_at(drive, start):
    for volume in drive["volumes"]:
        if not volume.get("free") and volume["start"] == start:
            return volume
    raise Refused("changed")


def tidy(drive):
    """Works out the free space again after a change on paper."""
    kept = [v for v in drive["volumes"] if not v.get("free")]
    drive["volumes"] = sorted(kept + look.free_space(drive, kept), key=lambda v: v["start"])


def may_change(drive, volume):
    if drive["readonly"]:
        raise Refused("readonly")
    if volume["why"]:
        raise Refused(volume["why"])


def may_relayout(drive):
    if drive["readonly"]:
        raise Refused("readonly")
    if drive["table"] not in ("gpt", "dos"):
        raise Refused("table")
    if drive["extended"]:
        raise Refused("extended")


def good_name(name, kind):
    if not isinstance(name, str) or any(ord(c) < 32 or ord(c) == 127 for c in name):
        raise Refused("name")
    room = NAME_BYTES.get(kind, 16)
    size = len(name.encode("utf-16-le")) if kind in ("exfat", "ntfs") else len(name.encode())
    if size > room or (kind == "vfat" and re.search(r'[^\x20-\x7e]|[*?/\\|,;:+=<>\[\]".]', name)) or name.startswith("-"):
        raise Refused("name")


def good_format(change):
    if change.get("fs") not in MADE:
        raise Refused("format")
    good_name(change.get("name", ""), change["fs"])
    if change.get("lock"):
        if change["fs"] != "ext4" or not isinstance(change.get("password"), str) or not change["password"]:
            raise Refused("password")
        # The lock's label holds the name while it is locked.
        good_name(change.get("name", ""), "btrfs")


def on_paper(drive, change):
    """Makes one change to a copy of the layout, or refuses it."""
    kind = change.get("do")
    if drive["held"]:
        raise Refused(drive["held"])
    if kind == "wipe":
        if drive["readonly"]:
            raise Refused("readonly")
        if drive["system"]:
            raise Refused("system")
        for volume in drive["volumes"]:
            if not volume.get("free"):
                may_change(drive, volume)
                if volume["listed"]:
                    raise Refused("listed")
        drive["volumes"] = []
        drive["table"] = "gpt"
        drive["extended"] = False
        tidy(drive)
        return
    start = change.get("start")
    if not isinstance(start, int) or start < 0:
        raise Refused("changed")
    if kind == "new":
        size = change.get("size")
        if drive["readonly"]:
            raise Refused("readonly")
        if not drive["table"] and not any(not v.get("free") for v in drive["volumes"]):
            drive["table"] = table_for(drive, change.get("fs"))
            tidy(drive)
        may_relayout(drive)
        good_format(change)
        room = next((v for v in drive["volumes"] if v.get("free") and v["start"] <= start < v["start"] + v["size"]), None)
        if (not isinstance(size, int) or room is None or start % MIB or size % MIB or size < look.SMALLEST_VOLUME
                or start + size > room["start"] + room["size"]):
            raise Refused("size")
        if drive["table"] == "dos" and sum(not v.get("free") for v in drive["volumes"]) >= 4:
            raise Refused("four")
        drive["volumes"].append({"start": start, "size": size, "fs": change["fs"], "label": change.get("name", ""), "why": "", "listed": False,
                                 "encrypted": bool(change.get("lock")), "locked": bool(change.get("lock")), "partuuid": "?", "uuid": "?",
                                 "places": [], "logical": False, "used": 0, "type": ""})
        tidy(drive)
        return
    volume = volume_at(drive, start)
    if kind == "check":
        # Looking is allowed anywhere; nothing is mended on the running system.
        if volume["locked"]:
            raise Refused("locked")
        if volume["fs"] not in CHECKED:
            raise Refused("format")
        return
    may_change(drive, volume)
    if kind == "remove":
        may_relayout(drive)
        if volume["listed"]:
            raise Refused("listed")
        drive["volumes"].remove(volume)
        tidy(drive)
    elif kind == "format":
        if volume["listed"]:
            raise Refused("listed")
        good_format(change)
        volume.update(fs=change["fs"], label=change.get("name", ""), encrypted=bool(change.get("lock")), locked=bool(change.get("lock")),
                      partuuid="?", uuid="?", used=0)
    elif kind == "rename":
        if volume["locked"]:
            raise Refused("locked")
        if volume["fs"] not in NAMED:
            raise Refused("format")
        if volume.get("named"):
            raise Refused("listed")
        good_name(change.get("name"), volume["fs"])
        volume["label"] = change["name"]
    elif kind == "resize":
        may_relayout(drive)
        if volume["locked"]:
            raise Refused("locked")
        size = change.get("size")
        after = next((v for v in drive["volumes"] if v["start"] >= volume["start"] + volume["size"]), None)
        # Free space starts at a whole megabyte, which may be a little past
        # the end of the volume.
        room = after["start"] + after["size"] - volume["start"] if after and after.get("free") else volume["size"]
        if not isinstance(size, int) or size <= 0 or size == volume["size"] or size > room:
            raise Refused("size")
        if size < volume["size"] and volume["fs"] not in SHRINKS:
            raise Refused("shrink")
        if size > volume["size"] and volume["fs"] not in GROWS:
            raise Refused("grow")
        if volume["encrypted"] and not change.get("password"):
            raise Refused("password")
        volume["size"] = size
        tidy(drive)
    else:
        raise Refused("change")


def table_for(drive, fs):
    """The kind of table for an empty drive. TVs and cameras often know only
    the old one, so a small drive for anything gets that."""
    return "dos" if drive["plugged"] and fs == "exfat" and drive["size"] <= 2 * 10**12 else "gpt"


def shape(drive):
    return [(v["start"], v["size"]) for v in drive["volumes"] if not v.get("free")]


def marks(drive):
    """How a drive is laid out and what each volume calls itself."""
    return [[v["start"], v["size"], v["partuuid"], v["uuid"]] for v in drive["volumes"] if not v.get("free")]


# The drive itself


class Drive:
    def __init__(self, asked):
        self.asked = asked
        self.paper = None
        # How it was left by the step before, or shown in the window.
        self.known = [list(v) for v in asked.get("seen", [])]

    def find(self):
        """The drive as it is now, sure that it is the same one, never taken
        out since the window showed it."""
        for drive in look.look()["drives"]:
            if drive["seq"] == self.asked.get("seq") and drive["id"] == self.asked.get("id") and drive["size"] == self.asked.get("size"):
                return drive
        raise Failed("gone")

    def seen(self):
        """That it is laid out as the window showed it."""
        drive = self.find()
        if marks(drive) != self.known:
            raise Refused("changed")
        self.paper = copy.deepcopy(drive)
        return drive


class Step:
    """One change being made. Holds the drive's lock, so udev and anything
    else that keeps to the same rule leaves it alone meanwhile."""

    def __init__(self, whole, change, person):
        self.whole = whole
        self.change = change
        self.person = person
        self.drive = None
        self.dev = whole.find()["dev"]
        self.boxes = []
        self.claims = {}
        self.lock = None
        # What a step that fails has done already: "erased", "made" or
        # "resized".
        self.partly = ""

    def __enter__(self):
        self.lock = os.open(self.dev, os.O_RDONLY | os.O_CLOEXEC)
        try:
            until = time.monotonic() + 30
            while True:
                try:
                    fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    break
                except OSError:
                    if time.monotonic() > until:
                        raise Failed("busy", "") from None
                    time.sleep(0.2)
            self.look_once_more()
        except BaseException:
            os.close(self.lock)
            raise
        return self

    def look_once_more(self):
        """The same rules again, on the drive as it is now that it is locked."""
        plugged_in = array.array("Q", [0])
        fcntl.ioctl(self.lock, BLKGETDISKSEQ, plugged_in)
        if plugged_in[0] != self.whole.asked["seq"]:
            raise Failed("gone")
        self.drive = self.whole.find()
        if self.drive["dev"] != self.dev:
            raise Failed("gone")
        if marks(self.drive) != self.whole.known:
            raise Refused("changed")
        on_paper(copy.deepcopy(self.drive), self.change)
        if self.change["do"] in ("new", "remove", "resize", "format") and self.drive["table"] in ("gpt", "dos"):
            self.compare_tables()
        if self.change["do"] == "check" and volume_at(self.drive, self.change["start"])["why"]:
            return
        # Something with a drive open to write to may be a virtual machine
        # that has been given it, which Linux itself doesn't mind.
        until = time.monotonic() + 3
        while names := who_writes(self.dev):
            if time.monotonic() > until:
                raise Failed("open", ", ".join(names))
            time.sleep(0.3)

    def compare_tables(self):
        """The kernel can still be going by an older table than the drive
        has, and then a volume's number means another one there."""
        name = os.path.basename(self.dev)
        kernel = set()
        for part in os.listdir(f"/sys/class/block/{name}"):
            try:
                facts = []
                for fact in ("partition", "start", "size"):
                    with open(f"/sys/class/block/{name}/{part}/{fact}", encoding="ascii") as number:
                        facts.append(int(number.read()))
            except (OSError, ValueError):
                continue
            kernel.add((facts[0], facts[1] * 512, facts[2] * 512))
        written = set()
        for entry in self.entries():
            number = int(re.search(r"(\d+)$", entry["node"])[1])
            written.add((number, entry["start"] * self.drive["sector"], entry["size"] * self.drive["sector"]))
            # Of one that only holds others, the kernel shows just the start.
            if str(entry.get("type", "")).lower() in ("5", "f", "85"):
                written = {w for w in written if w[0] != number}
                kernel = {k for k in kernel if k[0] != number}
        if kernel != written:
            raise Failed("changed")

    def __exit__(self, *_):
        for dev in list(self.claims):
            self.let_go(dev)
        for box in reversed(self.boxes):
            subprocess.run(["cryptsetup", "close", box], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, check=False)
        try:
            os.fsync(self.lock)
        except OSError:
            pass
        os.close(self.lock)
        return False

    # Opening and closing

    def close(self, volume):
        """Closes a volume, and says so if a program still has it open."""
        for place in reversed(volume["places"]):
            done = subprocess.run(["umount", "--", place], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, check=False)
            if done.returncode:
                raise Failed("open", ", ".join(who_has(place)))
        if volume["encrypted"] and volume["top"] and volume["top"] != volume["dev"]:
            tool("cryptsetup", "close", os.path.basename(volume["top"]) if volume["top"].startswith("/dev/mapper/") else volume["top"], code="open")
        self.claim(volume["dev"])
        self.let_go(volume["dev"])

    def claim(self, dev):
        """Holds a volume, so that nothing can open or lock it meanwhile."""
        try:
            self.claims[dev] = os.open(dev, os.O_RDONLY | os.O_EXCL | os.O_CLOEXEC)
        except OSError as error:
            raise Failed("open", "") from error

    def let_go(self, dev):
        os.close(self.claims.pop(dev))

    def blank(self, dev, code="write", holds=True):
        """Takes off a closed volume or drive whatever says what it is. Held
        all through, or someone could open it in Files at the last moment."""
        if dev not in self.claims:
            self.claim(dev)
        if holds:
            self.partly = self.partly or "erased"
        try:
            tool("wipefs", "--all", "--force", dev, code=code)
        finally:
            self.let_go(dev)

    def unlock(self, dev, password):
        box = f"vergos-disks-{os.getpid()}-{len(self.boxes)}"
        tool("cryptsetup", "open", "--type", "luks", "--key-file", "-", dev, box, data=password.encode(), code="password")
        self.boxes.append(box)
        return f"/dev/mapper/{box}"

    def shut(self):
        tool("cryptsetup", "close", self.boxes.pop())

    # The table

    def table_ready(self):
        """Keeps a copy of the table, and puts right one written for a
        smaller drive, as an image copied to a stick leaves it."""
        kept = tool("sfdisk", "--dump", self.dev)
        try:
            os.makedirs(BACKUPS, mode=0o700, exist_ok=True)
            name = re.sub(r"[^A-Za-z0-9]+", "-", self.drive["id"])[:80]
            with open(f"{BACKUPS}/{name}-{time.strftime('%Y%m%d-%H%M%S')}.sfdisk", "w", encoding="utf-8") as out:
                out.write(kept)
        except OSError:
            pass
        last = re.search(r"^last-lba:\s*(\d+)", kept, re.MULTILINE)
        if self.drive["table"] == "gpt" and last and (int(last[1]) + 1) * self.drive["sector"] < self.drive["size"] - MIB:
            tool("sfdisk", "--no-reread", "--no-tell-kernel", "--force", "--relocate", "gpt-bak-std", self.dev, code="table")

    def write_table(self, script, *words):
        tool("sfdisk", "--no-reread", "--no-tell-kernel", "--force", "--wipe", "never", "--wipe-partitions", "never", *words, self.dev,
             data=(script + "\n").encode(), code="table")

    def entries(self):
        return json.loads(tool("sfdisk", "--json", self.dev))["partitiontable"].get("partitions", [])

    def make_table(self, kind):
        # The kernel's own list has the last word on whether it is empty.
        name = os.path.basename(self.dev)
        if any(os.path.exists(f"/sys/class/block/{name}/{part}/partition") for part in os.listdir(f"/sys/class/block/{name}")):
            raise Failed("table")
        self.blank(self.dev, code="table", holds=False)
        self.write_table(f"label: {kind}")
        self.drive["table"] = kind

    def set_type(self, volume, fs):
        if self.drive["table"] == "gpt":
            tool("sfdisk", "--no-reread", "--no-tell-kernel", "--force", "--part-type", self.dev, str(volume["number"]), GPT_TYPES[fs], code="table")
        elif self.drive["table"] == "dos":
            tool("sfdisk", "--no-reread", "--no-tell-kernel", "--force", "--part-type", self.dev, str(volume["number"]), DOS_TYPES[fs], code="table")

    # The changes

    def do(self):
        kind = self.change["do"]
        if kind == "wipe":
            return self.wipe()
        if kind == "new":
            return self.new()
        volume = volume_at(self.drive, self.change["start"])
        if kind == "check":
            return self.check(volume)
        return {"rename": self.rename, "format": self.format, "remove": self.remove, "resize": self.resize}[kind](volume)

    def make(self, dev, fs, name, password):
        self.blank(dev)
        if password:
            tool("cryptsetup", "luksFormat", "--batch-mode", "--type", "luks2", "--label", name, "--key-file", "-", dev, data=password.encode(), code="write")
            top = self.unlock(dev, password)
            self.mkfs(top, fs, name)
            self.shut()
        else:
            self.mkfs(dev, fs, name)

    def mkfs(self, dev, fs, name):
        if fs == "ext4":
            # Whoever asked owns it, or they could look but not save.
            owner = f"root_owner={self.person.pw_uid}:{self.person.pw_gid}" if self.person else "root_owner=0:0"
            tool("mkfs.ext4", "-q", "-F", "-m", "1", "-E", owner, "-L", name, dev, code="write")
        elif fs == "ntfs":
            tool("mkfs.ntfs", "--quick", "--force", "--label", name, dev, code="write")
        else:
            tool("mkfs.exfat", "-L", name, dev, code="write") if name else tool("mkfs.exfat", dev, code="write")

    def new(self):
        change = self.change
        if not self.drive["table"]:
            self.make_table(table_for(self.drive, change["fs"]))
        self.table_ready()
        sector = self.drive["sector"]
        kinds = GPT_TYPES if self.drive["table"] == "gpt" else DOS_TYPES
        self.write_table(f"start={change['start'] // sector}, size={change['size'] // sector}, type={kinds[change['fs']]}", "--append")
        entry = next((e for e in self.entries() if e["start"] == change["start"] // sector), None)
        if entry is None:
            raise Failed("table")
        number = re.search(r"(\d+)$", entry["node"])[1]
        self.partly = "made"
        tool("partx", "--add", "--nr", number, self.dev, code="table")
        wait_for(entry["node"])
        self.make(entry["node"], change["fs"], change.get("name", ""), change.get("password") if change.get("lock") else None)

    def format(self, volume):
        change = self.change
        self.close(volume)
        if not volume["number"]:
            subprocess.run(["partx", "--delete", self.dev], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        self.make(volume["dev"], change["fs"], change.get("name", ""), change.get("password") if change.get("lock") else None)
        if volume["number"]:
            self.set_type(volume, change["fs"])

    def remove(self, volume):
        self.close(volume)
        self.table_ready()
        # Or a new volume in the same place would come up as this one.
        self.blank(volume["dev"])
        tool("sfdisk", "--no-reread", "--no-tell-kernel", "--force", "--delete", self.dev, str(volume["number"]), code="table")
        tool("partx", "--delete", "--nr", str(volume["number"]), self.dev, code="table")

    def wipe(self):
        volumes = [v for v in self.drive["volumes"] if not v.get("free")]
        # All of them held before the first is touched, so one that is in use
        # stops it while everything is still there.
        for volume in volumes:
            self.close(volume)
            if volume["number"]:
                self.claim(volume["dev"])
        for volume in volumes:
            if volume["number"]:
                self.blank(volume["dev"])
                tool("partx", "--delete", "--nr", str(volume["number"]), self.dev, code="table")
        self.make_table("gpt")

    def rename(self, volume):
        name, kind, top = self.change["name"], volume["fs"], volume["top"]
        if kind in ("ext2", "ext3", "ext4"):
            tool("e2label", top, name, code="write")
        elif kind == "btrfs":
            tool("btrfs", "filesystem", "label", volume["places"][0] if volume["places"] else top, name, code="write")
        else:
            # Closing it would lock it, so what can only be renamed while
            # closed keeps its name inside a lock.
            if volume["encrypted"]:
                raise Failed("format")
            self.close(volume)
            if kind == "ntfs":
                tool("ntfslabel", "--force", top, name, code="write")
            elif kind == "exfat":
                tool("exfatlabel", top, name, code="write")
            elif kind == "vfat":
                tool("fatlabel", top, name.upper(), code="write") if name else tool("fatlabel", "--reset", top, code="write")
            elif kind == "xfs":
                tool("xfs_admin", "-L", name or "--", top, code="write")
        if volume["encrypted"]:
            tool("cryptsetup", "config", volume["dev"], "--label", name, code="write")

    def check(self, volume):
        if volume["why"] or volume["encrypted"]:
            return look_only(volume)
        self.close(volume)
        return mend(volume["top"], volume["fs"])

    def resize(self, volume):
        size = self.change["size"]
        password = self.change.get("password")
        old = volume["size"]
        # Asked again now, with whatever has been saved to it since.
        if size < old:
            least = look.smallest(volume)
            if least is None:
                raise Failed("shrink")
            if size < least:
                raise Failed("full")
        self.close(volume)
        dev, fs = volume["dev"], volume["fs"]
        inside = 0
        top = dev
        if volume["encrypted"]:
            top = self.unlock(dev, password)
            inside = old - look.device_size(top)
        if fs == "ntfs" and needs_windows(top):
            raise Failed("windows")
        try:
            if size < old:
                if mend(top, fs) == "bad":
                    raise Failed("damaged")
                shrink(top, fs, size - inside)
                self.partly = "resized"
                if volume["encrypted"]:
                    self.shut()
                self.set_size(volume, size)
            else:
                if mend(top, fs) == "bad":
                    raise Failed("damaged")
                if volume["encrypted"]:
                    self.shut()
                self.set_size(volume, size)
                self.partly = "resized"
                if volume["encrypted"]:
                    top = self.unlock(dev, password)
                grow(top, fs)
        finally:
            if volume["encrypted"] and self.boxes:
                self.shut()

    def set_size(self, volume, size):
        self.table_ready()
        self.write_table(f"size={size // self.drive['sector']}", "-N", str(volume["number"]))
        tool("partx", "--update", "--nr", str(volume["number"]), self.dev, code="table")
        if look.device_size(volume["dev"]) != size:
            raise Failed("table")


def wait_for(path):
    until = time.monotonic() + 15
    while not look.stat_is_block(path):
        if time.monotonic() > until:
            raise Failed("table")
        time.sleep(0.05)


def who_writes(dev):
    """The programs with a drive, or a volume on it, open to write to."""
    name = os.path.basename(dev)
    ours = set()
    for path in [dev] + [f"/dev/{part}" for part in os.listdir(f"/sys/class/block/{name}") if part.startswith(name)]:
        try:
            ours.add(os.stat(path).st_rdev)
        except OSError:
            pass
    names = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            for fd in os.listdir(f"/proc/{pid}/fd"):
                # Not a file on some network drive, which might never answer.
                if not os.readlink(f"/proc/{pid}/fd/{fd}").startswith("/dev/"):
                    continue
                there = os.stat(f"/proc/{pid}/fd/{fd}")
                if not stat.S_ISBLK(there.st_mode) or there.st_rdev not in ours:
                    continue
                with open(f"/proc/{pid}/fdinfo/{fd}", encoding="ascii") as facts:
                    flags = int(re.search(r"^flags:\s*(\d+)", facts.read(), re.MULTILINE)[1], 8)
                if flags & os.O_ACCMODE:
                    with open(f"/proc/{pid}/comm", encoding="utf-8", errors="replace") as comm:
                        names.append(comm.read().strip())
                    break
        except (OSError, TypeError):
            pass
    return sorted(set(names))[:4]


def who_has(place):
    """The programs with something open on a volume, to close them by name."""
    try:
        there = os.stat(place).st_dev
    except OSError:
        return []
    names = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        paths = [f"/proc/{pid}/cwd", f"/proc/{pid}/root"]
        try:
            paths += [f"/proc/{pid}/fd/{fd}" for fd in os.listdir(f"/proc/{pid}/fd")]
            if any(on(path, there) for path in paths):
                with open(f"/proc/{pid}/comm", encoding="utf-8", errors="replace") as comm:
                    name = comm.read().strip()
                if name not in names:
                    names.append(name)
        except OSError:
            pass
    return names[:4]


def on(path, there):
    try:
        return os.stat(path).st_dev == there
    except OSError:
        return False


# File systems


def mend(dev, fs):
    """Checks a closed volume and puts right what it can: "clean", "mended",
    or "bad" when it needs more than that."""
    if fs in ("ext2", "ext3", "ext4"):
        done = subprocess.run(["e2fsck", "-f", "-y", dev], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 else "mended" if done.returncode in (1, 2, 3) else "bad"
    if fs == "ntfs":
        if needs_windows(dev):
            return "bad"
        done = subprocess.run(["ntfsresize", "--info", "--force", "--no-progress-bar", dev], env=tool_env(), stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 else "bad"
    if fs in ("vfat", "exfat"):
        words = ["fsck.fat", "-a", dev] if fs == "vfat" else ["fsck.exfat", "-y", dev]
        done = subprocess.run(words, env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 else "mended" if done.returncode == 1 else "bad"
    if fs == "btrfs":
        done = subprocess.run(["btrfs", "check", "--readonly", dev], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 else "bad"
    if fs == "xfs":
        done = subprocess.run(["xfs_repair", dev], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 else "bad"
    raise Failed("format")


def needs_windows(dev):
    """Whether an NTFS volume has asked for a check only Windows can do."""
    done = subprocess.run(["ntfsresize", "--info", "--no-progress-bar", dev], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, check=False)
    return done.returncode != 0 and b"scheduled for check" in done.stdout


def resize_ntfs(dev, *words):
    """ntfsresize always leaves a mark that asks Windows for a check, and
    until then Linux only opens the volume to read. There was none before
    (needs_windows), so it comes off once the volume has passed again."""
    tool("ntfsresize", "--force", "--force", "--no-progress-bar", *words, dev, code="write")
    tool("ntfsresize", "--info", "--force", "--no-progress-bar", dev, code="damaged")
    tool("ntfsfix", "--clear-dirty", dev, code="write")


def look_only(volume):
    """What can be said about a volume while it is in use, from what it has
    noted down about itself. Nothing is written."""
    fs, top = volume["fs"], volume["top"]
    if fs in ("ext2", "ext3", "ext4"):
        said = tool("dumpe2fs", "-h", top)
        return "bad" if re.search(r"^FS Error count:\s*[1-9]", said, re.MULTILINE) or "with errors" in said else "clean"
    if fs == "btrfs" and volume["places"]:
        said = tool("btrfs", "scrub", "start", "-B", "-r", volume["places"][0], ok=(0, 3))
        return "clean" if "no errors found" in said else "bad"
    if fs == "vfat":
        done = subprocess.run(["fsck.fat", "-n", top], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        return "clean" if done.returncode == 0 or b"Dirty bit is set" in done.stdout and b"contains" not in done.stdout else "bad"
    raise Failed("inuse")


class Opened:
    """A file system opened where nothing else will look, for those that are
    only resized while open."""

    def __init__(self, dev, fs):
        self.dev, self.fs = dev, fs

    def __enter__(self):
        self.place = tempfile.mkdtemp(prefix="vergos-disks-", dir="/run")
        try:
            tool("mount", "-t", self.fs, "-o", "nosuid,nodev,noexec", self.dev, self.place, code="damaged")
        except Failed:
            os.rmdir(self.place)
            raise
        return self.place

    def __exit__(self, *_):
        tool("umount", self.place, code="open")
        os.rmdir(self.place)
        return False


def shrink(dev, fs, size):
    if fs in ("ext2", "ext3", "ext4"):
        tool("resize2fs", dev, f"{size // 1024}K", code="full")
    elif fs == "ntfs":
        # Tried without writing first: it is far more particular than the
        # rest, above all about a Windows that is only asleep.
        tool("ntfsresize", "--force", "--force", "--no-action", "--no-progress-bar", "--size", str(size), dev, code="windows")
        resize_ntfs(dev, "--size", str(size))
    elif fs == "btrfs":
        with Opened(dev, fs) as place:
            tool("btrfs", "filesystem", "resize", str(size), place, code="full")
    else:
        raise Failed("shrink")


def grow(dev, fs):
    if fs in ("ext2", "ext3", "ext4"):
        tool("resize2fs", dev, code="write")
    elif fs == "ntfs":
        resize_ntfs(dev)
    elif fs == "btrfs":
        with Opened(dev, fs) as place:
            tool("btrfs", "filesystem", "resize", "max", place, code="write")
    elif fs == "xfs":
        with Opened(dev, fs) as place:
            tool("xfs_growfs", place, code="write")
    else:
        raise Failed("grow")


# The run


def open_again(drive, start, person):
    """Opens a volume where Files shows it, as the person who asked."""
    volume = next((v for v in drive["volumes"] if not v.get("free") and v["start"] == start), None)
    if volume is None or volume["locked"] or volume["places"] or not volume["fs"] or person is None:
        return
    path = "/org/freedesktop/UDisks2/block_devices/" + re.sub(r"[^A-Za-z0-9]", lambda m: f"_{ord(m[0]):02x}", os.path.basename(os.path.realpath(volume["dev"])))
    subprocess.run(["busctl", "--timeout=30", "call", "org.freedesktop.UDisks2", path, "org.freedesktop.UDisks2.Filesystem", "Mount",
                    "a{sv}", "1", "as-user", "s", person.pw_name], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, check=False)


def person_asking():
    try:
        return pwd.getpwuid(int(os.environ["PKEXEC_UID"]))
    except (KeyError, ValueError):
        return None


def work(asked, say):
    """Runs a list. `say` is told how each step goes."""
    person = person_asking()
    changes = asked.get("changes")
    drives = {}
    try:
        if not isinstance(changes, list) or not changes:
            raise Refused("change")
        for one in asked.get("drives", []):
            drives[one["id"], one["seq"]] = Drive(one)
        for drive in drives.values():
            drive.seen()
        papers = {key: copy.deepcopy(drive.paper) for key, drive in drives.items()}
        for number, change in enumerate(changes):
            key = (change.get("id"), change.get("seq"))
            if key not in drives:
                raise Refused("changed")
            try:
                on_paper(papers[key], change)
            except Refused as why:
                why.step = number
                raise
        # A wrong password is found out before anything is written.
        for number, change in enumerate(changes):
            if change["do"] == "resize" and change.get("password"):
                volume = next((v for v in drives[change["id"], change["seq"]].paper["volumes"] if v["start"] == change["start"] and not v.get("free")), None)
                if volume and volume["encrypted"]:
                    try:
                        tool("cryptsetup", "open", "--test-passphrase", "--key-file", "-", volume["dev"], data=change["password"].encode(), code="password")
                    except Failed as why:
                        no = Refused(why.code)
                        no.step = number
                        raise no from why
    except (Refused, Failed) as why:
        say({"refused": why.code, "detail": why.detail, "step": getattr(why, "step", -1)})
        return False
    except (KeyError, TypeError, AttributeError):
        say({"refused": "change", "detail": "", "step": -1})
        return False

    reopen = {}
    for number, change in enumerate(changes):
        key = (change["id"], change["seq"])
        drive = drives[key]
        say({"step": number, "state": "start"})
        note = None
        step = None
        try:
            step = Step(drive, change, person)
            with step:
                now = step.drive
                on_paper(drive.paper, change)
                if change["do"] != "wipe":
                    was = next((v for v in now["volumes"] if not v.get("free") and v["start"] == change["start"]), None)
                    if change["do"] in ("new", "format") or (was and was["places"] and change["do"] != "remove"):
                        reopen[key + (change["start"],)] = was["places"] if was else []
                if change["do"] in ("remove", "wipe"):
                    for gone in [r for r in reopen if r[:2] == key and (change["do"] == "wipe" or r[2] == change["start"])]:
                        del reopen[gone]
                note = step.do()
                # Before anyone else gets a turn at it.
                left = drive.find()
                if shape(left) != shape(drive.paper):
                    raise Failed("table")
                drive.known = marks(left)
            settle()
        except Exception as why:  # noqa: BLE001 Whatever it was, the rest must not run.
            code, detail = getattr(why, "code", "tool"), getattr(why, "detail", f"{type(why).__name__}: {why}")
            # A tool that stops because the drive went says something else.
            try:
                if not readable(drive.find()["dev"]):
                    code = "gone"
            except Failed:
                code = "gone"
            say({"step": number, "state": "failed", "why": code, "detail": detail, "partly": step.partly if step else ""})
            finish(drives, reopen, person)
            return False
        say({"step": number, "state": "done", "note": note or ""})
    finish(drives, reopen, person)
    say({"finished": True})
    return True


def readable(dev):
    try:
        with open(dev, "rb", buffering=0) as device:
            return len(device.read(512)) == 512
    except OSError:
        return False


def finish(drives, reopen, person):
    settle()
    for drive in drives.values():
        try:
            subprocess.run(["udevadm", "trigger", "--settle", "--action=change", drive.find()["dev"]], env=tool_env(), stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False, timeout=40)
        except (Failed, subprocess.TimeoutExpired):
            # Gone, or slow to answer. What was done to it is still done.
            pass
    for (one, seq, start), places in reopen.items():
        try:
            now = drives[one, seq].find()
        except Failed:
            continue
        own = [p for p in places if not p.startswith(("/media/", "/run/media/"))]
        if own:
            # One that is opened at a place of its own goes back there.
            for place in own:
                subprocess.run(["mount", "--", place], env=tool_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        else:
            open_again(now, start, person)
