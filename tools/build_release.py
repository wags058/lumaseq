"""Build signed LumaSeq packages using an installed nRF Connect SDK toolchain."""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path, help="SDK workspace, e.g. C:/ncs/v3.4.3")
    parser.add_argument(
        "--toolchain", required=True, type=Path, help="Installed toolchain directory"
    )
    parser.add_argument("--build-dir", default="build-ota")
    parser.add_argument("--key", type=Path, help="Existing ECDSA P-256 signing key")
    parser.add_argument("--version", help="Set VERSION before building, e.g. 1.0.1+0")
    parser.add_argument(
        "--publish", action="store_true", help="Publish the built package to GitHub Releases"
    )
    parser.add_argument(
        "--no-morse-receive",
        action="store_true",
        help="Omit neural decoding and write the package under releases/lean/",
    )
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    sdk, toolchain = args.sdk.resolve(), args.toolchain.resolve()
    if not (sdk / "zephyr").is_dir() or not (toolchain / "environment.json").is_file():
        parser.error("Select an SDK workspace and its installed toolchain.")
    python = toolchain / "opt/bin/python.exe"
    if not python.is_file():
        parser.error("This build helper currently supports Nordic's Windows toolchain.")
    if args.version:
        match = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)\+(\d+)", args.version)
        if not match:
            parser.error("Version must be major.minor.patch+build.")
        major, minor, patch, build = map(int, match.groups())
        if any(
            v > limit
            for v, limit in zip((major, minor, patch, build), (255, 255, 65535, 4294967295))
        ):
            parser.error("Version exceeds MCUboot limits.")
        (repo / "VERSION").write_text(
            f"VERSION_MAJOR = {major}\nVERSION_MINOR = {minor}\nPATCHLEVEL = {patch}\n"
            f"VERSION_TWEAK = {build}\nEXTRAVERSION =\n",
            encoding="utf-8",
        )

    def source_state():
        head = subprocess.run(
            ["git", "rev-parse", "HEAD"], cwd=repo, capture_output=True, text=True, check=True
        ).stdout.strip()
        dirty = bool(
            subprocess.run(
                ["git", "status", "--porcelain"],
                cwd=repo,
                capture_output=True,
                text=True,
                check=True,
            ).stdout.strip()
        )
        return head, dirty

    source_commit, source_dirty = source_state()
    key = (
        args.key
        or Path(os.environ["LOCALAPPDATA"]) / "NodeLink/firmware-keys/lumaseq-ecdsa-p256.pem"
    ).resolve()
    key.parent.mkdir(parents=True, exist_ok=True)
    imgtool = sdk / "bootloader/mcuboot/scripts/imgtool.py"
    if not key.exists():
        if args.key:
            parser.error("The explicitly selected signing key does not exist.")
        subprocess.run(
            [str(python), str(imgtool), "keygen", "-k", str(key), "-t", "ecdsa-p256"], check=True
        )
        print(
            "Created a local development signing key outside Git. Retain this key for future updates."
        )
    env = os.environ.copy()
    for item in json.loads((toolchain / "environment.json").read_text())["env_vars"]:
        values = item.get("values")
        value = (
            os.pathsep.join(str(toolchain / v) for v in values) if values else item.get("value", "")
        )
        if item.get("existing_value_treatment") == "prepend_to":
            value += os.pathsep + env.get(item["key"], "")
        env[item["key"]] = value
    env["ZEPHYR_BASE"] = str(sdk / "zephyr")
    build_dir = (repo / args.build_dir).resolve()
    subprocess.run(
        [
            str(python),
            "-m",
            "west",
            "build",
            str(repo),
            "-b",
            "nrf54lm20dk/nrf54lm20b/cpuapp",
            "--sysbuild",
            "-d",
            str(build_dir),
            "--",
            "-Dlumaseq_CONFIG_LUMASEQ_MORSE_RECEIVE=" + ("n" if args.no_morse_receive else "y"),
            '-DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE="' + key.as_posix() + '"',
        ],
        cwd=sdk,
        env=env,
        check=True,
    )
    images = list(build_dir.glob("lumaseq/zephyr/zephyr.signed.bin"))
    subprocess.run(
        [
            str(python),
            str(sdk / "zephyr/scripts/build/mergehex.py"),
            "-o",
            str(build_dir / "merged.hex"),
            str(build_dir / "mcuboot/zephyr/zephyr.hex"),
            str(build_dir / "lumaseq/zephyr/zephyr.signed.hex"),
        ],
        check=True,
    )
    if len(images) != 1 or not (build_dir / "merged.hex").is_file():
        raise RuntimeError("Expected the signed application and merged bootloader/application HEX.")
    image, initial = images[0].read_bytes(), (build_dir / "merged.hex").read_bytes()
    import struct

    major, minor, patch, build = struct.unpack_from("<BBHI", image, 20)
    version = f"{major}.{minor}.{patch}+{build}"
    current_commit, current_dirty = source_state()
    manifest = {
        "schema": 1,
        "application": "lumaseq",
        "source_commit": source_commit,
        "source_dirty": source_dirty or current_dirty or current_commit != source_commit,
        "board": "nrf54lm20dk/nrf54lm20b/cpuapp",
        "version": version,
        "features": {"morse_receive": not args.no_morse_receive},
        "sha256": {
            name: hashlib.sha256(data).hexdigest()
            for name, data in (("app.signed.bin", image), ("initial.hex", initial))
        },
    }
    releases = repo / "releases"
    if args.no_morse_receive:
        releases = releases / "lean"
    releases.mkdir(parents=True, exist_ok=True)
    destination = releases / f"lumaseq-{version}.nlfw"
    temporary = destination.with_suffix(".nlfw.part")
    with zipfile.ZipFile(temporary, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("manifest.json", json.dumps(manifest, indent=2))
        archive.writestr("app.signed.bin", image)
        archive.writestr("initial.hex", initial)
    temporary.replace(destination)
    print("NodeLink package:", destination)
    print("Signing key:", key, "(private; not included in the package)")
    if args.publish:
        subprocess.run(
            [sys.executable, str(repo / "tools/publish_release.py"), str(destination), "--publish"],
            check=True,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
