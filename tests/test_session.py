"""Exercise the embedded session logic using ordinary files instead of ConfigFS."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import subprocess
import time

jni = Path(__file__).resolve().parents[1] / "native/jni"
script = (jni / "session.inc").read_text().split('R"SESSION(', 1)[1].split(')SESSION"', 1)[0]
shell = "/system/bin/sh" if Path("/system/bin/sh").exists() else "/bin/sh"
for case in ("original", "empty", "fresh", "rollback", "watch"):
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        g = base / "g"
        c = g / "configs/b.1"
        f = g / "functions/mass_storage.0"
        d = base / "session"
        lun = f / "lun.0"
        c.mkdir(parents=True)
        for link, fn in (("f1", "ffs.adb"), ("f2", "ss_mon.etc")):
            target = g / "functions" / fn
            target.mkdir(parents=True)
            (c / link).symlink_to(target)
        iso = base / "test $name ; image.iso"
        iso.write_text("test")
        original = base / "old.iso"
        original.write_text("original")
        if case != "fresh":
            lun.mkdir(parents=True)
            (lun / "file").write_text("" if case == "empty" else str(original))
            (lun / "cdrom").write_text("1")
            (lun / "ro").write_text("1")
            (c / f.name).symlink_to(f)
        (base / "udc/test").mkdir(parents=True)
        (base / "udc/test/state").write_text("configured\n")
        (g / "UDC").write_text("test")
        (g / "idVendor").write_text("0x04e8")
        (g / "idProduct").write_text("0x6860")
        (base / "mode").write_text("adb")
        fixture = script.replace("/config/usb_gadget/g1", str(g)).replace(
            "/data/adb/isodrive-session", str(d)).replace("/sys/class/udc", str(base/"udc"))
        fixture = fixture.replace('$(id -u)', '0').replace('/proc/sys/kernel/random/boot_id', str(base/"boot"))
        (base / "boot").write_text("testboot\n")
        fixture = fixture.replace('then mkdir "$F"; fi', 'then mkdir -p "$L"; touch "$L/file"; fi')
        fixture = fixture.replace('then rmdir "$F"; fi', 'then mv "$F" "$G/removed"; fi')
        fixture = '''
sleep() { :; }
getprop() { cat mode; }
setprop() {
    echo "$2" > mode
    if [ "$2" = none ]; then
        rm -f "$C/f1" "$C/f2"
        echo "" > "$G/UDC"
    else
        ln -s "$G/functions/ffs.adb" "$C/f1"
        ln -s "$G/functions/ss_mon.etc" "$C/f2"
        echo test > "$G/UDC"
    fi
}
''' + fixture
        if case == "rollback":
            fixture = fixture.replace('load_image 0 "$ISO"', 'false')
        def run(*args, ok=True):
            result = subprocess.run([shell, "-c", fixture, "test", *args],
                                    cwd=base, capture_output=True, text=True)
            assert (result.returncode == 0) == ok, (case, args, result)
        if case == "watch":
            # Build the same native monitor against the isolated shell fixture.
            native = (jni / "uefi.cpp").read_text().replace(
                '#include "session.inc"', 'R"TEST(' + fixture + ')TEST"')
            native = native.replace("/data/adb/isodrive-session", str(d))
            native = native.replace("/proc/sys/kernel/random/boot_id", str(base/"boot"))
            native = native.replace("/data/adb/isodrive.lock", str(base/"lock"))
            native = native.replace("/sys/class/typec/port0", str(base/"port"))
            native = native.replace("getuid() != 0", "false").replace('chdir("/")', '(void)0')
            native = native.replace("/system/bin/sh", shell).replace("PATH=/system/bin", "PATH=" + os.environ["PATH"])
            native += "\nint isodrive_legacy_main(int, char **) { return 49; }\n"
            binary = base / "test-monitor"
            subprocess.run(["clang++", "-x", "c++", "-", "-o", binary],
                           input=native, text=True, check=True)
            def cli(*args):
                return subprocess.run([binary, *args], cwd=base, timeout=10,
                                      text=True, capture_output=True, check=True).stdout
            def until(check):
                for _ in range(80):
                    if check():
                        return
                    time.sleep(.1)
                raise AssertionError("timed out waiting for restore")
            port, partner = base/"port", base/"port-partner"
            port.mkdir()
            assert cli("--session").strip() == "session=idle"
            cli("--uefi", iso)
            time.sleep(3)
            assert "session=watching" in cli("--status")
            partner.mkdir()
            time.sleep(.8)
            (base/"udc/test/state").write_text("not attached")
            time.sleep(2.6)
            assert d.exists()  # A data reset alone must not end the session.
            partner.rmdir()
            time.sleep(.9)
            partner.mkdir()
            time.sleep(1.6)
            assert "session=watching" in cli("--status")
            partner.rmdir()
            until(lambda: not d.exists())
            assert cli("--session").strip() == "session=idle"
            assert (base/"mode").read_text().strip() == "adb"
            partner.mkdir()
            cli("--uefi", iso)
            cli("--restore")
            partner.rmdir()
            cli("--uefi", iso)
            time.sleep(3)
            assert "session=watching" in cli("--status")
            cli("--restore")
            d.mkdir()
            (d/"ready").touch()
            (d/"boot").write_text("oldboot\n")
            assert cli("--session").strip() == "session=idle"
            print("native unplug monitor passed")
            continue
        run("uefi", iso, ok=case != "rollback")
        if case != "rollback":
            assert (c/"f1").resolve() == f and not (c/"f2").exists()
            assert (lun/"file").read_text().strip() == str(iso)
            assert (lun/"cdrom").read_text().strip() == "0"
            assert (g/"idVendor").read_text().strip() == "0x0525"
            run("uefi", iso, ok=False)
            run("restore")
        assert not d.exists()
        assert (g/"idProduct").read_text().strip() == "0x6860"
        assert (c/"f1").resolve().name == "ffs.adb"
        assert (c/"f2").resolve().name == "ss_mon.etc"
        if case == "fresh":
            assert not f.exists()
        else:
            assert (lun/"file").read_text().strip() == ("" if case == "empty" else str(original))
            assert (c/f.name).resolve() == f
        print(case, "passed")
