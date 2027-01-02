# rustyfiles as the default file manager

This fork ships [rustyfiles](https://rustyfiles.com) 1.3.5 as the default
file manager and no longer builds the VERGOS Files application.

## Source and pin

| | |
| --- | --- |
| Version | 1.3.5 (Linux public beta, x86-64) |
| Package | `packages/vergos-rustyfiles` |
| Official download | `https://github.com/gelenmedya/rustyfiles/releases/download/v1.3.5/rustyfiles-linux-x86_64.deb` |
| SHA-256 | `db07a72e9d6dbcc4235c48d9936bae36d86751d081bd61a80353f4bd919c5f89` |
| Licence | MIT, © 2026 Özer Güzel (gelenmedya) |

The `.deb` is vendored and checked at package build time against that hash
and against the `rustyfiles-linux-SHA256SUMS` file from the same GitHub
release. Get rustyfiles only from [rustyfiles.com](https://rustyfiles.com)
or [github.com/gelenmedya/rustyfiles](https://github.com/gelenmedya/rustyfiles).
**rustyfiles.org is not the project** and has served a copy with a hidden
crypto miner.

The fork stays GPL-3.0-or-later. rustyfiles itself stays MIT; its copyright
and licence travel with `vergos-rustyfiles`.

## What opens folders now

- Default handler for `inode/directory`
- Super+E / Win+E
- Start menu, taskbar pin, Start footer, desktop icons (Home, This computer, Recycle Bin)
- Run dialog `explorer`
- Settings storage pages, Voice "show in folder", Task Manager "open file location", device plug-in dialogs
- `org.freedesktop.FileManager1` (`ShowFolders` / `ShowItems`)

`vergos-files` remains as a compatibility launcher so older callers still
open a folder. It maps `vergos:computer` to `/` and `trash:` to the user's
Trash folder.

Open and Save dialogs stay with VERGOS's own portal (`vergos-portal`).
The Linux beta of rustyfiles does not replace those dialogs.

Dolphin stays installed for KDE services and is hidden from menus.

## Features lost with VERGOS Files

These belonged to the Files application and are not in the Linux beta of
rustyfiles:

- The VERGOS Files window layout, Home page, and `vergos:` places other than opening `/` or Home
- Cloud drives (rclone) managed inside Files
- Mapped network drives, stored passwords, and the reconnect service
- Advanced protection: safe box for unknown programs, and Remove personal details
- Rewind / previous versions inside Files (Backup still keeps its own restic tags)
- Format removable drive from Files (`--format`); Backup falls back to opening the mount or Disks
- Audio CD browsing through `kio-audiocd`
- Files' own progress button on the taskbar for desktop copies
- Windows-mode "open as administrator" Files windows (`admin:`); the folder opens unelevated
- Help pages under using/files still describe the old Files app

Windows-mode shared folders are configured in Windows mode itself; they
did not depend on the Files process.

## Linux beta limits

Upstream documents the Linux build as a public beta. Known upstream issue:
on some Intel graphics, text can show as white squares
([#4156](https://github.com/gelenmedya/rustyfiles/issues/4156)). The Dock,
Start and desktop shell of rustyfiles are Windows-only; VERGOS keeps its
own Plasma shell.
