"""What is on this PC's drives, and what may be done to each volume.

Only ever reads. Both halves use it: disks-look prints it for the window,
and disks-apply works out the same again before and during every change, so
what the window was told is never taken on trust.

A volume is known by its drive and the byte it starts at. Volumes are never
moved, so that stays true through a whole list of changes.
"""

import json
import os
import re
import stat
import struct
import subprocess

MIB = 1024 * 1024
# Gaps smaller than this are only the space left for alignment.
SMALLEST_FREE = 8 * MIB
SMALLEST_VOLUME = 32 * MIB

ESP = "c12a7328-f81f-11d2-ba4b-00a0c93ec93b"
RESERVED = {
    "e3c9e316-0b5c-4db8-817d-f92df00215ae": "microsoft",
    "21686148-6449-6e6f-744e-656564454649": "bios",
    "de94bba4-06d1-4d40-a16a-bfd50179d6ac": "recovery",
}

# A volume opened at one of these, or anywhere below those ending in a
# slash, is part of the running system.
SYSTEM_PLACES = (
    "/", "/home", "/boot", "/boot/", "/efi", "/efi/", "/usr", "/usr/", "/var", "/var/", "/etc", "/etc/", "/opt", "/srv",
    "/tmp", "/root", "/root/", "/nix", "/nix/", "/swap", "/.snapshots", "/cdrom", "/run/live/", "/run/initramfs/",
    "/lib/live/", "/run/rootfsbase", "/usr/local",
)

LSBLK = ("NAME,KNAME,PATH,SIZE,TYPE,FSTYPE,LABEL,UUID,PARTUUID,PARTTYPE,PARTN,PARTLABEL,START,PTTYPE,PTUUID,SERIAL,WWN,"
         "MODEL,VENDOR,TRAN,RM,HOTPLUG,RO,ROTA,LOG-SEC,DISK-SEQ,MOUNTPOINTS,FSVER")

WRITTEN = {"fstype": "ID_FS_TYPE", "label": "ID_FS_LABEL_ENC", "uuid": "ID_FS_UUID_ENC", "partuuid": "ID_PART_ENTRY_UUID",
           "parttype": "ID_PART_ENTRY_TYPE", "partlabel": "ID_PART_ENTRY_NAME", "pttype": "ID_PART_TABLE_TYPE",
           "ptuuid": "ID_PART_TABLE_UUID"}


def run(*command, **options):
    """A command's output, or None if it didn't work."""
    try:
        done = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              env=tool_env(), timeout=options.get("timeout", 60))
    except (OSError, subprocess.TimeoutExpired):
        return None
    if done.returncode not in options.get("ok", (0,)):
        return None
    return done.stdout.decode("utf-8", "replace")


def tool_env():
    return {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C.UTF-8"}


def is_system_place(place):
    return any(place == known.rstrip("/") or place == known or (known.endswith("/") and known != "/" and place.startswith(known))
               for known in SYSTEM_PLACES)


def unescape(text):
    return re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), text)


def mounts():
    """Every mount as (device, place, type, options), oldest first."""
    out = []
    with open("/proc/self/mountinfo", encoding="utf-8", errors="surrogateescape") as lines:
        for line in lines:
            # Only plain spaces part the fields. A name may hold other kinds.
            left, _, right = line.rstrip("\n").partition(" - ")
            fields = left.split(" ")
            kind, source = (right.split(" ") + ["", ""])[:2]
            if source.startswith("/dev/"):
                out.append((os.path.realpath(unescape(source)), unescape(fields[4]), kind, fields[5]))
    return out


def listed_at_start(tables=(("/etc/fstab", 0), ("/etc/crypttab", 1))):
    """What fstab and crypttab name, as (kind, name): the PC waits for these
    as it starts."""
    names = set()
    for path, column in tables:
        try:
            with open(path, encoding="utf-8", errors="replace") as lines:
                for line in lines:
                    fields = re.split(r"[ \t]+", line.strip())
                    if not fields[0] or fields[0].startswith("#") or len(fields) <= column:
                        continue
                    tag, is_tag, name = fields[column].partition("=")
                    if not is_tag or tag not in ("UUID", "PARTUUID", "LABEL", "PARTLABEL", "ID"):
                        tag, name = "", fields[column]
                    if len(name) > 1 and name[0] == name[-1] and name[0] in "\"'":
                        name = name[1:-1]
                    name = unescape(name)
                    if tag == "ID":
                        tag, name = "", f"/dev/disk/by-id/{name}"
                    names.add((tag, name.lower() if tag in ("UUID", "PARTUUID") else name))
        except OSError:
            pass
    return names


def named_at_start(node, names):
    """Which of those mean this volume."""
    own = {("UUID", str(node.get("uuid")).lower()), ("PARTUUID", str(node.get("partuuid")).lower()), ("LABEL", node.get("label")),
           ("PARTLABEL", node.get("partlabel"))}
    here = os.path.realpath(node["path"])
    return [name for name in names if name in own or (name[0] == "" and name[1].startswith("/dev/") and os.path.realpath(name[1]) == here)]


def swaps():
    out = set()
    try:
        with open("/proc/swaps", encoding="utf-8") as lines:
            for line in list(lines)[1:]:
                out.add(os.path.realpath(unescape(re.split(r"[ \t]", line)[0])))
    except OSError:
        pass
    return out


def nodes_of(tree):
    yield tree
    for child in tree.get("children") or []:
        yield from nodes_of(child)


def parts_beneath(path):
    """The partitions a mapped device (LVM, a lock, a RAID) is made from."""
    name = os.path.basename(os.path.realpath(path))
    below = f"/sys/class/block/{name}/slaves"
    try:
        slaves = os.listdir(below)
    except OSError:
        return {f"/dev/{name}"}
    if not slaves:
        return {f"/dev/{name}"}
    out = set()
    for slave in slaves:
        out |= parts_beneath(f"/dev/{slave}")
    return out


def read_at(path, at, size):
    with open(path, "rb") as device:
        device.seek(at)
        return device.read(size)


def ext_used(path):
    block = read_at(path, 1024, 1024)
    if len(block) < 1024 or block[56:58] != b"\x53\xef":
        return None
    total, _, free = struct.unpack_from("<III", block, 4)
    size = 1024 << struct.unpack_from("<I", block, 24)[0]
    if struct.unpack_from("<I", block, 96)[0] & 0x80:
        total |= struct.unpack_from("<I", block, 0x150)[0] << 32
        free |= struct.unpack_from("<I", block, 0x158)[0] << 32
    return (total - free) * size


def btrfs_used(path):
    block = read_at(path, 0x10000, 4096)
    if block[0x40:0x48] != b"_BHRfS_M":
        return None
    return struct.unpack_from("<Q", block, 0x78)[0]


def btrfs_devices(path):
    block = read_at(path, 0x10000, 4096)
    if block[0x40:0x48] != b"_BHRfS_M":
        return 1
    return struct.unpack_from("<Q", block, 0x88)[0]


def xfs_used(path):
    block = read_at(path, 0, 512)
    if block[:4] != b"XFSB":
        return None
    size = struct.unpack_from(">I", block, 4)[0]
    total = struct.unpack_from(">Q", block, 8)[0]
    free = struct.unpack_from(">Q", block, 144)[0]
    return max(0, total - free) * size


def fat_used(path):
    boot = read_at(path, 0, 512)
    if len(boot) < 512 or boot[510:512] != b"\x55\xaa":
        return None
    sector, cluster, before, copies = struct.unpack_from("<HBHB", boot, 11)
    sectors = struct.unpack_from("<H", boot, 19)[0] or struct.unpack_from("<I", boot, 32)[0]
    if struct.unpack_from("<H", boot, 22)[0] or not sector or not cluster:
        return None
    each = struct.unpack_from("<I", boot, 36)[0]
    info = read_at(path, struct.unpack_from("<H", boot, 48)[0] * sector, 512)
    if info[:4] != b"RRaA" or info[484:488] != b"rrAa":
        return None
    free = struct.unpack_from("<I", info, 488)[0]
    count = (sectors - before - copies * each) // cluster
    return (count - free) * cluster * sector if free <= count else None


def ntfs_used(path):
    said = run("ntfsinfo", "-m", "-f", path, timeout=20)
    if said is None:
        return None
    size = re.search(r"Cluster Size:\s*(\d+)", said)
    total = re.search(r"Volume Size in Clusters:\s*(\d+)", said)
    free = re.search(r"Free Clusters:\s*(\d+)", said)
    return (int(total[1]) - int(free[1])) * int(size[1]) if size and total and free else None


def exfat_used(path):
    said = run("dump.exfat", path, timeout=20)
    if said is None:
        return None
    total = re.search(r"Total Clusters:\s*(\d+)", said)
    free = re.search(r"Free Clusters:\s*(\d+)", said)
    size = re.search(r"(?:Cluster size|Bytes per Cluster):\s*(\d+)", said, re.IGNORECASE)
    return (int(total[1]) - int(free[1])) * int(size[1]) if size and total and free else None


USED = {"ext2": ext_used, "ext3": ext_used, "ext4": ext_used, "btrfs": btrfs_used, "xfs": xfs_used, "vfat": fat_used,
        "ntfs": ntfs_used, "exfat": exfat_used}


def used(path, kind, places):
    """How much of a volume its files take up, or None if that can't be known."""
    for place in places:
        try:
            at = os.statvfs(place)
            return (at.f_blocks - at.f_bfree) * at.f_frsize
        except OSError:
            pass
    try:
        return USED[kind](path) if kind in USED else None
    except (OSError, struct.error):
        return None


# Volumes that are one piece of something bigger. Every maker's RAID has a
# name of its own, all ending the same way.
PIECES = ("LVM2_member", "LVM1_member", "bcache", "zfs_member", "ceph_bluestore", "drbd", "DM_snapshot_cow", "DM_verity_hash", "VMFS_volume_member")


def is_piece(kind):
    return bool(kind) and (kind in PIECES or kind.endswith("_raid_member"))


def drive_kind(node):
    if node.get("type") == "rom":
        return "disc"
    if node.get("tran") == "nvme" or (node.get("tran") != "usb" and not node.get("rota")):
        return "card" if node["name"].startswith("mmcblk") else "ssd"
    if node.get("tran") == "usb":
        return "usb"
    return "hdd"


def drive_id(node):
    """A drive's own name for itself. The kernel's number for each time a
    drive is plugged in goes beside it, in `seq`, so another one with the
    same serial, or the same one put back, is told apart."""
    parts = [node.get("wwn"), node.get("serial"), node.get("model")]
    return "/".join(str(part).strip() for part in parts if part) or f"path:{node['path']}"


def look_at_volume(node, facts, whole=False, echoes=()):
    boxes = [n for n in node.get("children") or [] if n.get("type") == "crypt"]
    inner = boxes[0] if len(boxes) == 1 and node.get("fstype") == "crypto_LUKS" else None
    held = [n for n in node.get("children") or [] if n is not inner and n.get("type") != "part"]
    if inner is not None:
        held += inner.get("children") or []
    top = inner or node
    devices = {os.path.realpath(n["path"]) for n in (node, top, *echoes)}
    places = [m[1] for m in facts["mounts"] if m[0] in devices]
    kind = (top.get("fstype") or "") if inner or node.get("fstype") != "crypto_LUKS" else ""
    parttype = (node.get("parttype") or "").lower()
    locked = node.get("fstype") == "crypto_LUKS" and inner is None

    # Why it has to be left alone, the strongest reason first.
    why = ""
    if devices & facts["system"]:
        # What the PC starts from is a part of its own in the window.
        why = "startup" if places and all(place.startswith(("/boot", "/efi")) for place in places) else "system"
    if parttype == ESP and (facts["system_disk"] or not facts["plugged"]):
        why = "startup"
    elif parttype in ("0xef", "ef") and not facts["plugged"]:
        why = "startup"
    elif not why and any(d in facts["swaps"] for d in devices):
        why = "system"
    if not why and held:
        why = "held"
    if not why and kind == "btrfs" and not locked:
        try:
            if btrfs_devices(top["path"]) > 1:
                why = "set"
        except OSError:
            pass
    if not why and is_piece(kind or node.get("fstype")):
        why = "set"
    if not why and facts["extended"] and str(node.get("parttype")) in ("0x5", "0xf", "0x85"):
        why = "extended"

    listed = named_at_start(node, facts["listed"]) + (named_at_start(inner, facts["listed"]) if inner else [])
    size = int(node["size"])
    return {
        "start": 0 if whole else int(node.get("start") or 0) * 512,
        "size": size,
        "number": 0 if whole else int(node.get("partn") or 0),
        "dev": node["path"],
        "top": top["path"] if not locked else "",
        "partuuid": node.get("partuuid") or "",
        "uuid": node.get("uuid") or "",
        "type": RESERVED.get(parttype, "startup" if parttype == ESP else ""),
        "fs": kind,
        "encrypted": node.get("fstype") == "crypto_LUKS",
        "locked": locked,
        "label": (top.get("label") or node.get("label") or (node.get("partlabel") if not kind else "") or ""),
        "used": used(top["path"], kind, places) if not locked and why != "held" else None,
        "places": places,
        "why": why,
        # Taking away or erasing what is opened at start-up would leave the
        # PC waiting for it.
        "listed": bool(listed),
        # Found by its name, so another name would lose it too.
        "named": any(tag == "LABEL" or name.startswith("/dev/disk/by-label/") for tag, name in listed),
        "logical": str(node.get("partn") or "").isdigit() and facts["table"] == "dos" and int(node["partn"]) > 4,
    }


def is_empty(node):
    return not node.get("pttype") and not node.get("fstype") and not node.get("children")


def look_at_drive(node, common):
    plugged = bool(node.get("hotplug")) or bool(node.get("rm")) or node.get("tran") == "usb"
    parts = [n for n in node.get("children") or [] if n.get("type") == "part"]
    inside = {os.path.realpath(n["path"]) for n in nodes_of(node)}
    extended = any(str(n.get("parttype")) in ("0x5", "0xf", "0x85") for n in parts)
    facts = dict(common, plugged=plugged, system_disk=bool(inside & common["system"]), extended=extended, table=node.get("pttype") or "")
    size = int(node["size"])
    drive = {
        "id": drive_id(node),
        "seq": int(node.get("disk-seq") or 0),
        "dev": node["path"],
        "size": size,
        "sector": int(node.get("log-sec") or 512),
        "model": " ".join(str(node.get("model") or "").split()),
        "vendor": " ".join(str(node.get("vendor") or "").split()),
        "kind": drive_kind(node),
        "plugged": plugged,
        "readonly": bool(node.get("ro")),
        "table": node.get("pttype") or "",
        "system": facts["system_disk"],
        "extended": extended,
        # Taken as it is by something that doesn't go by its volumes, such as
        # a RAID or a lock with no header. It can look quite empty.
        "held": "",
        "volumes": [],
    }
    volumes = []
    # A stick made into one big FAT volume carries a pretend table, and the
    # kernel lists the whole drive a second time as a partition on it.
    echoes = [n for n in parts if not int(n.get("start") or 0)] if node.get("fstype") else []
    if len(echoes) == len(parts) and (node.get("fstype") or any(m[0] == node["path"] for m in common["mounts"])):
        # A file system straight on the drive, with no table of volumes.
        volumes.append(look_at_volume(node, facts, whole=True, echoes=echoes))
        drive["table"] = "whole"
    elif drive["table"] in ("gpt", "dos") or is_empty(node):
        for part in sorted(parts, key=lambda n: int(n.get("start") or 0)):
            volumes.append(look_at_volume(part, facts))
        volumes = [v for v in volumes if v["why"] != "extended"]
        volumes += free_space(drive, volumes, facts)
        volumes.sort(key=lambda v: v["start"])
    else:
        # A table of a kind only other systems use.
        for part in sorted(parts, key=lambda n: int(n.get("start") or 0)):
            volume = look_at_volume(part, facts)
            volume["why"] = volume["why"] or "table"
            volumes.append(volume)
        # Never blank, or it would look like an empty drive.
        drive["table"] = drive["table"] or "unreadable"
    if is_piece(node.get("fstype")) or node.get("piece"):
        drive["held"] = "set"
    elif drive["table"] != "whole" and holders(node):
        drive["held"] = "held"
    for volume in volumes:
        if not volume.get("free") and drive["held"]:
            volume["why"] = volume["why"] or drive["held"]
    if drive["held"]:
        volumes = [v for v in volumes if not v.get("free")]
    drive["volumes"] = volumes
    return drive


def holders(node):
    if any(n.get("type") != "part" for n in node.get("children") or []):
        return True
    try:
        return bool(os.listdir(f"/sys/class/block/{node['kname']}/holders"))
    except OSError:
        return False


def usable(drive):
    """Where volumes can go: past the table, and short of the copy of it."""
    end = drive["size"] - MIB
    if drive["table"] == "dos":
        end = min(drive["size"], 0xFFFFFFFF * drive["sector"])
    return MIB, end // MIB * MIB


def free_space(drive, volumes, facts=None):
    out = []
    first, last = usable(drive)
    at = first
    for volume in sorted(volumes, key=lambda v: v["start"]) + [{"start": last, "size": 0}]:
        end = volume["start"] // MIB * MIB
        if end - at >= SMALLEST_FREE:
            out.append({"free": True, "start": at, "size": end - at})
        at = max(at, -(-(volume["start"] + volume["size"]) // MIB) * MIB)
    return out


def unhex(text):
    """Undoes the \\xc3 that blkid writes for anything but plain letters."""
    return re.sub(rb"\\x([0-9a-f]{2})", lambda m: bytes([int(m[1], 16)]), text.encode()).decode("utf-8", "replace").strip()


def read_off(node):
    """What is written on one device. A drive that can't be read, or that
    could be two things at once, is marked so: taking it for an empty one
    would put a new table over whatever it holds."""
    try:
        done = subprocess.run(["blkid", "--probe", "--output", "udev", node["path"]], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.DEVNULL, env=tool_env(), timeout=30)
        code, said = done.returncode, done.stdout.decode("utf-8", "replace")
    except (OSError, subprocess.TimeoutExpired):
        code, said = 4, ""
    facts = dict(line.split("=", 1) for line in said.splitlines() if "=" in line)
    for what, name in WRITTEN.items():
        node[what] = unhex(facts[name]) if name in facts else None
    # It says "nothing found" just the same when it couldn't read at all.
    if code not in (0, 2) or (node.get("type") == "disk" and not node["pttype"] and not node["fstype"] and not can_be_read(node)):
        node["pttype"] = "unreadable"
        if node.get("type") == "disk":
            said = run("wipefs", "--no-act", "--noheadings", "--output", "TYPE", node["path"]) or ""
            node["piece"] = any(is_piece(kind.strip()) for kind in said.splitlines())


def can_be_read(node):
    """Both ends of a drive, where everything that says what it is lives."""
    size = int(node["size"] or 0)
    try:
        with open(node["path"], "rb", buffering=0) as device:
            for at in (0, max(0, size - MIB)):
                device.seek(at)
                left = min(MIB, size)
                while left:
                    got = len(device.read(left))
                    if not got:
                        return False
                    left -= got
    except OSError:
        return False
    return True


def read_tree():
    """Every block device. What a drive is called comes from udev, but what
    is written on it is read off the drive itself: udev looks again only a
    moment after something changes, and this must never be out of date."""
    said = run("lsblk", "--json", "--bytes", "--output", LSBLK)
    if said is None:
        return []
    tree = json.loads(said)["blockdevices"]
    if os.geteuid() == 0:
        for node in (n for top in tree for n in nodes_of(top)):
            if node.get("type") in ("disk", "part", "crypt") and not node["name"].startswith(("zram", "loop")):
                read_off(node)
    for node in (n for top in tree for n in nodes_of(top)):
        try:
            with open(f"/sys/class/block/{node['kname']}/partition", encoding="ascii") as number:
                node["partn"] = int(number.read())
        except (OSError, ValueError):
            pass
    return tree


def look():
    tree = read_tree()
    # A Windows disk Windows mode put together from pieces has more than one
    # parent, and lsblk then lists it under each.
    mounted = mounts()
    names = listed_at_start()
    system = set()
    for device, place, _, _ in mounted:
        if is_system_place(place) and device.startswith("/dev/") and not device.startswith("/dev/loop"):
            system |= parts_beneath(device) | {device}
    swapped = swaps()
    for device in swapped:
        if stat_is_block(device):
            system |= parts_beneath(device) | {device}
    # Every piece of a btrfs that is spread over several.
    whole = {}
    for node in (n for top in tree for n in nodes_of(top)):
        if node.get("fstype") == "btrfs" and node.get("uuid"):
            whole.setdefault(node["uuid"], set()).add(os.path.realpath(node["path"]))
    for pieces in whole.values():
        if pieces & system:
            for piece in pieces:
                system |= parts_beneath(piece) | {piece}
    common = {"mounts": mounted, "listed": names, "system": system, "swaps": swapped}
    drives = []
    for node in tree:
        if node.get("type") != "disk" or node["name"].startswith(("zram", "ram", "loop", "nbd", "fd")) or not int(node["size"] or 0):
            continue
        # The start-up areas some memory chips keep apart.
        if re.match(r"mmcblk\d+(boot|rpmb)", node["name"]):
            continue
        drives.append(look_at_drive(node, common))
    return {"drives": drives}


def stat_is_block(path):
    try:
        return stat.S_ISBLK(os.stat(path).st_mode)
    except OSError:
        return False


def smallest(volume):
    """The least a volume can be made, in bytes, with room for its table.
    None when its file system can't be made smaller."""
    path, kind = volume["top"], volume["fs"]
    inside = 0
    if volume["encrypted"]:
        inside = max(0, volume["size"] - device_size(path))
    if kind in ("ext2", "ext3", "ext4"):
        said = run("dumpe2fs", "-h", path)
        # From the start of a line, as the volume's own name is in there too.
        size = re.search(r"^Block size:\s*(\d+)", said or "", re.MULTILINE)
        least = re.search(r"minimum size of the filesystem:\s*(\d+)", run("resize2fs", "-P", path, timeout=300) or "")
        if not size or not least:
            return max(volume["used"] or 0, 0) * 11 // 10 + 64 * MIB + inside if volume["used"] is not None else None
        need = int(least[1]) * int(size[1])
    elif kind == "ntfs":
        said = run("ntfsresize", "--info", "--force", "--no-progress-bar", path, timeout=600)
        least = re.search(r"You might resize at (\d+) bytes", said or "")
        if not least:
            return None
        need = int(least[1])
    elif kind == "btrfs":
        if volume["used"] is None:
            return None
        need = max(volume["used"] * 11 // 10 + 512 * MIB, 300 * MIB)
    else:
        return None
    # A little to spare: at the very least a file system can be made, every
    # block is taken and nothing could be opened to write.
    need += max(16 * MIB, need // 100) + inside
    return min(volume["size"], max(SMALLEST_VOLUME, -(-need // MIB) * MIB))


def device_size(path):
    with open(path, "rb") as device:
        return device.seek(0, os.SEEK_END)


def health(drive):
    """What a drive says about itself."""
    out = {"state": "unknown"}
    said = run("smartctl", "--json", "--info", "--health", "--attributes", "--nocheck=standby", drive["dev"],
               ok=range(0, 256), timeout=30)
    try:
        facts = json.loads(said or "{}")
    except ValueError:
        return out
    if "power_mode" in facts or facts.get("smartctl", {}).get("exit_status", 0) & 2:
        return out
    passed = facts.get("smart_status", {}).get("passed")
    if passed is not None:
        out["state"] = "good" if passed else "failing"
    if "temperature" in facts:
        out["temperature"] = facts["temperature"].get("current")
    if "power_on_time" in facts:
        out["hours"] = facts["power_on_time"].get("hours")
    if "power_cycle_count" in facts:
        out["starts"] = facts["power_cycle_count"]
    out["serial"] = facts.get("serial_number", "")
    out["firmware"] = facts.get("firmware_version", "")
    nvme = facts.get("nvme_smart_health_information_log")
    if nvme:
        out["worn"] = nvme.get("percentage_used")
        out["written"] = nvme.get("data_units_written", 0) * 512000
        out["bad"] = nvme.get("media_errors")
        if passed and (nvme.get("critical_warning") or 0) != 0:
            out["state"] = "worry"
    for row in facts.get("ata_smart_attributes", {}).get("table", []):
        raw = row.get("raw", {}).get("value", 0)
        if row.get("id") in (5, 197, 198):
            out["bad"] = out.get("bad", 0) + raw
        elif row.get("id") in (177, 231, 233) and "worn" not in out and row.get("value", 0) <= 100:
            out["worn"] = 100 - row["value"]
    if out["state"] == "good" and ((out.get("worn") or 0) >= 90 or (out.get("bad") or 0) > 0):
        out["state"] = "worry"
    return out
