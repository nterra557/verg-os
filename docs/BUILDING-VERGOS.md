# Building VERGOS

This is the VERGOS 0.2 image: Debian 13, KDE Plasma 6, Kicksecure hardening, the Tide look, rustyfiles as the file manager, Wine for `.exe` and `.msi` files, and optional Waydroid Android apps that stay off until turned on. The ISO command is still `./build-iso.sh`. The image now enables i386 and installs wine32.

The ISO is built with Docker. A full build downloads several gigabytes of Debian packages and needs a lot of disk. On the development PC (i5-12400F, 32 GB RAM) that is the intended machine.

## Windows PC (Docker Desktop and WSL 2)

1. Install [Docker Desktop](https://www.docker.com/products/docker-desktop/) and turn on the WSL 2 backend.
2. Give Docker enough disk: Settings → Resources. Leave at least 80 GB free on the drive that holds Docker's disk image. The first ISO is about 3 GB; the builder, package cache and scratch volume need much more while the image is assembled.
3. Give Docker enough memory. 16 GB is comfortable; 10 GB is the build's own cap.
4. Clone this repository and open **WSL 2** (Ubuntu) in that folder. Building from PowerShell also works with `.\build-iso.ps1`, but WSL is closer to the Linux build.

```sh
git clone https://github.com/nterra557/verg-os.git
cd verg-os
git checkout cursor/vergos-0.1-integration-6157   # until this lands on main
./build-iso.sh
```

The ISO is written to `out/vergos-<version>-amd64.iso`, with a `.sha256` beside it.

PowerShell, from the repo folder:

```powershell
.\build-iso.ps1
```

`build-iso.ps1` still runs the container as `--privileged`. Prefer `./build-iso.sh` inside WSL 2, which does not.

### Useful build flags

| Command | What it does |
| --- | --- |
| `./build-iso.sh` | Full live ISO |
| `./build-iso.sh --packages` | Build only packages that changed from `main` |
| `VERGOS_ALL=1 ./build-iso.sh --packages` | Build every VERGOS package, no ISO |
| `VERGOS_ONLY="vergos-wine vergos-base" ./build-iso.sh --packages` | Build named packages |
| `./build-iso.sh --incremental` | Reuse the last image tree |

The first build compiles patched Debian packages (Calamares, KDE libraries, LibreOffice) and can take a long time. Later builds reuse `vergos-cache`, `vergos-rebuilds` and `vergos-ccache`.

### After the ISO exists

```sh
sha256sum -c out/vergos-*-amd64.iso.sha256
```

Write it to a USB stick (8 GB or larger) with Rufus, balenaEtcher, or:

```sh
sudo dd if=out/vergos-0.1.71-amd64.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

Use the real ISO filename from `out/`. Boot the stick, then choose **Try VERGOS** or **Install VERGOS**.

## Build checks restored in this tree

The public snapshot omitted `tools/game-lib.sh`, `tools/check-apps.py`, `tools/check-wheels.py` and `tools/check-showme.py`. Those files are reconstructed here so `./build-iso.sh` can start. They are original replacements: the wrapper yields CPU while a game is running, pinned apps must exist, wheel handlers must accept the touchpad, and Help's Show me names must match Settings.

## What this environment could not finish

A cloud VM can install Docker and start the builder image. A full ISO still needs more RAM and time than that VM reliably has, and the user's PC is the machine that should produce the stick image. If a full ISO is missing, build the changed packages with:

```sh
VERGOS_ONLY="vergos-wine vergos-android vergos-base vergos-branding vergos-settings vergos-installer vergos-desktop vergos-store vergos-live vergos-rustyfiles vergos-files vergos-help" ./build-iso.sh --packages
```

## Licence and upstream

VERGOS's own code stays GPL-3.0-or-later. The original copyright holders stay named in the licence files. Debian, Kicksecure, KDE Plasma and Wine keep their own licences.
