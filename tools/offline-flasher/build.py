#!/usr/bin/env python3
"""Build the online or self-contained offline installer for all SignalScout C5 boards."""

import argparse
import base64
import hashlib
import html
import importlib.util
import json
import struct
import tarfile
from pathlib import Path


HERE = Path(__file__).resolve().parent
FIRMWARE = HERE.parents[1] / "firmware"
INSTALLER_VERSION = "1.30.1"
OFFLINE_INSTALLER_NAME = f"SignalScout-{INSTALLER_VERSION}-Offline-Flasher.html"
PACKAGES = {
    "esptool-js-0.7.1": ("2fec38259eaeb65aacfac87806625c2da6d2296da59c6dfaee7debba9f63f6b9", "LICENSE"),
    "pako-2.1.0": ("49fedc8866b4abfc8e71dc7fe75ad4ef1ff1ac9601b0642cff88ee5bf2338709", "LICENSE"),
    "atob-lite-2.0.0": ("c4b3fb3c6d9bf906c7dce92c6306951a01ebe09ded5a871bf2e0b326443abc5a", "LICENSE.md"),
    "spark-md5-3.0.2": ("a9934737094fc9479f73e9fbe651b1f93da7d1af8f0f126dee028d62b92ae360", "LICENSE"),
}
BOARDS = (
    {"id": "nm-cyd-c5", "name": "RockBase NM-CYD-C5", "folder": ".", "flashMB": 16, "psramMB": 8,
     "layout": "factory", "connection": "usb_reset", "status": "Stable",
     "guide": "NM-CYD-C5", "note": "2.8-inch resistive touch display. Optional vibration motor on IO4."},
    {"id": "waveshare-c5-touch169", "name": "Waveshare ESP32-C5-Touch-LCD-1.69",
     "folder": "variants/waveshare-c5-touch169", "flashMB": 16, "psramMB": 8,
     "layout": "factory", "connection": "usb_reset", "status": "Stable",
     "guide": "Waveshare-C5-Touch-LCD-1.69", "note": "1.69-inch capacitive touch display, speaker and battery gauge."},
    {"id": "waveshare-c5-lcd147", "name": "Waveshare ESP32-C5-LCD-1.47",
     "folder": "variants/waveshare-c5-lcd147", "flashMB": 4, "psramMB": 0,
     "layout": "factory", "connection": "no_reset", "status": "Stable",
     "guide": "Waveshare-C5-LCD-1.47", "note": "1.47-inch display, BOOT button; no touch or PSRAM. Optional add-ons: Alert button on IO27 and IO9, Back button on IO1 and IO3, vibration motor on IO5. Enter download mode before connecting."},
    {"id": "headless-c5-mini", "name": "NiceMCU ESP32-C5 Mini (headless)",
     "folder": "variants/headless-c5-mini", "flashMB": 4, "psramMB": 0,
     "layout": "ota", "connection": "no_reset", "status": "Experimental",
     "guide": "Headless-C5-Mini", "note": "Screenless LED/buzzer scanner with encoder controls. Enter download mode before connecting."},
)
FACTORY_PARTITIONS = [(0x50AA, 1, 2, 0x9000, 0x6000), (0x50AA, 1, 1, 0x11000, 0x1000),
                      (0x50AA, 0, 0, 0x20000, 0x200000)]
OTA_PARTITIONS = [(0x50AA, 1, 2, 0x9000, 0x6000), (0x50AA, 1, 0, 0xF000, 0x2000),
                  (0x50AA, 1, 1, 0x11000, 0x1000), (0x50AA, 0, 0x10, 0x20000, 0x180000),
                  (0x50AA, 0, 0x11, 0x1A0000, 0x180000)]


def simulator_page():
    """The same self-contained simulator as the separate download."""
    spec = importlib.util.spec_from_file_location("scout_simulator", HERE.parent / "offline-simulator" / "build.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.offline_page()[0]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_package(folder, name, member):
    path = folder / f"{name}.tgz"
    if digest(path.read_bytes()) != PACKAGES[name][0]:
        raise ValueError(f"Unexpected checksum for {path.name}")
    with tarfile.open(path) as archive:
        return archive.extractfile(f"package/{member}").read().decode("utf-8")


def read_release(folder, name):
    checksums = dict(reversed(line.split(maxsplit=1)) for line in (folder / "SHA256SUMS.txt").read_text().splitlines())
    data = (folder / name).read_bytes()
    if digest(data) != checksums.get(name):
        raise ValueError(f"Release checksum mismatch for {name}")
    return data


def hardware_validation(board, images, records):
    """Keep exact confirmations separate from the user's stable-build designation."""
    record = records.get(board["id"])
    actual = {f"0x{image['address']:X}": digest(image["data"]) for image in images}
    if record and record.get("images") == actual:
        if record.get("status") not in ("Released", "Tested") or not record.get("evidence"):
            raise ValueError(f"Invalid hardware confirmation for {board['id']}")
        return record["status"], record
    return ("Experimental" if board["status"] == "Experimental" else "Stable"), None


def check_layout(board, images):
    expected_addresses = [0x2000, 0x8000, 0xF000, 0x20000] if board["layout"] == "ota" else [0x2000, 0x8000, 0x20000]
    if [image["address"] for image in images] != expected_addresses:
        raise ValueError(f"Unexpected image addresses for {board['id']}")
    by_address = {image["address"]: image["data"] for image in images}
    app = by_address[0x20000]
    header_flash = {4: 0x2F, 16: 0x4F}[board["flashMB"]]
    for data in (by_address[0x2000], app):
        if len(data) < 80 or data[0] != 0xE9 or struct.unpack_from("<H", data, 12)[0] != 23 or data[2:4] != bytes((2, header_flash)):
            raise ValueError(f"Expected ESP32-C5 DIO/80 MHz image for {board['flashMB']} MB flash")
    app_limit = 0x180000 if board["layout"] == "ota" else 0x300000
    if len(app) > app_limit:
        raise ValueError("Application exceeds its partition")
    for index, image in enumerate(images):
        end = image["address"] + len(image["data"])
        limit = images[index + 1]["address"] if index + 1 < len(images) else board["flashMB"] * 1024 * 1024
        if end > limit or not image["data"]:
            raise ValueError("Empty, overlapping or out-of-flash image")
    partitions = by_address[0x8000]
    if len(partitions) < 0xC00 or len(partitions) > 0x1000:
        raise ValueError("Unexpected partition table size")
    records = []
    for offset in range(0, 0xC00, 32):
        magic = struct.unpack_from("<H", partitions, offset)[0]
        if magic in (0xFFFF, 0xEBEB):
            break
        records.append(struct.unpack_from("<HBBII", partitions, offset))
    expected = OTA_PARTITIONS if board["layout"] == "ota" else FACTORY_PARTITIONS
    if board["layout"] != "ota" and len(records) > 2:
        if records[2][4] == 0x300000:   # newer builds: 3 MB app
            expected = expected[:2] + [(0x50AA, 0, 0, 0x20000, 0x300000)]
        elif len(app) > 0x200000:
            raise ValueError("Application exceeds its partition")
        if board["id"] == "waveshare-c5-touch169" and len(records) == 4:   # video screenshots
            expected = expected + [(0x50AA, 0x40, 0, 0x320000, 0x400000)]
    if records != expected:
        raise ValueError(f"Unexpected {board['layout']} partition map for {board['id']}")
    if board["layout"] == "ota" and len(by_address[0xF000]) != 0x2000:
        raise ValueError("Missing or invalid OTA initialization image")


def load_board(board, app_override=None):
    folder = FIRMWARE / board["folder"]
    args = json.loads((folder / "flasher_args.json").read_text())
    if args["flash_settings"] != {"flash_mode": "dio", "flash_size": f"{board['flashMB']}MB", "flash_freq": "80m"}:
        raise ValueError(f"Flash settings disagree with {board['id']}")
    images = []
    names = {0x2000: "Bootloader", 0x8000: "Partition table", 0xF000: "OTA initialization", 0x20000: "SignalScout"}
    for address, name in sorted(args["flash_files"].items(), key=lambda item: int(item[0], 16)):
        offset = int(address, 16)
        data = read_release(app_override.parent, app_override.name) if offset == 0x20000 and app_override else read_release(folder, name)
        images.append({"name": names.get(offset, name), "address": offset, "file": name, "data": data})
    check_layout(board, images)
    app = images[-1]["data"]
    version = app[48:80].split(b"\0", 1)[0].decode("ascii")
    source = f"v{version}"
    info_path = folder / "build-info.json"
    if info_path.exists() or board["folder"] != ".":
        info = json.loads(info_path.read_text(encoding="utf-8"))
        sdkconfig = folder / ("sdkconfig.scout" if board["folder"] == "." else "sdkconfig.board")
        if info["board"] != board["id"] or digest(sdkconfig.read_bytes()) != info["sdkconfigSha256"] or info["version"] != version:
            raise ValueError(f"Build provenance mismatch for {board['id']}")
        source = info["sourceRef"]
    records = json.loads((FIRMWARE / "hardware-validation.json").read_text(encoding="utf-8"))
    status, confirmation = hardware_validation(board, images, records)
    note = board["note"]
    if status == "Tested":
        note += " Tested on hardware; user confirmed this exact firmware package works."
    elif status == "Released":
        note += " Released firmware; package matches the recorded release."
    elif status == "Stable":
        note += " Stable personal-build baseline (user-reported)."
    elif status == "Experimental":
        note += " Experimental build; hardware testing pending."
    return {**{key: value for key, value in board.items() if key != "folder"}, "status": status, "note": note,
            "hardwareConfirmation": confirmation, "version": version, "sourceRef": source, "images": images}


def build(packages, app_path, output, online=False):
    boards = [load_board(board, app_path if index == 0 else None) for index, board in enumerate(BOARDS)]
    manifest = {"installerVersion": INSTALLER_VERSION, "releaseTag": f"v{INSTALLER_VERSION}",
                "mode": "online" if online else "offline", "boards": []}
    for board in boards:
        images = [{"name": image["name"], "address": image["address"], "size": len(image["data"]), "sha256": digest(image["data"]),
                   **({"path": f"{board['id']}/{image['file']}"} if online else {"base64": base64.b64encode(image["data"]).decode("ascii")})}
                  for image in board["images"]]
        manifest["boards"].append({**board, "images": images})
    replacements = {
        "CSP": ("default-src 'none'; script-src 'unsafe-inline' blob:; style-src 'unsafe-inline'; font-src data:; "
                "connect-src 'self'; base-uri 'none'; form-action 'none'"
                if online else
                "default-src 'none'; script-src 'unsafe-inline' blob:; style-src 'unsafe-inline'; font-src data:; "
                "connect-src 'none'; base-uri 'none'; form-action 'none'"),
        "INSTALLER_LABEL": ("Online Installer" if online else "Offline Installer") + f" v{INSTALLER_VERSION}",
        "INSTALLER_SUBTITLE": "Try it, set it up, flash it.",
        "SIMULATOR": base64.b64encode(simulator_page().encode("utf-8")).decode("ascii"),
        "INSTALLER_RELEASE": (f'<span class="pill" id="installer-version">Installer '
                              f'<a href="https://github.com/VALE-SOLUTIONS/SignalScout/releases/tag/v{INSTALLER_VERSION}">v{INSTALLER_VERSION}</a>'
                              ' / ' + ('online' if online else 'download offline') + '</span>'),
        "OFFLINE_DOWNLOAD": (f'<a class="download" href="{OFFLINE_INSTALLER_NAME}" download>Download offline installer · all four C5 boards</a>'
                             if online else '<p class="note">All four C5 firmware packages are bundled in this file. No internet connection is needed.</p>'),
        "FIRMWARE_HEADING": "Selected firmware",
        "MANIFEST": json.dumps(manifest, separators=(",", ":")),
        "ESPTOOL": read_package(packages, "esptool-js-0.7.1", "bundle.js"),
        "MD5": read_package(packages, "spark-md5-3.0.2", "spark-md5.min.js"),
        "LICENSES": html.escape("\n\n".join(
            f"{name}\n\n{read_package(packages, name, license_name)}"
            for name, (_, license_name) in PACKAGES.items()
        )),
    }
    page = (HERE / "installer.html.in").read_text(encoding="utf-8")
    for key, value in replacements.items():
        token = f"@@{key}@@"
        if page.count(token) != 1 or "</script" in value.lower():
            raise ValueError(f"Can't safely embed {key}")
        page = page.replace(token, value)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(page, encoding="utf-8", newline="\n")
    if online:
        for board in boards:
            for image in board["images"]:
                path = output.parent / "firmware" / board["id"] / image["file"]
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(image["data"])
        build(packages, app_path, output.parent / OFFLINE_INSTALLER_NAME)
        snapshot = output.parent / "installer-manifest.json"
        snapshot.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
        assets = [output.parent / OFFLINE_INSTALLER_NAME, snapshot]
        (output.parent / "installer-SHA256SUMS.txt").write_text(
            "".join(f"{digest(path.read_bytes())}  {path.name}\n" for path in assets), encoding="utf-8", newline="\n")
    print(f"{output}  {digest(output.read_bytes())}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packages", type=Path, help="directory containing the pinned npm tarballs")
    parser.add_argument("output", type=Path, help="output HTML file")
    parser.add_argument("--app", type=Path, help="optional checksummed NM-CYD-C5 app override")
    parser.add_argument("--online", action="store_true", help="build a hosted installer and its firmware files")
    args = parser.parse_args()
    build(args.packages, args.app, args.output, args.online)
