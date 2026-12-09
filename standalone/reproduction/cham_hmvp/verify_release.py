#!/usr/bin/env python3
"""Check any downloaded files listed in the CHAM/RVV release manifest."""

import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("downloads", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[3]
    manifest_path = root / "worklog/CHAM_GITHUB_RELEASE_20261209.json"
    downloads = json.loads(manifest_path.read_text())["downloads"]
    found = 0

    for name, record in downloads.items():
        path = args.downloads / name
        if not path.exists():
            continue
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        if digest != record["sha256"] or path.stat().st_size != record["bytes"]:
            raise SystemExit(f"Download checksum mismatch for {name}")
        if path.suffix == ".zip":
            with ZipFile(path) as archive:
                entries = json.loads(archive.read("archive-manifest.json"))["files"]
                archive_names = archive.namelist()
                if (
                    len(archive_names) != len(entries) + 1
                    or set(archive_names) != set(entries) | {"archive-manifest.json"}
                ):
                    raise SystemExit(f"Unexpected archive members in {name}")
                for entry, identity in entries.items():
                    with archive.open(entry) as stream:
                        digest = hashlib.file_digest(stream, "sha256").hexdigest()
                    if digest != identity["sha256"]:
                        raise SystemExit(f"Archive member checksum mismatch for {name}/{entry}")
        found += 1
        print(f"Verified {name}")

    if not found:
        raise SystemExit("The directory contains no files from the release manifest")


if __name__ == "__main__":
    main()
