# SPDX-License-Identifier: Apache-2.0
"""Compare two source distributions by archive bytes and normalized payload.

Payload identity is required. Byte reproducibility is recorded, never
required either way, so the check keeps working once packaging is fixed.
sdist.sh builds both archives with SOURCE_DATE_EPOCH exported, so the
raw_sha_equal column is the reproducibility result under that variable.
canonical_equal rewrites mtimes to zero and re-serialises tar and gzip in
Python. It shows equal contents and non-mtime metadata, not that any
packaging tool would emit identical bytes."""
import copy
import gzip
import hashlib
import io
import os
from pathlib import Path, PurePosixPath
import struct
import sys
import tarfile


def require(value):
    if not value:
        raise RuntimeError("sdist verification failed")


def inspect(path):
    path = Path(path)
    raw = path.read_bytes()
    archive_digest = hashlib.sha256(raw).hexdigest()
    normalized = hashlib.sha256()
    files = []
    metadata = {}
    canonical_tar = io.BytesIO()
    with tarfile.open(path) as archive:
        roots = {PurePosixPath(m.name).parts[0] for m in archive.getmembers() if m.name}
        require(len(roots) == 1)
        root = roots.pop()
        members = archive.getmembers()
        with tarfile.open(fileobj=canonical_tar, mode="w", format=tarfile.PAX_FORMAT) as canonical:
            for source in members:
                member = copy.copy(source)
                member.mtime = 0
                member.pax_headers = {key: value for key, value in member.pax_headers.items()
                                      if key != "mtime"}
                payload = archive.extractfile(source) if source.isfile() else None
                canonical.addfile(member, payload)
        for member in sorted(members, key=lambda item: item.name):
            pax = tuple(sorted((key, value) for key, value in member.pax_headers.items() if key != "mtime"))
            stable = (member.mode, member.uid, member.gid, member.uname, member.gname,
                      member.type, member.linkname, pax)
            metadata[member.name] = (member.mtime, stable, member.isfile(), member.isdir())
            if not member.isfile():
                continue
            payload = archive.extractfile(member).read()
            rel = PurePosixPath(member.name).relative_to(root).as_posix()
            files.append(rel)
            normalized.update(rel.encode() + b"\0" + len(payload).to_bytes(8, "little") + payload)
    project_license = "LICENSE" in files
    notice = "NOTICE" in files
    third_party = sum(PurePosixPath(name).name == "LICENSE" and name != "LICENSE" for name in files)
    objects = sum(name.endswith(".o") for name in files)
    canonical_digest = hashlib.sha256(gzip.compress(canonical_tar.getvalue(), mtime=0)).hexdigest()
    return {"bytes": path.stat().st_size, "digest": archive_digest,
            "gzip_mtime": struct.unpack("<I", raw[4:8])[0], "normalized": normalized.hexdigest(),
            "canonical": canonical_digest,
            "members": len(members), "files": len(files), "project_license": project_license,
            "notice": notice, "third_party": third_party, "objects": objects, "metadata": metadata}


def main():
    require(len(sys.argv) == 3)
    require(os.environ.get("SOURCE_DATE_EPOCH", "").isdigit())
    first, second = inspect(sys.argv[1]), inspect(sys.argv[2])
    for field in ("normalized", "members", "files", "project_license", "notice", "third_party", "objects"):
        require(first[field] == second[field])
    require(first["metadata"].keys() == second["metadata"].keys())
    changed = [name for name in first["metadata"]
               if first["metadata"][name] != second["metadata"][name]]
    raw_equal = int(first["digest"] == second["digest"])
    gzip_mtime_equal = int(first["gzip_mtime"] == second["gzip_mtime"])
    stable_equal = int(all(first["metadata"][name][1:] == second["metadata"][name][1:]
                           for name in first["metadata"]))
    canonical_equal = int(first["canonical"] == second["canonical"])
    changed_files = sum(first["metadata"][name][2] for name in changed)
    changed_dirs = sum(first["metadata"][name][3] for name in changed)
    print("raw_sha_equal\tgzip_mtime_equal\ttar_mtime_differences\ttar_file_mtimes\ttar_directory_mtimes\tnon_mtime_metadata_equal\tcanonical_equal\tcanonical_sha256\tnormalized_sha256\tmembers\tfiles\tproject_LICENSE\tNOTICE\tthird_party_LICENSE\tobjects")
    print("\t".join(map(str, [raw_equal, gzip_mtime_equal, len(changed), changed_files, changed_dirs, stable_equal,
                              canonical_equal, first["canonical"], first["normalized"], first["members"], first["files"],
                              int(first["project_license"]), int(first["notice"]),
                              first["third_party"], first["objects"]])))


if __name__ == "__main__":
    main()
