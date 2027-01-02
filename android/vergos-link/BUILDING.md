# Building VERGOS Link

VERGOS Link is the Android app that pairs a phone with a VERGOS PC.
The application id is `org.vergos.link`.

## Requirements

- JDK 17 or 21
- Android SDK with `platforms;android-37.0` and `build-tools;37.0.0`
- Gradle 9.8 or the wrapper, once it is generated

## Build

```sh
cd android/vergos-link
sdkmanager "platforms;android-37.0" "build-tools;37.0.0" "platform-tools"
gradle :app:assembleRelease
```

The APK is written to `app/build/outputs/apk/release/`.
If no release key is configured, Gradle signs the release build with the
debug key. That APK is acceptable for testing and for a first GitHub
release attachment; install it on the phone with unknown sources allowed.

## Pairing

1. On the PC, mark the Wi-Fi network as Home.
2. Open Settings, then Phone, then Link a device.
3. On the phone, open VERGOS Link and choose Link a PC.
4. Confirm the same six-digit code on both screens.

The PC service speaks `vergos.identity` and `vergos.pair.*`. This app uses
those same packet names.
