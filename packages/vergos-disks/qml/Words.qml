pragma Singleton

import QtQuick
import Vergos.Disks
import Vergos.UI as UI

// What drives, volumes, changes and mishaps are called.
QtObject {
    id: words

    function driveIcon(drive) {
        return drive.kind === "usb" || drive.kind === "card" ? "usb" : "drive";
    }

    // The PC's own drive is the one it runs from. Others go by their maker's
    // name when there is more than one of a kind to tell apart.
    function driveName(drive, drives) {
        const kindOf = d => d.plugged ? (d.kind === "card" ? "card" : d.size < 300e9 ? "stick" : "plugged") : "inside";
        const kind = kindOf(drive);
        const alike = drives.filter(d => kindOf(d) === kind);
        if (alike.length > 1 && !drive.system && drive.model.length > 0) {
            return drive.model;
        }
        return kind === "card" ? qsTr("Memory card") : kind === "stick" ? qsTr("USB stick") : kind === "plugged" ? qsTr("USB drive") : qsTr("Internal drive");
    }
    function driveKind(drive) {
        const size = Disks.size(drive.size);
        switch (drive.kind) {
        case "ssd": return qsTr("%1 SSD").arg(size);
        case "hdd": return qsTr("%1 hard drive").arg(size);
        case "card": return qsTr("%1 memory card").arg(size);
        default: return qsTr("%1 USB").arg(size);
        }
    }
    function degrees(celsius) {
        const value = UI.RegionFormat.fahrenheit ? celsius * 9 / 5 + 32 : celsius;
        return Number(Math.round(value)).toLocaleString(Qt.locale(UI.RegionFormat.numeric), "f", 0) + (UI.RegionFormat.fahrenheit ? " °F" : " °C");
    }
    function healthWord(facts) {
        switch (facts?.state) {
        case "good": return qsTr("Healthy");
        case "worry": return qsTr("Wearing out");
        case "failing": return qsTr("Failing. Copy your files off it now");
        default: return "";
        }
    }
    function driveLine(drive, facts) {
        const word = healthWord(facts);
        const known = word.length === 0 ? (drive.plugged ? qsTr("Plugged in") : "")
            : facts.temperature > 0 && facts.state !== "failing" ? qsTr("%1, %2").arg(word).arg(degrees(facts.temperature)) : word;
        return known.length > 0 ? qsTr("%1. %2").arg(driveKind(drive)).arg(known) : driveKind(drive);
    }

    function volumeName(volume) {
        if (volume.free) {
            return qsTr("Free space");
        }
        if (volume.why === "startup" || volume.type === "startup") {
            return qsTr("Start-up");
        }
        if (volume.why === "system" && (volume.places.includes("/") || volume.places.length === 0 || /^vergos/.test(volume.label))) {
            return "VERGOS";
        }
        if (volume.type === "microsoft") {
            return qsTr("Kept by Windows");
        }
        if (volume.type === "recovery") {
            return qsTr("Windows recovery");
        }
        return volume.label.length > 0 ? volume.label : qsTr("No name");
    }
    function formatName(fs) {
        const names = { vfat: "FAT32", ntfs: "NTFS", exfat: "exFAT", btrfs: "Btrfs", xfs: "XFS", swap: qsTr("Swap"), iso9660: "ISO 9660" };
        return names[fs] ?? (fs.length > 0 ? fs : qsTr("Not one VERGOS knows"));
    }
    function format(volume) {
        return volume.locked ? qsTr("Locked") : volume.encrypted ? qsTr("%1, locked with a password").arg(formatName(volume.fs)) : formatName(volume.fs);
    }
    function noteWord(note) {
        return note === "new" ? qsTr("New") : note === "resized" ? qsTr("Resized") : note === "erased" ? qsTr("Erased") : note === "renamed" ? qsTr("Renamed") : "";
    }
    function leftAlone(why) {
        return why === "set" ? qsTr("This is one part of a volume spread over several drives, so it can't be changed on its own.")
            : qsTr("Something else on this PC is using this, such as a virtual machine, so it has to stay as it is.");
    }
    // Why nothing can be done to a volume, or how full it is.
    function volumeLine(volume) {
        switch (volume.why) {
        case "startup": return qsTr("Your PC starts from here. It has to stay as it is.");
        case "system": return volume.places.includes("/") || volume.places.length === 0
            ? qsTr("VERGOS is running from here, so it can't be changed right now. To resize it, start your PC from a VERGOS USB stick.")
            : qsTr("VERGOS is using this, so it can't be changed right now.");
        case "held":
        case "set": return leftAlone(volume.why);
        case "table": return qsTr("This drive is laid out in a way Disks doesn't know, so its volumes have to stay as they are.");
        }
        if (volume.used >= 0) {
            return qsTr("%1 free of %2").arg(Disks.size(volume.size - volume.used)).arg(Disks.size(volume.size));
        }
        return Disks.size(volume.size);
    }

    function opensWith(fs) {
        return fs === "ntfs" ? qsTr("VERGOS and Windows") : fs === "exfat" ? qsTr("Anything") : qsTr("VERGOS only");
    }

    function changeTitle(change) {
        const name = change.subject;
        switch (change.what) {
        case "resize": return (change.size > change.from ? qsTr("Grow %1 from %2 to %3") : qsTr("Shrink %1 from %2 to %3")).arg(name).arg(Disks.size(change.from)).arg(Disks.size(change.size));
        case "rename": return change.name.length > 0 ? qsTr("Rename %1 to %2").arg(name).arg(change.name) : qsTr("Take the name off %1").arg(name);
        case "check": return qsTr("Check %1 for errors").arg(name);
        case "format": return qsTr("Erase %1 on %2").arg(name).arg(change.driveName);
        case "remove": return qsTr("Remove %1 from %2").arg(name).arg(change.driveName);
        case "wipe": return qsTr("Erase all of %1").arg(change.driveName);
        default: return change.name.length > 0 ? qsTr("Make %1, %2").arg(change.name).arg(Disks.size(change.size)) : qsTr("Make a volume, %1").arg(Disks.size(change.size));
        }
    }
    function changeDetail(change) {
        const gone = change.holds > 0 ? qsTr("Deletes everything on it, %1").arg(Disks.size(change.holds)) : qsTr("Deletes everything on it");
        switch (change.what) {
        case "resize": return change.wasOpen ? qsTr("Your files stay where they are. It closes while this runs") : qsTr("Your files stay where they are");
        case "rename": return qsTr("Your files stay where they are");
        case "check": return change.system ? qsTr("Only looks. Nothing on it is changed") : qsTr("It closes while this runs, and what can be put right is");
        case "format": return change.name.length > 0 ? qsTr("%1. Then named %2").arg(gone).arg(change.name) : gone;
        case "remove": return gone;
        case "wipe": return qsTr("Deletes every volume and everything on them");
        default: return change.lock ? qsTr("In the free space on %1. For %2, locked with a password").arg(change.driveName).arg(opensWith(change.fs))
            : change.fs === "exfat" ? qsTr("In the free space on %1. Opens on anything").arg(change.driveName)
            : change.fs === "ntfs" ? qsTr("In the free space on %1. For VERGOS and Windows").arg(change.driveName)
            : qsTr("In the free space on %1. For VERGOS only").arg(change.driveName);
        }
    }
    // How a finished step went, in the working list.
    function stepWord(step, change) {
        switch (step.state) {
        case "start": return qsTr("Working on it");
        case "done":
            return step.note === "clean" ? qsTr("Done. No errors found")
                : step.note === "mended" ? qsTr("Done. Errors were found and put right")
                : step.note === "bad" ? (change.fs === "ntfs" ? qsTr("Errors were found. Open it on a Windows PC to put them right") : qsTr("Errors were found that Disks can't put right. Copy your files off it"))
                : qsTr("Done");
        case "failed": return reason(step);
        default: return Disks.state === "failed" ? qsTr("Not started") : qsTr("Waiting");
        }
    }
    // What a step had done before it failed.
    function partly(step) {
        switch (step.partly) {
        case "erased": return qsTr("What was on it has already been erased.");
        case "made": return qsTr("The new volume is there, but it isn't ready to use yet.");
        case "resized": return qsTr("It was only partly resized. Your files are still on it.");
        default: return "";
        }
    }
    function reason(step) {
        switch (step.why) {
        case "gone": return qsTr("The drive was unplugged. Check what is on it before you use it again");
        case "open": return step.detail.length > 0 ? qsTr("It is still open in %1. Close that and try again").arg(step.detail) : qsTr("Something still has it open. Close it and try again");
        case "busy": return qsTr("Something else is changing this drive. Try again in a moment");
        case "changed": return qsTr("The drive isn't the way it was when you made the list");
        case "full": return qsTr("Its files need more room than that");
        case "damaged": return qsTr("It has errors that have to be put right first");
        case "windows": return qsTr("Windows didn't close this volume properly. Start Windows, shut it down fully and try again");
        case "write": return qsTr("The drive wouldn't take what was written to it. It may be failing");
        case "table": return qsTr("The drive's list of volumes couldn't be written");
        case "password": return qsTr("That password doesn't open it");
        case "inuse": return qsTr("It can't be checked while it is in use");
        case "missing": return qsTr("Part of Disks is missing. Install any updates and try again");
        case "system":
        case "startup": return qsTr("Your PC is running from it");
        case "held": return qsTr("Something else on this PC is using it");
        case "listed": return qsTr("Your PC opens it each time it starts");
        case "readonly": return qsTr("The drive can't be written to. Look for a lock switch on its side");
        default: return qsTr("Something went wrong with it");
        }
    }
}
