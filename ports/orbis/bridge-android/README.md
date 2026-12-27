# Robdux Bridge for Android

![Phone connected to a PS4 console](app/src/main/res/drawable-nodpi/bridge_banner.webp)

Start and verify the **Robdux ABI bridge v6** on your jailbroken PS4 directly from your Android phone over local Wi-Fi — no PC needed after a console reboot.

## Features

- **One-tap remote start:** Sends the SHA-256-verified `ps4debug-ng-1.3.5-robdux-bridge-v6.bin` payload to GoldHEN BinLoader (TCP port `9090`).
- **True read-only kernel verification:** Checks debugger port `744` (`ps4debug-NG` version, branding, firmware table `5.05`–`14.05`, `CMD_KERN_BASE`, and read-only `CMD_KERN_READ` of `sysents` slots `0`, `257`, `263`, and `264`) before reporting **Active** or **Already active**. Never writes to kernel memory and never mistakes an open port or stock `ps4debug-NG` for Robdux bridge v6.
- **No double-loading:** Checks port `744` first and refuses to send a second payload if port `744` is already occupied. Never sends an empty probe to port `9090`.
- **Multiple PS4 profiles:** Add, switch, rename, update IP, and remove consoles locally. Starts completely empty on a fresh install.
- **Future-proof ABI bridge selector:** Uses the bundled v6 payload by default, with an optional **Choose .bin** picker (and one-tap **Use built-in v6** reset) so newer bridges can be loaded without rebuilding the APK.
- **Swedish & English UI:** Follows the phone language automatically, with an in-app **EN / SV** toggle.
- **Local-only & private:** Strictly bound to local Wi-Fi/Ethernet on the same LAN subnet (no VPN, no DNS, no background scanning, no cloud backup, and no hardcoded IP addresses).

## Usage

1. Enable **GoldHEN BinLoader (port 9090)** on your PS4 and connect your phone to the same local Wi-Fi (without VPN).
2. Open **Robdux Bridge** and tap **Add PS4** / **Lägg till PS4** to enter a name and your PS4's private IPv4 address.
3. Tap **Start bridge** / **Starta bryggan**.
4. Once the app shows **Active** / **Aktiv** (or **Already active** / **Redan aktiv**), open **Robdux** on your PS4.

## Building from source

Place the verified v6 payload (`3,186,672` bytes, SHA-256 `476729ed2ed38b43b8b0bac45eb2b04a88d44234453aa566f6eda2774ae961c0`) into `app/src/main/assets/ps4debug-ng-1.3.5-robdux-bridge-v6.bin`, then build and run unit tests with JDK 17:

```sh
cd ports/orbis/bridge-android
./gradlew testDebugUnitTest assembleDebug
```

The debug APK is written to `app/build/outputs/apk/debug/app-debug.apk`.
