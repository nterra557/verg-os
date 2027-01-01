# Android apps (optional)

Wild OS can run Android apps through [Waydroid](https://waydro.id). This is
**off by default**: the container does not start, and no Android image is
downloaded, until you turn it on.

## Turn it on or off

- **Settings > Apps > Android apps**
- The **Android apps** tile in Quick settings (Win+A)
- `wildos-android enable --gui` / `wildos-android disable --gui`

The first time it is turned on, the administrator password is asked, then
Waydroid downloads a **LineageOS-based vanilla image** (no Google apps).
Progress and errors are shown in a dialog. Installed Android apps appear in
Start, as Waydroid registers them.

Double-click an `.apk` (`application/vnd.android.package-archive`) to install
it. If Android apps are off, you are asked to turn them on first.

## Hardware

### NVIDIA, including the GeForce GT 730

The proprietary NVIDIA driver (including the legacy driver used by a GT 730)
does not give the Android container a usable gralloc/EGL stack. When an
NVIDIA GPU is detected, Wild OS sets:

```
ro.hardware.gralloc=default
ro.hardware.egl=swiftshader
```

Apps can still open. **Games and other 3D apps will be slow.**

### ARM-only apps

The Waydroid image on a PC is **x86_64**. Apps that ship only ARM native
code will not run. An ARM translation layer is **not included**:

- Intel **libhoudini** and Google **libndk_translation** are proprietary and
  not legally redistributable in this image.
- If you choose to add a translator yourself, that is unsupported. A common
  community tool is [waydroid_script](https://github.com/casualsnek/waydroid_script);
  read its licence and the translator's licence before using it.

## Google Play

Google Play is **not bundled**. The image is vanilla LineageOS.

If you want Play services, you must add them yourself, at your own risk, and
you must follow Google's terms. Typical community steps (unsupported):

1. Turn Android apps on and wait until they work.
2. Use a tool such as waydroid_script to install OpenGApps or MindTheGapps
   into the existing Waydroid image, or re-initialise with a GAPPS image
   (`sudo waydroid init -s GAPPS -f`) after turning Android apps off.
3. Register the device with Google if Play asks.

Wild OS will not download Google apps for you.

## Kernel and Kicksecure

Debian 13's kernel builds Android binder as the `binder_linux` module.
The helper loads it only when Android apps are turned on, with
`devices=binder,hwbinder,vndbinder`, and mounts binderfs when the kernel
offers it. The module is not loaded at boot while Android apps are off.

Kicksecure hardening that matters here:

| Hardening | What Wild OS does |
| --- | --- |
| Binder module not loaded at boot | Loaded only while Android apps are on |
| AppArmor | Waydroid's own profiles (`lxc-waydroid`, `android_app`) stay in force |
| User namespaces | Left as Wild OS already has them (Store apps need them). If they are off, enable fails with a message |
| IPv4 forwarding | Turned on only while Android apps are on, so the container can reach the network. Turned off with Android apps |
| nftables | Waydroid adds its own container NAT rules while it runs |

**Security trade-off:** while Android apps are on, this PC loads the binder
driver, runs an LXC container with Android, and forwards IPv4 for that
container. Android apps are a separate system; treat APKs like any other
software from outside the Store. Turning Android apps off stops the
container and unloads the extra sysctl file.

## Credits

- [Waydroid](https://github.com/waydroid/waydroid) (GPL-3.0)
- [LineageOS](https://lineageos.org) images downloaded by Waydroid
- Debian packages `waydroid`, `libgbinder`, `python3-gbinder` from trixie-backports

Wild OS's own code in this package is GPL-3.0-or-later.
