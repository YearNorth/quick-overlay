#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Giordano Fiacchini
"""Build, verify and archive the release packages; never install into the user's OBS.

Same method as EasyMatrix: builds the three Release folders, installs each into a temporary folder,
checks the binaries (version, architecture, no development paths, signature, Windows imports), adds
the guides and licence, zips with stable timestamps, checks the zips users receive and writes
SHA256SUMS.txt. Output: release/<version>/.
"""
import argparse
import hashlib
import pathlib
import plistlib
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
NAME = "QuickOverlay"
MODULE = "quick-overlay"
DOCS = {
    "docs/PACKAGE_README.md": "README.md",
    "docs/GUIDA_IT.md": "GUIDA_IT.md",
    "docs/GUIDE_EN.md": "GUIDE_EN.md",
    "docs/COMPATIBILITY.md": "COMPATIBILITY.md",
    "CHANGELOG.md": "CHANGELOG.md",
    "LICENSE": "LICENSE",
    "THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
}
# Package name -> architecture that check-windows-dll.sh verifies.
WINDOWS = {"Windows-x64": "x64", "Windows-arm64": "arm64"}
PACKAGES = ("macOS-arm64", *WINDOWS, "source")


def run(*args):
    return subprocess.run([str(a) for a in args], check=True, text=True, capture_output=True).stdout


def archive(folder, output):
    # Stable order and timestamps, no Finder metadata, no absolute paths, no symlinks.
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zipped:
        for path in sorted(folder.rglob("*")):
            if path.is_dir():
                continue
            if path.is_symlink():
                raise RuntimeError(f"Unexpected symlink in release: {path}")
            info = zipfile.ZipInfo(path.relative_to(folder.parent).as_posix(), (2026, 11, 27, 0, 0, 0))
            info.create_system = 3
            info.compress_type = zipfile.ZIP_DEFLATED
            mode = 0o755 if path.stat().st_mode & stat.S_IXUSR else 0o644
            info.external_attr = (stat.S_IFREG | mode) << 16
            zipped.writestr(info, path.read_bytes())
    with zipfile.ZipFile(output) as zipped:
        if zipped.testzip():
            raise RuntimeError(f"Archive integrity failed: {output}")


def add_docs(folder, version):
    for source, target in DOCS.items():
        text = (ROOT / source).read_text()
        (folder / target).write_text(text.replace("@VERSION@", version))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--mac-build", type=pathlib.Path, default=ROOT / "build-release-mac")
    parser.add_argument("--windows-build", type=pathlib.Path, default=ROOT / "build-release-win")
    parser.add_argument("--windows-arm64-build", type=pathlib.Path, default=ROOT / "build-release-win-arm64")
    parser.add_argument("--output", type=pathlib.Path)
    args = parser.parse_args()
    version = re.search(r"project\(quick-overlay VERSION ([\d.]+)", (ROOT / "CMakeLists.txt").read_text())[1]
    output = args.output or ROOT / "release" / version
    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True)
    builds = {"macOS-arm64": args.mac_build, "Windows-x64": args.windows_build,
              "Windows-arm64": args.windows_arm64_build}
    for build in builds.values():
        cache = (build / "CMakeCache.txt").read_text()
        if f"CMAKE_PROJECT_VERSION:STATIC={version}\n" not in cache:
            raise RuntimeError(f"Build version differs from {version}: {build}")
        if "CMAKE_BUILD_TYPE:STRING=Release" not in cache:
            raise RuntimeError(f"Release build required: {build}")
        print(run("cmake", "--build", build, "--parallel", "6"))
    artifacts = []
    with tempfile.TemporaryDirectory(prefix="quick-overlay-release-") as tmp:
        staging = pathlib.Path(tmp)
        for platform, build in builds.items():
            folder = staging / f"{NAME}-{version}-{platform}"
            folder.mkdir()
            run("cmake", "--install", build, "--prefix", folder, "--strip")
            add_docs(folder, version)
            if platform == "macOS-arm64":
                bundle = folder / f"{MODULE}.plugin"
                binary = bundle / f"Contents/MacOS/{MODULE}"
                with (bundle / "Contents/Info.plist").open("rb") as file:
                    if plistlib.load(file)["CFBundleShortVersionString"] != version:
                        raise RuntimeError("macOS bundle version mismatch")
                if run("lipo", "-archs", binary).strip() != "arm64":
                    raise RuntimeError("Expected a thin arm64 binary")
                for locale in ("en-US.ini", "it-IT.ini"):
                    if not (bundle / "Contents/Resources/locale" / locale).is_file():
                        raise RuntimeError(f"Missing locale {locale} in the bundle")
                deps = run("otool", "-L", binary) + run("otool", "-l", binary)
                if any(marker in deps for marker in ("/Users/", "/opt/homebrew/", "/.deps/", "/Applications/OBS.app")):
                    raise RuntimeError("Development library paths found in installed binary")
                # The install strip invalidates the build's signature: sign the bundle again (ad hoc).
                run("codesign", "--force", "--sign", "-", bundle)
                run("codesign", "--verify", "--strict", "--verbose=2", bundle)
            else:
                dll = folder / MODULE / "bin/64bit" / f"{MODULE}.dll"
                print(run(ROOT / "scripts/check-windows-dll.sh", dll, WINDOWS[platform]))
                for locale in ("en-US.ini", "it-IT.ini"):
                    if not (folder / MODULE / "data/locale" / locale).is_file():
                        raise RuntimeError(f"Missing locale {locale} in {platform}")
            destination = output / f"{folder.name}.zip"
            archive(folder, destination)
            if platform == "macOS-arm64":
                # Check the archive users actually receive, not just the staging tree.
                extracted = staging / "extracted"
                with zipfile.ZipFile(destination) as zipped:
                    zipped.extractall(extracted)
                extracted_bundle = extracted / folder.name / f"{MODULE}.plugin"
                (extracted_bundle / f"Contents/MacOS/{MODULE}").chmod(0o755)  # zipfile drops modes
                run("codesign", "--verify", "--strict", "--verbose=2", extracted_bundle)
            artifacts.append(destination)
        source = staging / f"{NAME}-{version}-source"
        source.mkdir()
        for directory in ("src", "tests", "scripts", "cmake", "docs", "data"):
            shutil.copytree(ROOT / directory, source / directory,
                            ignore=shutil.ignore_patterns("__pycache__", ".DS_Store", "*.pyc"))
        for filename in ("CMakeLists.txt", "README.md", "README.it.md", "LICENSE", "CHANGELOG.md",
                         "THIRD_PARTY_NOTICES.md", ".gitignore", ".clang-format"):
            shutil.copy2(ROOT / filename, source / filename)
        source_zip = output / f"{source.name}.zip"
        archive(source, source_zip)
        artifacts.append(source_zip)
    sums = "".join(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in artifacts)
    (output / "SHA256SUMS.txt").write_text(sums)
    print(sums, end="")
    print(f"Verified packages ready in {output}")


if __name__ == "__main__":
    main()
