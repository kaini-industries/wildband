"""Package Cardputer ADV images or build a complete release. Never uploads."""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

from version import VERSION


ROOT = Path(__file__).resolve().parents[1]
NAME = "Wildband-" + VERSION
BUILD = Path(os.getenv("PLATFORMIO_BUILD_DIR", ROOT / ".pio/build")) / "cardputer-adv"
CORE = Path(os.getenv("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
PACKAGES = Path(os.getenv("PLATFORMIO_PACKAGES_DIR", CORE / "packages"))
TOOLS = PACKAGES / "framework-arduinoespressif32/tools"
DIST = ROOT / "dist"


def image(filename):
    data = (BUILD / filename).read_bytes()
    if len(data) < 56 or data[0] != 0xE9 or data[12:14] != b"\x09\x00":
        raise ValueError(f"{filename} is not an ESP32-S3 image")
    if data[23] != 1 or data[-32:] != hashlib.sha256(data[:-32]).digest():
        raise ValueError(f"{filename} has an invalid SHA-256 trailer")
    return data


def verify_startup(app):
    # The pinned Arduino core can format shared NVS before setup(). Verify
    # the two actual call sites in the ELF used to build this specific app.
    elf = BUILD / "firmware.elf"
    if hashlib.sha256(elf.read_bytes()).digest() != app[0xb0:0xd0]:
        raise ValueError("firmware.elf does not match the application image")
    dump = PACKAGES / "toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-objdump"
    if os.name == "nt":
        dump = dump.with_suffix(".exe")
    startup = subprocess.check_output([dump, "-d", "--disassemble=initArduino", elf], text=True)
    if startup.count("<__wrap_nvs_flash_init>") != 2 or "<nvs_flash_init>" in startup:
        raise ValueError("check the framework and NVS startup guard before packaging")
    print("Both Arduino NVS startup calls use the guard in this application.")


def app_capacity(table):
    # Rebuild only the partition table in memory. The SDK validates its size,
    # offsets and overlap, and the comparison catches stale build products.
    expected = subprocess.check_output([
        sys.executable, TOOLS / "gen_esp32part.py", "--quiet", "--flash-size", "8MB",
        ROOT / "partitions_8MB.csv",
    ])
    if table != expected or len(table) > 0x1000:
        raise ValueError("partitions.bin does not match partitions_8MB.csv")
    entries = {}
    for magic, kind, subtype, offset, size, name, flags in struct.iter_unpack("<HBBII16sI", table):
        if magic != 0x50AA:
            break
        entries[name.rstrip(b"\0")] = (kind, subtype, offset, size)
    if entries.get(b"otadata") != (1, 0, 0xE000, 0x2000):
        raise ValueError("expected 8 KiB OTA data partition at 0xe000")
    slot = entries.get(b"app0")
    if not slot or slot[:3] != (0, 0x10, 0x10000):
        raise ValueError("expected the first OTA app slot at 0x10000")
    return slot[3]


def source_files():
    files = [ROOT / name for name in (".gitignore", "README.md", "PLAYTEST.md", "LICENSE.chess",
                                     "partitions_8MB.csv", "platformio.ini", ".vercelignore", "vercel.json",
                                     "package.json", "package-lock.json")]
    sheet = ROOT / "output" / "pdf" / f"{NAME}-Playtest.pdf"
    if sheet.is_file():
        files.append(sheet)
    for folder in ("lib", "src", "test", "tools", "web", "server", "api"):
        files.extend(p for p in (ROOT / folder).rglob("*") if p.is_file()
                     and p.suffix in {".cpp", ".h", ".md", ".json", ".py", ".html", ".cjs",
                                      ".js", ".css", ".wasm", ".png", ".svg", ".webmanifest"})
    return {p.relative_to(ROOT): p.read_bytes() for p in sorted(files)}


def build_assets(scratch, sources):
    # Build from the exact files that will ship. A fresh dist/ prevents a
    # successful ZIP check from blessing leftover files from another release.
    for path, data in sources.items():
        (scratch / path).parent.mkdir(exist_ok=True, parents=True)
        (scratch / path).write_bytes(data)
    subprocess.run([sys.executable, "tools/test.py"], cwd=scratch, check=True)
    env = os.environ.copy()
    env.setdefault("EM_CACHE", str(ROOT / ".build/emcache"))
    subprocess.run([sys.executable, "tools/preview.py"], cwd=scratch, env=env, check=True)
    browser = (scratch / "dist/Play-Wildband.html").read_bytes()
    preview = (scratch / "dist/preview.png").read_bytes()
    if VERSION.encode() not in browser or not preview.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("missing browser version or invalid preview")
    for script in ("test/browser.cjs", "test/save-transfer.cjs", "tools/site.cjs", "test/offline.cjs",
                   "test/rules.cjs", "test/rooms.cjs", "test/distributed.cjs"):
        subprocess.run(["node", script], cwd=scratch, check=True)
    return {"Play-Wildband.html": browser, "preview.png": preview}


def bundle(scratch, sources, outputs):
    if sources != source_files():
        raise ValueError("source files changed during the release build, please retry")
    members = {**sources, **{Path("dist") / name: data for name, data in outputs.items()}}
    archive = scratch / (NAME + ".zip")
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as out:
        for path, data in sorted(members.items()):
            out.writestr((Path(NAME) / path).as_posix(), data)
    with zipfile.ZipFile(archive) as check:
        for path, data in members.items():
            if check.read((Path(NAME) / path).as_posix()) != data:
                raise ValueError(f"archive verification failed for {path}")
    return archive, len(members)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundle", action="store_true",
                        help="rebuild firmware and browser, run tests, and bundle all release files")
    args = parser.parse_args()
    if args.bundle:
        sources = source_files()
        if not sources[Path("README.md")].startswith(f"# Wildband {VERSION}\n".encode()):
            raise ValueError("README version differs from src/version.h")
        subprocess.run(["pio", "run", "-e", "cardputer-adv"], cwd=ROOT, check=True)
    boot = image("bootloader.bin")
    app = image("firmware.bin")
    verify_startup(app)
    table = (BUILD / "partitions.bin").read_bytes()
    ota = (TOOLS / "partitions/boot_app0.bin").read_bytes()
    capacity = app_capacity(table)
    if len(app) > capacity:
        raise ValueError(f"firmware exceeds the {capacity}-byte standalone app slot")
    if f"Wildband {VERSION}".encode("ascii") not in app:
        raise ValueError(f"firmware is missing the Wildband {VERSION} version marker")
    if len(boot) > 0x8000 or boot[2] != 2 or boot[3] >> 4 != 3:
        raise ValueError("expected an 8 MB DIO bootloader fitting before 0x8000")
    if len(ota) != 0x2000:
        raise ValueError("expected the 8 KiB Arduino boot_app0.bin")

    # Equivalent to esptool merge_bin when the bootloader already has the
    # correct flash parameters. Preserve its digest and use erased-byte gaps.
    standalone = boot.ljust(0x8000, b"\xff") + table.ljust(0x6000, b"\xff") + ota + app
    files = {f"{NAME}-M5Launcher.bin": app, f"{NAME}-standalone.bin": standalone}
    DIST.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=DIST) as work:
        scratch = Path(work)
        files["SHA256SUMS"] = "".join(
            f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in files.items()
        ).encode("ascii")
        if args.bundle:
            files.update(build_assets(scratch, sources))
            archive, count = bundle(scratch, sources, files)
        # Do not replace the previous release if any build step fails.
        for name, data in files.items():
            path = scratch / name
            path.write_bytes(data)
            if path.read_bytes() != data:
                raise ValueError(f"failed to verify {name}")
        for name, data in files.items():
            (scratch / name).replace(DIST / name)
            print(f"{name} ({len(data):,} bytes)")
        if args.bundle:
            archive.replace(DIST / archive.name)
            print(f"Verified {archive.name} ({count} files)")
    print(f"Standalone app slot: {len(app):,} / {capacity:,} bytes")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Packaging failed: {exc}")
