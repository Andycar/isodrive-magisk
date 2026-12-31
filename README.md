# IsoDrive Magisk and IsoDriveUI

This repository builds a rooted Android USB image tool and its companion app. Install the module ZIP through Magisk and reboot. Install IsoDriveUI separately and grant it root access. App version 1.1 checks for the module's UEFI capability marker before sending commands. Update the module to 2.2 or newer first.

## Boot a PC from an image

1. Start with Android in ADB, MTP or MTP with ADB mode. Select a bootable hybrid ISO or disk image in shared storage. Keep it unchanged while the PC is using it.
2. In IsoDriveUI, leave **UEFI disk (read-only)** selected and tap **Mount**. USB ADB and MTP disconnect during this session.
3. Connect a data cable directly to the PC and open the firmware boot menu during startup. The LarkBox X N100 test used a rear USB-A port and F7. Restart promptly as Samsung can drop the data connection after about two minutes.
4. After the PC releases the image, unplug for at least three seconds. The background monitor restores the previous USB mode, including ADB if originally enabled. Allow a few more seconds for Android to configure it. Tap **Restore USB** for manual recovery.

UEFI mode targets Samsung One UI with ConfigFS at `/config/usb_gadget/g1`, configuration `b.1`, mass storage support and a USB-C port exposed at `/sys/class/typec/port0`. It presents one read-only disk with USB IDs `0525:a4a5`. It serves the original file directly. SELinux on the tested phone denied kernel reads of a copy in /data/adb. The prototype booted Ubuntu Mini on the LarkBox. Other images and hardware may behave differently.

The monitor runs inside the executable independently of the app. It waits for the first connection and checks whether the USB-C partner disappears for about two seconds. Data resets with the partner still present are ignored. A PC that cuts port power during reboot may also trigger restoration. If the monitor stops, use manual restore. The session saves the previous USB mode, identifiers and image information in /data/adb/isodrive-session. Avoid other USB switching tools during a session.

## Command line

Run locally in an Android root shell. ADB will disconnect.

```sh
isodrive --uefi /storage/emulated/0/IMG/ubuntu.iso
isodrive --status
isodrive --restore
```

The app reads `isodrive --session` while visible. Values are `session=idle`, `session=watching` or `session=manual`. They report session and monitor state. Successful firmware detection requires a separate check on the PC.

For the original CLI, use `isodrive FILE [-rw|-cdrom] [-configfs|-usbgadget]`. In the app, clear the UEFI option to access those settings. Run `isodrive` without arguments to unmount a traditional image or restore a UEFI session. Traditional mounts require manual unmounting.

## GitHub Actions signing

In **Actions → Main → Run workflow**, select `master`, `main` or the implementation branch `feature/uefi-auto-restore`. Download **IsoDriveUI-apk** and extract `IsoDriveUI.apk`. Pushes to master and main also publish signed APKs. Pull requests test signing with an ephemeral certificate and only retain the unsigned app artifact. The Magisk ZIP is independent of APK signing.

The release job uses two [repository Actions secrets](https://github.com/Andycar/isodrive-magisk/settings/secrets/actions). Set them once. Keep an offline backup of the keystore and its password. Never commit either file.

| Secret | Value |
| --- | --- |
| `ISODRIVE_KEYSTORE_BASE64` | Single-line Base64 of a PKCS12 keystore containing a single signing key |
| `ISODRIVE_KEYSTORE_PASSWORD` | Password shared by the keystore and private key |

The signing job verifies the APK against the public certificate fingerprint pinned in `.github/workflows/main.yml`. Missing credentials or an unexpected signer stop publication. Forks must configure their own key and update `RELEASE_SHA256` to the corresponding lowercase SHA-256 digest without separators.

Android requires a matching signing certificate for in-place updates. If switching from a differently signed build, back up any data you need and uninstall that version once. Keep using the same keystore for subsequent builds. Each new workflow run increments the Android version code using the workflow run number. Retrying an existing run keeps its version code.

## Build and test

Use JDK 17, Android SDK 34, an Android NDK with ndk-build on PATH, and zip. Initialize the pinned upstream sources before building.

```sh
git submodule update --init native/jni/isodrive
python3 tests/test_session.py
bash build.sh debug
```

The simulation needs Python 3 and clang++. It exercises the session shell and native monitor against temporary files without changing USB. The build outputs `out/magisk-module-release.zip` and `out/IsoDriveUI.apk`. Omit `debug` for a release build. Sign the release APK with your own key before installation. For just the app run `./gradlew --configure-on-demand :app:assembleDebug`.

Based on [Marcel Nitan's isodrive](https://github.com/nitanmarcel/isodrive) and [isodrive-magisk](https://github.com/nitanmarcel/isodrive-magisk), inspired by [ISODriveUT](https://github.com/fredldotme/ISODriveUT). See [LICENSE](LICENSE).
