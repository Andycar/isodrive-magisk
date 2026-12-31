#!/usr/bin/env bash

set -euo pipefail

build_mode="${1:-release}"

cd "$(dirname "$0")"

pushd native
rm -fr libs obj
debug_mode=1
if [[ "$build_mode" == "release" ]]; then
    debug_mode=0
fi
ndk-build -j4 NDK_DEBUG=$debug_mode
popd

rm -rf out
mkdir -p out
cp -af magisk-module out
mv -fT native/libs out/magisk-module/libs
(cd out/magisk-module && zip -r9 ../magisk-module-release.zip .)

gradle_task="assembleDebug"
apk_dir="app/build/outputs/apk/debug"
if [[ "$build_mode" == "release" ]]; then
    gradle_task="assembleRelease"
    apk_dir="app/build/outputs/apk/release"
fi

./gradlew --configure-on-demand ":app:${gradle_task}"
apk_path=$(find "$apk_dir" -name "*.apk" | head -n1)
cp -af "$apk_path" out/IsoDriveUI.apk