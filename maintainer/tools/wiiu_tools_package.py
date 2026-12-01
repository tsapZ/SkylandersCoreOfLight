"""wiiu_tools_package.py [--out <folder>] [--cache <folder>]: builds the converter package that Core of Light's
"Wii U figures" button downloads (CoL #56): SkyP4tcher's superpatcher (SuperChargers) and imagipatcher (Imaginators),
which turn the player's own extracted Wii U files into the Xbox 360 format, with everything they need to run, so the
player never installs Python:

    python/          the embeddable CPython for Windows (python.org)
    site-packages/   numpy and scipy, unpacked from their PyPI wheels
    ffmpeg/          ffmpeg.exe (BtbN's LGPL build: the tools check every converted sound bank with its xma2 decoder)
    superpatcher/, imagipatcher/   the tools' tagged source, unchanged
    LICENSES/        every part's licence
    manifest.json    what is in it: versions, where each part came from, its SHA-256

Every download is pinned below and checked against the SHA-256 its source publishes (PyPI and GitHub list them; the
python.org zip and GitHub's source zips are recorded on the first build and pinned here after). The zip and its
.sha256 go into --out; the launcher pins that hash. A new tool version = a new pin and a new package.

Stdlib only. Downloads are cached in --cache (default %LOCALAPPDATA%\\SkylandersDev\\cache\\wiiu-tools).
"""
import argparse
import hashlib
import json
import os
import pathlib
import shutil
import subprocess
import sys
import urllib.request
import zipfile

PACKAGE = "CoreOfLight-WiiU-Tools"
PACKAGE_VERSION = "3"

# What goes in. A sha256 of None is recorded on download and printed, to be pinned here.
PYTHON = {"version": "3.14.10",
          "url": "https://www.python.org/ftp/python/3.14.10/python-3.14.10-embed-amd64.zip",
          "sha256": "90905e64a840557d8c1bc4f5b74db3d7ee85e3ffb217611cac1c7813acea4159"}
WHEELS = [  # (project, version): the cp314 win_amd64 wheel, its hash from PyPI
    ("numpy", "2.5.5"),
    ("scipy", "1.18.1"),
]
# BtbN's "latest" build is replaced every day, so the one package 2 shipped and was tested with is pinned by its hash: a
# copy of it in the cache is used as it is; without one, the day's build with GitHub's asset digest (then pin that).
FFMPEG = {"release": "latest", "asset": "ffmpeg-n8.1-latest-win64-lgpl-8.1.zip",
          "sha256": "60fa9d234dc500e48af0d06de60238df5bd162968d4babca2abcaa0549c4ac77"}
TOOLS = [  # (repo, tag, the script the launcher runs): v0.2.0 has --install / --uninstall and PROGRESS lines (#56)
    ("superpatcher", "v0.2.0", "superpatcher.py"),
    # v0.2.1: game_heap_extra on builds that read it; v0.2.2 (package 3): also finds the Windows builds, which keep
    # the setting's name in the code, by their "Mods: game heap" log line (SkyP4tcher, tested in game 2026-11-20)
    ("imagipatcher", "v0.2.2", "imagipatcher.py"),
]
OWNER = "SkyP4tcher"
USER_AGENT = "CoreOfLight-maintainer"

# --platform linux (Core of Light #173, the Steam Deck): the same tools and versions for x86_64 Linux. Python from
# python-build-standalone (a relocatable CPython, the "install_only" build), numpy and scipy from their manylinux_2_28
# wheels, ffmpeg from BtbN's static LGPL linux64 build. The package is a zip like the Windows one (the launcher has one
# unpacker); the executables get their x bits in the zip, and the launcher sets them again after unpacking.
LINUX_SUFFIX = "linux-x86_64"
PYTHON_LINUX = {"version": "3.14.10", "release": "20261124",
                "asset": "cpython-3.14.10+20261124-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
                "sha256": "73ee0629c19e9f87077f318cd50d7e703137c274479ce8e8fd5723e75c86c9bc"}
FFMPEG_LINUX = {"release": "latest", "asset": "ffmpeg-n8.1-latest-linux64-lgpl-8.1.tar.xz",
                "sha256": "8d881413b1a74512f970f1b7d9e6ab3891e1d8a52cd5b942849936275abf1152"}


def fetch(url, cache, name, sha256=None):
    """The file at url in the cache (downloaded once), checked against sha256 when given; returns (path, sha256)."""
    path = cache / name
    if not path.exists():
        print(f"download {url}")
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        tmp = path.with_suffix(path.suffix + ".part")
        with urllib.request.urlopen(req, timeout=120) as r, open(tmp, "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
        tmp.replace(path)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if sha256 and digest != sha256:
        path.unlink()
        raise SystemExit(f"{name}: sha256 {digest}, expected {sha256} (removed from the cache)")
    return path, digest


def get_json(url):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.load(r)


def unzip(path, target, strip_top=False, only=None):
    """Extracts path into target; strip_top drops the archive's single top folder; only(name) filters members."""
    with zipfile.ZipFile(path) as z:
        for info in z.infolist():
            name = info.filename
            if strip_top:
                name = name.split("/", 1)[1] if "/" in name else ""
            if not name or name.endswith("/") or (only and not only(name)):
                continue
            dest = target / name
            # (not Path.is_relative_to: that needs Python 3.9, and the maintainer tools run on 3.8 too)
            if os.path.commonpath([str(dest.resolve()), str(target.resolve())]) != str(target.resolve()):
                raise SystemExit(f"{path.name}: {info.filename} leaves the folder")
            dest.parent.mkdir(parents=True, exist_ok=True)
            with z.open(info) as src, open(dest, "wb") as out:
                shutil.copyfileobj(src, out)


def untar(path, target, strip_top=True, only=None):
    """Extracts a .tar.gz / .tar.xz into target like unzip. A symlink becomes a copy of the file it points to (the
    package is a zip, and a Windows build machine makes no links); directories and links to directories are skipped."""
    import tarfile
    links = []
    with tarfile.open(path) as t:
        for m in t.getmembers():
            name = m.name.split("/", 1)[1] if strip_top and "/" in m.name else ("" if strip_top else m.name)
            if not name or m.isdir() or (only and not only(name)):
                continue
            dest = target / name
            if os.path.commonpath([str(dest.resolve()), str(target.resolve())]) != str(target.resolve()):
                raise SystemExit(f"{path.name}: {m.name} leaves the folder")
            if m.issym() or m.islnk():
                links.append((dest, m.linkname if m.issym() else m.linkname.split("/", 1)[-1], m.issym()))
                continue
            if not m.isfile():
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            with t.extractfile(m) as src, open(dest, "wb") as out:
                shutil.copyfileobj(src, out)
    # In passes: a link to a link listed later gets its file once that one is there. A target outside the folder
    # (an absolute path, or ../ out of it) is refused.
    inside = str(target.resolve())
    for _ in range(8):
        left = []
        for dest, link, relative in links:
            source = (dest.parent / link) if relative else (target / link)
            if os.path.commonpath([str(source.resolve()), inside]) != inside:
                raise SystemExit(f"{path.name}: the link {dest.name} -> {link} leaves the folder")
            if source.is_file():
                if not (dest.exists() and os.path.samefile(source, dest)):
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(source, dest)
            else:
                left.append((dest, link, relative))
        if len(left) == len(links):
            break
        links = left
    for dest, link, _ in links:
        print(f"note: {dest.name} -> {link} left out (a link to a folder or to nothing)")


def build_linux(out, cache):
    """The Linux package: CoreOfLight-WiiU-Tools-<version>-linux-x86_64.zip (see LINUX_SUFFIX)."""
    stage = out / f"{PACKAGE}-{PACKAGE_VERSION}-{LINUX_SUFFIX}"
    if stage.exists():
        shutil.rmtree(stage)
    (stage / "LICENSES").mkdir(parents=True)
    manifest = {"package": PACKAGE, "version": PACKAGE_VERSION, "platform": LINUX_SUFFIX, "parts": []}

    # Python: python-build-standalone's install_only build (python/bin/python3, python/lib/...); the packages and the
    # tools are found through PYTHONPATH, which the launcher sets (no ._pth file on Linux).
    url = (f"https://github.com/astral-sh/python-build-standalone/releases/download/{PYTHON_LINUX['release']}/"
           + PYTHON_LINUX["asset"].replace("+", "%2B"))
    path, digest = fetch(url, cache, PYTHON_LINUX["asset"], PYTHON_LINUX["sha256"])
    # Without share/terminfo: names there differ only in case (terminfo/N and terminfo/n), which a Windows build folder
    # can't hold, and the tools use no terminal.
    untar(path, stage / "python", only=lambda n: not n.startswith("share/terminfo/"))
    # The links came as copies: one interpreter (python3, what the launcher runs) and one libpython (its soname).
    for extra in ("bin/python", "bin/python3.14", "lib/libpython3.14.so"):
        (stage / "python" / extra).unlink(missing_ok=True)
    lic = next((stage / "python").glob("lib/python3*/LICENSE.txt"), None)
    if lic:
        shutil.copy(lic, stage / "LICENSES" / "python.txt")
    manifest["parts"].append({"name": "python", "version": PYTHON_LINUX["version"], "url": url, "sha256": digest,
                              "source": "https://github.com/astral-sh/python-build-standalone"})

    tag = "cp" + "".join(PYTHON_LINUX["version"].split(".")[:2])
    for project, version in WHEELS:
        files = get_json(f"https://pypi.org/pypi/{project}/{version}/json")["urls"]
        wheel = next(f for f in files if f"-{tag}-{tag}-manylinux" in f["filename"] and f["filename"].endswith("x86_64.whl"))
        path, digest = fetch(wheel["url"], cache, wheel["filename"], wheel["digests"]["sha256"])
        unzip(path, stage / "site-packages")
        lic = next((stage / "site-packages").glob(f"{project}-{version}.dist-info/**/LICENSE*.txt"), None)
        if lic:
            shutil.copy(lic, stage / "LICENSES" / f"{project}.txt")
        manifest["parts"].append({"name": project, "version": version, "url": wheel["url"], "sha256": digest})

    pinned = bool(FFMPEG_LINUX.get("sha256") and (cache / FFMPEG_LINUX["asset"]).exists())
    if pinned:
        url = f"https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/{FFMPEG_LINUX['asset']}"
        path, digest = fetch(url, cache, FFMPEG_LINUX["asset"], FFMPEG_LINUX["sha256"])
    else:
        release = get_json("https://api.github.com/repos/BtbN/FFmpeg-Builds/releases/tags/latest")
        asset = next(a for a in release["assets"] if a["name"] == FFMPEG_LINUX["asset"])
        url = asset["browser_download_url"]
        path, digest = fetch(url, cache, asset["name"], asset["digest"].split(":", 1)[1])
    untar(path, stage / "ffmpeg", only=lambda n: n in ("bin/ffmpeg", "LICENSE.txt"))
    (stage / "ffmpeg" / "bin" / "ffmpeg").replace(stage / "ffmpeg" / "ffmpeg")
    (stage / "ffmpeg" / "bin").rmdir()
    (stage / "ffmpeg" / "LICENSE.txt").replace(stage / "LICENSES" / "ffmpeg.txt")
    manifest["parts"].append({"name": "ffmpeg", "version": FFMPEG_LINUX["asset"], "url": url, "sha256": digest,
                              "pinned": pinned, "source": "https://github.com/FFmpeg/FFmpeg"})

    for repo, tag_name, script in TOOLS:
        commit = get_json(f"https://api.github.com/repos/{OWNER}/{repo}/commits/{tag_name}")["sha"]
        url = f"https://codeload.github.com/{OWNER}/{repo}/zip/{commit}"
        path, digest = fetch(url, cache, f"{repo}-{commit[:12]}.zip")
        unzip(path, stage / repo, strip_top=True)
        shutil.copy(stage / repo / "LICENSE", stage / "LICENSES" / f"{repo}.txt")
        manifest["parts"].append({"name": repo, "version": tag_name, "commit": commit, "url": url, "sha256": digest,
                                  "script": f"{repo}/{script}"})

    (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (stage / "README.txt").write_text(
        "Core of Light's Wii U converter package for Linux x86_64 (tsapZ/SkylandersCoreOfLight#56, #173).\n\n"
        "SkyP4tcher's superpatcher and imagipatcher, which turn your own extracted Wii U SuperChargers or\n"
        "Imaginators files into the Xbox 360 format, with the Python, numpy, scipy and ffmpeg they need.\n"
        "Core of Light downloads and runs it; manifest.json says where every part comes from, LICENSES has\n"
        "their licences (the tools are LGPL-2.1-or-later, ffmpeg is an LGPL build).\n", encoding="utf-8")

    archive = out / f"{stage.name}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(stage.rglob("*")):
            if not f.is_file() or "__pycache__" in f.parts:
                continue
            rel = f.relative_to(stage)
            info = zipfile.ZipInfo.from_file(f, f.relative_to(out).as_posix())
            executable = rel.parts[:2] == ("python", "bin") or rel.as_posix() == "ffmpeg/ffmpeg"
            info.external_attr = ((0o100755 if executable else 0o100644) << 16)
            info.create_system = 3  # Unix: unzip and libarchive take the mode from external_attr
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(f, "rb") as src:
                z.writestr(info, src.read(), compresslevel=9)
    check_linux(archive, stage.name)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / (archive.name + ".sha256")).write_text(f"{digest}  {archive.name}\n", encoding="ascii")
    print(f"{archive} {archive.stat().st_size // (1 << 20)} MB sha256 {digest}")
    for part in manifest["parts"]:
        if part.get("pinned") is False:
            print(f"pin {part['name']}: sha256 {part['sha256']}")


def wsl_path(p):
    """A Windows path on a drive letter as WSL sees it (/mnt/<drive>/...)."""
    drive, rest = os.path.splitdrive(str(pathlib.Path(p).resolve()))
    if len(drive) != 2 or drive[1] != ":":
        raise SystemExit(f"{p}: not on a drive letter (WSL reaches those as /mnt/<letter>)")
    return "/mnt/" + drive.rstrip(":").lower() + rest.replace("\\", "/")


def check_linux(archive, top):
    """The finished zip as a player gets it: unpacked under WSL by the normal user (not root) into a scratch folder,
    each file with the mode the zip gives it (as the launcher's unpacker does), nothing chmod-ed afterwards; then
    numpy and scipy.signal import with the package's Python, both tools answer --help with --install / --uninstall,
    ffmpeg has xma2. The build machine is Windows, so all of it runs through wsl."""
    import shlex
    q = shlex.quote
    scratch = "/tmp/coreoflight-wiiu-check"
    unpack = ("import os, sys, zipfile\n"
              "z = zipfile.ZipFile(sys.argv[1])\n"
              "for i in z.infolist():\n"
              "    path = z.extract(i, sys.argv[2])\n"
              "    mode = (i.external_attr >> 16) & 0o777\n"
              "    if mode: os.chmod(path, mode)\n")
    root = f"{scratch}/{top}"
    env = (f"env -i HOME=/tmp PATH={q(root + '/ffmpeg')}:/usr/bin:/bin PYTHONPATH={q(root + '/site-packages')} "
           "PYTHONNOUSERSITE=1 LANG=C.UTF-8")
    py = q(f"{root}/python/bin/python3")

    def wsl(script):
        return subprocess.run(["wsl", "--", "bash", "-c", script], capture_output=True, text=True, timeout=900)

    r = wsl(f"rm -rf {scratch} && mkdir -p {scratch} && python3 -c {q(unpack)} {q(wsl_path(archive))} {scratch}")
    if r.returncode:
        raise SystemExit("linux unpack failed: " + (r.stderr or r.stdout)[-800:])
    try:
        r = wsl(f"cd {q(root)} && {env} {py} -c 'import numpy, scipy, scipy.signal; print(numpy.__version__, scipy.__version__)'")
        if r.returncode:
            raise SystemExit("linux python check failed: " + (r.stderr or r.stdout)[-800:])
        print("linux python ok:", r.stdout.strip())
        for repo, _, script in TOOLS:
            r = wsl(f"cd {q(root)} && {env} {py} {q(root + '/' + repo + '/' + script)} --help")
            if r.returncode or "usage" not in r.stdout.lower() or "--install" not in r.stdout or "--uninstall" not in r.stdout:
                raise SystemExit(f"linux {repo} --help failed: {(r.stderr or r.stdout)[-800:]}")
            print(f"linux {repo} ok")
        r = wsl(f"{q(root + '/ffmpeg/ffmpeg')} -hide_banner -decoders")
        if r.returncode or " xma2 " not in r.stdout:
            raise SystemExit("linux ffmpeg has no xma2 decoder: " + r.stderr[-400:])
        print("linux ffmpeg ok: xma2 decoder")
    finally:
        wsl(f"rm -rf {scratch}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(pathlib.Path(os.environ["LOCALAPPDATA"]) / "SkylandersDev" / "release" / "wiiu-tools"))
    ap.add_argument("--cache", default=str(pathlib.Path(os.environ["LOCALAPPDATA"]) / "SkylandersDev" / "cache" / "wiiu-tools"))
    ap.add_argument("--platform", choices=("windows", "linux"), default="windows")
    args = ap.parse_args()
    out, cache = pathlib.Path(args.out), pathlib.Path(args.cache)
    cache.mkdir(parents=True, exist_ok=True)
    if args.platform == "linux":
        return build_linux(out, cache)
    stage = out / f"{PACKAGE}-{PACKAGE_VERSION}"
    if stage.exists():
        shutil.rmtree(stage)
    (stage / "LICENSES").mkdir(parents=True)
    manifest = {"package": PACKAGE, "version": PACKAGE_VERSION, "parts": []}

    # Python: the embeddable zip, told where the packages and the tools are (its ._pth replaces sys.path).
    path, digest = fetch(PYTHON["url"], cache, pathlib.Path(PYTHON["url"]).name, PYTHON["sha256"])
    unzip(path, stage / "python")
    pth = next((stage / "python").glob("python3*._pth"))
    lines = [l for l in pth.read_text(encoding="ascii").splitlines() if l.strip() and not l.startswith("#")]
    pth.write_text("\n".join(lines + ["../site-packages"]) + "\n", encoding="ascii")
    shutil.copy(stage / "python" / "LICENSE.txt", stage / "LICENSES" / "python.txt")
    manifest["parts"].append({"name": "python", "version": PYTHON["version"], "url": PYTHON["url"], "sha256": digest,
                              "pinned": bool(PYTHON["sha256"])})

    # numpy, scipy: the wheels for this Python, hashes from PyPI.
    tag = "cp" + "".join(PYTHON["version"].split(".")[:2])
    for project, version in WHEELS:
        files = get_json(f"https://pypi.org/pypi/{project}/{version}/json")["urls"]
        wheel = next(f for f in files if f["filename"].endswith(f"-{tag}-{tag}-win_amd64.whl"))
        path, digest = fetch(wheel["url"], cache, wheel["filename"], wheel["digests"]["sha256"])
        unzip(path, stage / "site-packages")
        lic = next((stage / "site-packages").glob(f"{project}-{version}.dist-info/**/LICENSE*.txt"), None)
        if lic:
            shutil.copy(lic, stage / "LICENSES" / f"{project}.txt")
        manifest["parts"].append({"name": project, "version": version, "url": wheel["url"], "sha256": digest})

    # ffmpeg: only ffmpeg.exe and the licence from BtbN's static LGPL build.
    url = f"https://github.com/BtbN/FFmpeg-Builds/releases/download/{FFMPEG['release']}/{FFMPEG['asset']}"
    if FFMPEG.get("sha256") and (cache / FFMPEG["asset"]).exists():
        path, digest = fetch(url, cache, FFMPEG["asset"], FFMPEG["sha256"])
    else:
        release = get_json(f"https://api.github.com/repos/BtbN/FFmpeg-Builds/releases/tags/{FFMPEG['release']}")
        asset = next(a for a in release["assets"] if a["name"] == FFMPEG["asset"])
        url = asset["browser_download_url"]
        path, digest = fetch(url, cache, asset["name"], asset["digest"].split(":", 1)[1])
    unzip(path, stage / "ffmpeg", strip_top=True, only=lambda n: n in ("bin/ffmpeg.exe", "LICENSE.txt"))
    (stage / "ffmpeg" / "bin" / "ffmpeg.exe").replace(stage / "ffmpeg" / "ffmpeg.exe")
    (stage / "ffmpeg" / "bin").rmdir()
    (stage / "ffmpeg" / "LICENSE.txt").replace(stage / "LICENSES" / "ffmpeg.txt")
    manifest["parts"].append({"name": "ffmpeg", "version": FFMPEG["asset"], "url": url,
                              "sha256": digest, "source": "https://github.com/FFmpeg/FFmpeg"})

    # The tools at their tags, unchanged.
    for repo, tag_name, script in TOOLS:
        commit = get_json(f"https://api.github.com/repos/{OWNER}/{repo}/commits/{tag_name}")["sha"]
        url = f"https://codeload.github.com/{OWNER}/{repo}/zip/{commit}"
        path, digest = fetch(url, cache, f"{repo}-{commit[:12]}.zip")
        unzip(path, stage / repo, strip_top=True)
        shutil.copy(stage / repo / "LICENSE", stage / "LICENSES" / f"{repo}.txt")
        manifest["parts"].append({"name": repo, "version": tag_name, "commit": commit, "url": url, "sha256": digest,
                                  "script": f"{repo}/{script}"})

    (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (stage / "README.txt").write_text(
        "Core of Light's Wii U converter package (tsapZ/SkylandersCoreOfLight#56).\n\n"
        "SkyP4tcher's superpatcher and imagipatcher, which turn your own extracted Wii U SuperChargers or\n"
        "Imaginators files into the Xbox 360 format, with the Python, numpy, scipy and ffmpeg they need.\n"
        "Core of Light downloads and runs it; manifest.json says where every part comes from, LICENSES has\n"
        "their licences (the tools are LGPL-2.1-or-later, ffmpeg is an LGPL build).\n", encoding="utf-8")

    check(stage)

    archive = out / f"{PACKAGE}-{PACKAGE_VERSION}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(stage.rglob("*")):
            if f.is_file() and "__pycache__" not in f.parts:
                z.write(f, f.relative_to(out).as_posix())
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / (archive.name + ".sha256")).write_text(f"{digest}  {archive.name}\n", encoding="ascii")
    print(f"{archive} {archive.stat().st_size // (1 << 20)} MB sha256 {digest}")
    for part in manifest["parts"]:
        if part.get("pinned") is False:
            print(f"pin {part['name']}: sha256 {part['sha256']}")


def check(stage):
    """The package runs on its own: numpy and scipy.signal import, both tools answer --help with the --install and
    --uninstall the launcher calls, ffmpeg has xma2."""
    py = stage / "python" / "python.exe"
    env = {k: v for k, v in os.environ.items() if not k.startswith("PYTHON")}
    env["PATH"] = str(stage / "ffmpeg") + os.pathsep + env.get("PATH", "")
    run = lambda *cmd: subprocess.run(cmd, capture_output=True, text=True, env=env, cwd=stage, timeout=300)
    r = run(str(py), "-c", "import numpy, scipy, scipy.signal; print(numpy.__version__, scipy.__version__)")
    if r.returncode:
        raise SystemExit("python check failed: " + r.stderr[-800:])
    print("python ok:", r.stdout.strip())
    for repo, _, script in TOOLS:
        r = run(str(py), str(stage / repo / script), "--help")
        if r.returncode or "usage" not in r.stdout.lower():
            raise SystemExit(f"{repo} --help failed: {(r.stderr or r.stdout)[-800:]}")
        if "--install" not in r.stdout or "--uninstall" not in r.stdout:
            raise SystemExit(f"{repo} has no --install / --uninstall (the launcher calls them)")
        v = run(str(py), str(stage / repo / script), "--version")
        print(f"{repo} ok: {(v.stdout or v.stderr).strip()}")
    r = run(str(stage / "ffmpeg" / "ffmpeg.exe"), "-hide_banner", "-decoders")
    if r.returncode or " xma2 " not in r.stdout:
        raise SystemExit("ffmpeg has no xma2 decoder")
    print("ffmpeg ok: xma2 decoder")


if __name__ == "__main__":
    sys.exit(main())
