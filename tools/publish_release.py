"""Review or publish a signed firmware package to GitHub Releases."""

import argparse
import hashlib
import json
import os
import re
import subprocess
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path


def git(repo, *args):
    return subprocess.run(
        ["git", *args], cwd=repo, text=True, capture_output=True, check=True
    ).stdout.strip()


def review(path, repo, repository):
    if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository):
        raise ValueError("Use an owner/name GitHub repository.")
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Firmware package is too large.")
    with zipfile.ZipFile(path) as archive:
        if (
            len(archive.namelist()) != 3
            or sum(info.file_size for info in archive.infolist()) > 8 * 1024 * 1024
            or set(archive.namelist()) != {"manifest.json", "app.signed.bin", "initial.hex"}
        ):
            raise ValueError("Select a NodeLink firmware package.")
        manifest = json.loads(archive.read("manifest.json"))
        for name in ("app.signed.bin", "initial.hex"):
            if hashlib.sha256(archive.read(name)).hexdigest() != manifest["sha256"][name]:
                raise ValueError("Firmware package checksum failed.")
    if (
        manifest.get("application") != "lumaseq"
        or manifest.get("board") != "nrf54lm20dk/nrf54lm20b/cpuapp"
    ):
        raise ValueError("Firmware target does not match LumaSeq.")
    version = manifest.get("version", "")
    if not re.fullmatch(r"\d+\.\d+\.\d+\+\d+", version):
        raise ValueError("Invalid firmware version.")
    if path.name != f"lumaseq-{version}.nlfw":
        raise ValueError("Use the standard lumaseq-VERSION.nlfw release filename.")
    head = git(repo, "rev-parse", "HEAD")
    reasons = []
    if git(repo, "status", "--porcelain"):
        reasons.append("Commit the firmware changes before publishing.")
    if manifest.get("source_dirty") is not False or manifest.get("source_commit") != head:
        reasons.append("Rebuild the package from the committed firmware source.")
    remote = git(repo, "remote", "get-url", "origin").removesuffix(".git").rstrip("/")
    if remote not in ("https://github.com/" + repository, "git@github.com:" + repository):
        reasons.append("The selected GitHub repository differs from origin.")
    # A tag should point to source already available in the repository.
    refs = git(repo, "ls-remote", "origin", "refs/heads/main")
    if not refs or refs.split()[0] != head:
        reasons.append("Push this firmware commit to GitHub before publishing.")
    return {
        "repository": repository,
        "version": version,
        "tag": "v" + version,
        "package": str(path),
        "source_commit": head,
        "ready": not reasons,
        "next_steps": reasons,
    }


def token():
    value = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if value:
        return value
    env = os.environ.copy()
    env.update(GIT_TERMINAL_PROMPT="0", GCM_INTERACTIVE="never")
    result = subprocess.run(
        ["git", "credential", "fill"],
        input="protocol=https\nhost=github.com\n\n",
        text=True,
        capture_output=True,
        timeout=15,
        env=env,
    )
    fields = dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)
    if not fields.get("password"):
        raise ValueError("Sign in to GitHub with permission to publish releases.")
    return fields["password"]


def api(method, url, auth, data=None, *, binary=False):
    headers = {
        "Authorization": "Bearer " + auth,
        "User-Agent": "LumaSeq-release-publisher",
        "Accept": "application/vnd.github+json",
        "Content-Type": "application/octet-stream" if binary else "application/json",
    }
    body = data if binary else json.dumps(data).encode() if data is not None else None
    request = urllib.request.Request(url, data=body, headers=headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            return json.load(response)
    except urllib.error.HTTPError as exc:
        raise ValueError(f"GitHub rejected release publishing (HTTP {exc.code}).") from None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--repository", default="wags058/lumaseq")
    parser.add_argument(
        "--publish",
        action="store_true",
        help="Upload the reviewed package and publish a GitHub Release",
    )
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    plan = review(args.package.resolve(), repo, args.repository)
    print(json.dumps(plan, indent=2))
    if not args.publish:
        return 0
    if not plan["ready"]:
        raise ValueError("The release is not ready; complete the listed steps first.")
    auth = token()
    base = "https://api.github.com/repos/" + args.repository
    draft = api(
        "POST",
        base + "/releases",
        auth,
        {
            "tag_name": plan["tag"],
            "target_commitish": plan["source_commit"],
            "name": "LumaSeq " + plan["version"],
            "draft": True,
            "prerelease": False,
            "body": "Signed LumaSeq firmware for the nRF54LM20B DK. Install through NodeLink.",
        },
    )
    upload = (
        "https://uploads.github.com/repos/" + args.repository + f"/releases/{draft['id']}/assets"
    )
    upload += "?name=" + urllib.parse.quote(args.package.name, safe="")
    api("POST", upload, auth, args.package.read_bytes(), binary=True)
    result = api(
        "PATCH", base + f"/releases/{draft['id']}", auth, {"draft": False, "make_latest": "true"}
    )
    print("Published:", result["html_url"])
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        raise SystemExit(str(exc))
