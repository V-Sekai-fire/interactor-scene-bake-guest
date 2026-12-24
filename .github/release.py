# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
"""The version of a release, and its packages.

  release.py version                      print the Go pseudo-version of HEAD, such as v0.3.1-0.20261224024610-55f2a8840c1d
  release.py pack <version> <from> <to>   write the packages of the folder <from> to <to> with this version
  release.py push <folder> <commit>       push the packages of a folder to the container registry, and print their pins

A pseudo-version is the next patch after the last release before the commit, the time of the commit in UTC, and the
first 12 digits of its hash: https://go.dev/ref/mod#pseudo-versions
"""

import hashlib
import io
import json
import os
import re
import subprocess
import sys
import tarfile
import time

RELEASE = re.compile(r"v(\d+)\.(\d+)\.(\d+)")
REGISTRY = "ghcr.io/v-sekai-fire/interactor-scene-bake-guest"
SOURCE = "https://github.com/V-Sekai-fire/interactor-scene-bake-guest"
PSEUDO = re.compile(r"v(\d+\.\d+\.\d+)-0\.(\d{14})-([0-9a-f]{12})")


def git(*arguments: str) -> str:
    return subprocess.run(["git", *arguments], check=True, capture_output=True, text=True).stdout.strip()


def pseudo_version() -> str:
    """The pseudo-versions among the tags do not match RELEASE, so they do not count, as in Go."""
    tags = [found for found in map(RELEASE.fullmatch, git("tag", "--merged", "HEAD").split()) if found]
    seconds, commit = git("show", "--no-patch", "--format=%ct %H", "HEAD").split()
    stamp = time.strftime("%Y%m%d%H%M%S", time.gmtime(int(seconds)))
    if not tags:
        return f"v0.0.0-{stamp}-{commit[:12]}"
    major, minor, patch = max(tuple(map(int, tag.groups())) for tag in tags)
    return f"v{major}.{minor}.{patch + 1}-0.{stamp}-{commit[:12]}"


def conda_version(version: str) -> str:
    """Conda allows no hyphen. `dev` sorts before the release of the same number, as the pseudo-version does."""
    found = PSEUDO.fullmatch(version)
    if not found:
        raise SystemExit(f"{version} is not a pseudo-version after a release")
    return "{}.dev{}_{}".format(*found.groups())


def pack(version: str, source: str, target: str) -> None:
    version = conda_version(version)
    names = sorted(name for name in os.listdir(source) if name.endswith(".tar.bz2"))
    if len(names) != 2:
        raise SystemExit(f"{source} has {len(names)} packages, not 2")
    os.makedirs(target)
    for name in names:
        with tarfile.open(f"{source}/{name}") as old:
            index = json.load(old.extractfile("info/index.json"))
            index["version"] = version
            with tarfile.open(f"{target}/{index['name']}-{version}-{index['subdir']}.tar.bz2", "w:bz2") as new:
                for entry in old:
                    content = old.extractfile(entry).read()
                    if entry.name == "info/index.json":
                        content = json.dumps(index).encode()
                    entry.size = len(content)
                    new.addfile(entry, io.BytesIO(content))


def push(folder: str, commit: str) -> None:
    """pixi reads oci://<registry>/<system>/<name>-<version>-<build>.tar.bz2 from <registry>/<system>/<name>:<version>-<build>."""
    for name in sorted(os.listdir(folder)):
        with tarfile.open(f"{folder}/{name}") as package:
            index = json.load(package.extractfile("info/index.json"))
        with open(f"{folder}/{name}", "rb") as package:
            digest = hashlib.sha256(package.read()).hexdigest()
        tag = f"{index['version']}-{index['build']}"
        facts = {"source": SOURCE, "revision": commit, "version": index["version"], "licenses": index["license"]}
        subprocess.run(
            ["oras", "push", f"{REGISTRY}/{index['subdir']}/{index['name']}:{tag}", "--artifact-type", "application/vnd.conda.package.v1",
             *(f"--annotation=org.opencontainers.image.{key}={value}" for key, value in facts.items()),
             f"{name}:application/vnd.conda.package.v1"],
            check=True, cwd=folder, stdout=sys.stderr,
        )
        print(f'{{ url = "oci://{REGISTRY}/{index["subdir"]}/{index["name"]}-{tag}.tar.bz2", sha256 = "{digest}" }}')


if __name__ == "__main__":
    match sys.argv[1:]:
        case ["version"]:
            print(pseudo_version())
        case ["pack", version, source, target]:
            pack(version, source, target)
        case ["push", folder, commit]:
            push(folder, commit)
        case _:
            raise SystemExit(__doc__)
