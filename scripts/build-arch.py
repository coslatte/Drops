"""Build Drops for Arch x86_64 without modifying Blood's immutable package cache."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CACHE = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "blood/v1/pkgs"
WGPU = "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-x86_64-release.zip"
DIGEST = "95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a"


def run(*args, cwd=ROOT):
    subprocess.run(args, cwd=cwd, check=True)


def build(work):
    run("blood", "pkg", "fetch")
    archive = ROOT / ".local/wgpu-v29.0.1.1.zip"
    if not archive.exists():
        run("curl", "--fail", "--location", "--proto", "=https", "--output", work / "wgpu.zip", WGPU)
        (work / "wgpu.zip").replace(archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != DIGEST:
        raise SystemExit(f"Unexpected wgpu-native checksum. Remove {archive} before retrying.")

    # Blood requires all non-system headers to live inside the FFI package.
    # Make a temporary Git source using only the verified packages from the lock.
    deps = work / "blood"
    app = work / "drops"
    app.mkdir()
    packages = re.findall(r'name: "([^"]+)"[^}]*?hash: "blake3:([0-9a-f]+)"\s+path: "([^"]+)"',
                          (ROOT / "package.lock").read_text())
    for _, digest, path in packages:
        shutil.copytree(CACHE / digest, deps / path, dirs_exist_ok=True)
    with zipfile.ZipFile(archive) as z:
        for entry in ["include/webgpu/webgpu.h", "include/webgpu/wgpu.h"]:
            z.extract(entry, deps / "pkg/ui/.local-wgpu")
        z.extract("lib/libwgpu_native.so", work)
    members = ", ".join(f'"{path}"' for _, _, path in packages)
    (deps / "workspace.blood").write_text("Workspace { members: [" + members + "] }\n")
    run("git", "init", "-q", cwd=deps)
    run("git", "add", "-f", "pkg", "workspace.blood", cwd=deps)
    run("git", "-c", "user.name=Drops", "-c", "user.email=build@localhost",
        "commit", "-qm", "Stage Blood UI with wgpu-native headers", cwd=deps)
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=deps, text=True).strip()
    manifest = (ROOT / "package.blood").read_text()
    lines = []
    for name, _, path in packages:
        source = f'.Git {{ url: "{deps.as_uri()}", rev: "{rev}", path: "{path}" }}'
        if name == "ui":
            manifest = manifest.replace("source: .Blood", "source: " + source)
        else:
            lines.append(f'        Dep {{ name: "{name}", source: {source} }}')
    (app / "package.blood").write_text(manifest.replace("    ]\n    ffi:", "\n".join(lines) + "\n    ]\n    ffi:"))
    for file in [*ROOT.glob("*.blood"), *ROOT.glob("native_*.[ch]")]:
        if file.name != "package.blood":
            shutil.copy(file, app)
    os.environ["BLOOD_PKG_ALLOW_LOCAL"] = "1"
    run("blood", "pkg", "lock", cwd=app)
    run("blood", "pkg", "fetch", cwd=app)
    ui_hash = re.search(r'name: "ui"[^}]*?hash: "blake3:([0-9a-f]+)"', (app / "package.lock").read_text())[1]
    os.environ["DROPS_HEADERS"] = str(CACHE / ui_hash / ".local-wgpu/include")
    os.environ["DROPS_LIB"] = str(work / "lib")
    os.environ["BLOOD_CC"] = str(ROOT / "blood-cc")
    output = ROOT / "dist/arch"
    (output / "bin").mkdir(parents=True, exist_ok=True)
    (output / "lib/drops").mkdir(parents=True, exist_ok=True)
    run("blood", "build", "drops.main", "--release", "-o", output / "bin/drops", cwd=app)
    shutil.copy(work / "lib/libwgpu_native.so", output / "lib/drops")
    shutil.copytree(ROOT / "licenses", output / "share/licenses/drops", dirs_exist_ok=True)
    (output / "share/doc/drops").mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / "README.md", output / "share/doc/drops")


if __name__ == "__main__":
    (ROOT / ".local").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / ".local") as directory:
        build(Path(directory))
