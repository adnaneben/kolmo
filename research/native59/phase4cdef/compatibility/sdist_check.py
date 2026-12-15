# SPDX-License-Identifier: Apache-2.0
"""Compare two source distributions by archive bytes and normalized payload."""
import hashlib
from pathlib import Path, PurePosixPath
import sys
import tarfile


def require(value):
    if not value:
        raise RuntimeError("sdist verification failed")


def inspect(path):
    path = Path(path)
    archive_digest = hashlib.sha256(path.read_bytes()).hexdigest()
    normalized = hashlib.sha256()
    files = []
    with tarfile.open(path) as archive:
        roots = {PurePosixPath(m.name).parts[0] for m in archive.getmembers() if m.name}
        require(len(roots) == 1)
        root = roots.pop()
        members = archive.getmembers()
        for member in sorted(members, key=lambda item: item.name):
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
    return (path.stat().st_size, archive_digest, normalized.hexdigest(), len(members), len(files),
            project_license, notice, third_party, objects)


def main():
    require(len(sys.argv) == 3)
    first, second = inspect(sys.argv[1]), inspect(sys.argv[2])
    require(first[1] != second[1])
    require(first[2:] == second[2:])
    print("raw_sha_equal\tnormalized_sha256\tmembers\tfiles\tproject_LICENSE\tNOTICE\tthird_party_LICENSE\tobjects")
    print("\t".join(map(str, [0, *first[2:5], int(first[5]), int(first[6]),
                              first[7], first[8]])))


if __name__ == "__main__":
    main()
