R"SESSION(
#!/system/bin/sh
# Run locally from Termux. USB ADB disconnects during start.
set -eu
umask 077
G=/config/usb_gadget/g1
C=$G/configs/b.1
F=$G/functions/mass_storage.0
L=$F/lun.0
D=/data/adb/isodrive-session
ISO=${2:-}
fail() { echo "$*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || fail "Root required"
status() {
    u=$(cat "$G/UDC")
    echo "UDC=$u"
    echo "USB $(cat "$G/idVendor"):$(cat "$G/idProduct")"
    if [ -n "$u" ]; then cat "/sys/class/udc/$u/state"; fi
    for p in "$C"/*; do
        [ -L "$p" ] || continue
        echo "${p##*/} -> $(readlink "$p")"
        if [ -d "$p/lun.0" ]; then
            for k in file ro cdrom; do echo "$k=$(cat "$p/lun.0/$k")"; done
        fi
    done
}
unbind() {
    if [ -n "$(cat "$G/UDC")" ]; then echo "" > "$G/UDC"; fi
    [ -z "$(cat "$G/UDC")" ] || fail "Cannot unbind USB"
}
load_image() {
    if [ -n "$(cat "$L/file")" ]; then echo "" > "$L/file"; fi
    echo "$1" > "$L/cdrom"
    echo 1 > "$L/ro"
    printf '%s\n' "$2" > "$L/file"
    [ "$(cat "$L/cdrom")$(cat "$L/ro")" = "${1}1" ]
    [ "$(cat "$L/file")" = "$2" ]
}
set_ids() {
    echo "$1" > "$G/idVendor"
    echo "$2" > "$G/idProduct"
    [ "$(cat "$G/idVendor")" = "$1" ] && [ "$(cat "$G/idProduct")" = "$2" ] || fail "USB ID mismatch"
}
restore() {
    [ -f "$D/ready" ] || fail "No saved session"
    [ "$(cat "$D/boot")" = "$(cat /proc/sys/kernel/random/boot_id)" ] || fail "Reboot detected. Saved session is stale."
    setprop sys.usb.config none
    sleep 1
    unbind
    read -r vid pid < "$D/ids"
    set_ids "$vid" "$pid"
    if [ -L "$C/f1" ] && [ "$(readlink -f "$C/f1")" = "$F" ]; then
        rm "$C/f1"
    fi
    if [ -L "$C/mass_storage.0" ] && [ "$(readlink -f "$C/mass_storage.0")" = "$F" ]; then
        rm "$C/mass_storage.0"
    fi
    if [ -f "$D/created" ]; then
        if [ -d "$F" ]; then rmdir "$F"; fi
    else
        read -r cdrom ro < "$D/flags"
        if [ -n "$(cat "$L/file")" ]; then echo "" > "$L/file"; fi
        echo "$cdrom" > "$L/cdrom"
        echo "$ro" > "$L/ro"
        original=$(cat "$D/original")
        if [ -n "$original" ] && [ -r "$original" ]; then
            printf '%s\n' "$original" > "$L/file"
        fi
        if grep -q '^mass_storage.0 mass_storage.0$' "$D/links"; then
            ln -s "$F" "$C/mass_storage.0"
        fi
    fi
    mode=$(cat "$D/mode")
    setprop sys.usb.config "$mode"
    sleep 3
    status
    if [ ! -f "$D/created" ] && [ "$(cat "$L/file")" != "$original" ]; then
        echo "Previous image unavailable. Restored USB without media." >&2
    fi
    while read -r name fn; do
        [ "$(readlink -f "$C/$name")" = "$G/functions/$fn" ] || fail "Unexpected link $name"
    done < "$D/links"
    [ "$(cat "$G/UDC")" = "$(cat "$D/udc")" ] || fail "USB restore failed"
    [ "$(cat "$G/idVendor") $(cat "$G/idProduct")" = "$(cat "$D/ids")" ] || fail "USB IDs changed during restore"
    rm "$D/ids"
    rm -f "$D/created" "$D/mode" "$D/flags" "$D/image"
    rm "$D/ready" "$D/links" "$D/udc" "$D/boot" "$D/original"
    rmdir "$D"
}
case ${1:-} in
    status) status; exit ;;
    restore) restore; exit ;;
    uefi) ;;
    *) fail "Unknown action" ;;
esac
[ -f "$ISO" ] && [ -s "$ISO" ] && [ -r "$ISO" ] || fail "Missing or unreadable ISO"
if [ -f "$D/ready" ] && [ "$(cat "$D/boot")" != "$(cat /proc/sys/kernel/random/boot_id)" ]; then
    mv "$D" "$D.stale.$$"
fi
[ ! -e "$D" ] || fail "Session exists. Check status and restore first."
u=$(cat "$G/UDC")
[ -n "$u" ] && [ -d "/sys/class/udc/$u" ] || fail "No active USB controller"
mode=$(getprop sys.usb.config)
case "$mode" in adb|mtp|mtp,adb) ;; *) fail "Use adb or mtp mode before starting" ;; esac
mkdir "$D"
cleanup() {
    trap - EXIT INT TERM HUP
    if [ -f "$D/ready" ]; then
        echo "Rolling back USB" >&2
        restore
    else
        rm -f "$D/created" "$D/mode" "$D/flags" "$D/image" "$D/ids" "$D/links" "$D/udc" "$D/boot" "$D/original"
        rmdir "$D"
    fi
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
echo "$u" > "$D/udc"
cat /proc/sys/kernel/random/boot_id > "$D/boot"
for p in "$C"/*; do
    [ -L "$p" ] || continue
    target=$(readlink -f "$p")
    case "${p##*/}:${target##*/}" in
        f[0-9]:ffs.adb|f[0-9]:ss_mon.etc|f[0-9]:ffs.mtp|f[0-9]:ss_acm.0|f[0-9]:ss_mon.mtp|mass_storage.0:mass_storage.0) ;;
        *) fail "Unexpected USB interface $p" ;;
    esac
    echo "${p##*/} ${target##*/}"
done > "$D/links"
[ -s "$D/links" ] || fail "No interfaces found"
echo "$mode" > "$D/mode"
printf '%s\n' "$ISO" > "$D/image"
if [ -d "$F" ]; then
    original=$(cat "$L/file")
    if [ -n "$original" ]; then
        [ -r "$original" ] && [ "$(cat "$L/ro")" = 1 ] || fail "Refusing to replace writable or unavailable media"
    fi
    printf '%s\n' "$original" > "$D/original"
    echo "$(cat "$L/cdrom") $(cat "$L/ro")" > "$D/flags"
else
    touch "$D/created" "$D/original"
fi
echo "$(cat "$G/idVendor") $(cat "$G/idProduct")" > "$D/ids"
touch "$D/ready"
setprop sys.usb.config none
sleep 1
unbind
while read -r name fn; do
    [ -L "$C/$name" ] || continue
    [ "$(readlink -f "$C/$name")" = "$G/functions/$fn" ] || fail "USB configuration changed"
    rm "$C/$name"
done < "$D/links"
if [ -f "$D/created" ]; then mkdir "$F"; fi
set_ids 0x0525 0xa4a5
load_image 0 "$ISO"
ln -s "$F" "$C/f1"
echo "$u" > "$G/UDC"
sleep 3
status
[ "$(cat "$G/UDC")" = "$u" ]
[ "$(readlink -f "$C/f1")" = "$F" ]
[ "$(cat "$L/file")" = "$ISO" ]
[ "$(cat "$L/cdrom")$(cat "$L/ro")" = 01 ]
for p in "$C"/*; do
    if [ -L "$p" ] && [ "$p" != "$C/f1" ]; then fail "Extra USB interface"; fi
done
trap - EXIT INT TERM HUP
)SESSION"
