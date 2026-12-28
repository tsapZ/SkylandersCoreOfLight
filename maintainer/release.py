"""release.py: one tool for the steps every release of the six games and the launcher goes through.

    python maintainer/release.py status
    python maintainer/release.py bump --sdk <sha> --lib <sha> -m <message file> [--status "<line>"] [--push]
    python maintainer/release.py version 0.3.0-beta.1 [--repos ...] [--status "<line>"] [--push]
    python maintainer/release.py build [--recipe build-release|package-installer] [--test] [--pgo] [--repos ...]
    python maintainer/release.py check [--history] [--repos ...]
    python maintainer/release.py publish --notes <folder> [--platforms windows linux|all] [--add] [--repos ...] [--dry-run]

--repos takes repository names (SSARecomp ... SkylandersCoreOfLight) or "games" / "all"; the default
is all seven (bump: the repositories that have the submodule). Commit messages come from a file
(-m), never from the command line, so umlauts and backslashes arrive as written.

publish wants a folder with the release notes: <Repo>.md (what changed in that game) and/or
common.md (what changed everywhere), in that order; the installing, reporting and disclaimer
paragraphs are added here. It refuses a repository that fails `check`, isn't pushed, or already
has the tag. The Linux tarballs have no version in their name, so `build` writes a `.provenance`
sidecar (version and SHA-256) next to each and `publish` refuses one that is missing, names another
version, or whose digest no longer matches.
"""
import argparse
import datetime
import glob
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import skylanders as sk  # noqa: E402

GH = "tsapZ"


def pick_repos(names, default=None):
    if not names:
        return list(default or sk.REPOS)
    out = []
    for n in names:
        if n == "all":
            out += sk.REPOS
        elif n == "games":
            out += [g.repo for g in sk.GAMES]
        elif n in sk.REPOS:
            out.append(n)
        else:
            raise SystemExit(f"unknown repository {n!r}; one of: {', '.join(sk.REPOS)}, games, all")
    return list(dict.fromkeys(out))


def run(cmd, cwd=None, log=None, path_first=None):
    """A command; its output goes to `log` (a path) if given; `path_first` goes in front of PATH.
    Returns the exit code."""
    env = None
    if path_first:
        env = dict(os.environ, PATH=str(path_first) + os.pathsep + os.environ.get("PATH", ""))
    if log:
        log.parent.mkdir(parents=True, exist_ok=True)
        with open(log, "w", encoding="utf-8", errors="replace") as f:
            return subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, env=env).returncode
    return subprocess.run(cmd, cwd=cwd, env=env).returncode


STALE_PCH = "has been modified since the precompiled header"
# A game that runs from the build folder keeps its exe and DLLs open: the copy of a DLL or the link fails.
LOCKED = ("Permission denied", "LNK1104", "being used by another process")


def running_from(build_dir):
    """The names of the programs that run from build_dir (Windows only; empty elsewhere)."""
    if os.name != "nt":
        return []
    script = "Get-Process | Where-Object { $_.Path } | ForEach-Object { $_.Path }"
    r = subprocess.run(["powershell", "-NoProfile", "-Command", script], capture_output=True, text=True, errors="replace")
    root = str(pathlib.Path(build_dir).resolve()).lower() + os.sep
    # Resolved: a test may start the game over a junction to this folder.
    paths = [pathlib.Path(p.strip()) for p in r.stdout.splitlines() if "recompiled" in p.lower()]
    return sorted({p.name for p in paths if str(p.resolve()).lower().startswith(root)})


def wait_until_free(build_dir, minutes=20):
    """Waits until no program runs from build_dir; False when one still does after `minutes`."""
    until = time.time() + minutes * 60
    while names := running_from(build_dir):
        if time.time() > until:
            return False
        print(f"  waiting for {', '.join(names)}, which runs from {build_dir}", flush=True)
        time.sleep(30)
    return True


def run_build(cmd, cwd, log, path_first, build_dir):
    """run() for a build step, once more after a new generated source list (below) or a stale precompiled header.
    Codegen runs inside the build and rewrites the generated <game>_pch.h when the SDK's template changed, but the
    header isn't one of the codegen step's declared outputs, so ninja had already judged the old .pch current and every
    recompiled file failed (next41, 2026-12-06: all six games and the sibling at once). The header is new by then:
    without the .pch the second run makes it anew."""
    started = datetime.datetime.now().timestamp()
    wait_until_free(build_dir)
    code = run(cmd, cwd=cwd, log=log, path_first=path_first)
    if code == 0 or not log:
        return code
    text = log.read_text(encoding="utf-8", errors="replace")
    # A test game started from this folder while it was built (next69, 2026-12-22): once more when it is gone.
    if any(sign in text for sign in LOCKED) and wait_until_free(build_dir):
        print(f"  a file in {build_dir} was in use: building again", flush=True)
        return run(cmd, cwd=cwd, log=log, path_first=path_first)
    # A checkout with no generated code yet (a worktree made anew: SuperChargers' sibling after the 2026-12-07 clean-up,
    # next44) generates it inside its first build, after configure took the old, empty source list: the link then
    # misses PPCImageConfig and the functions. The new generated/<target>/sources.cmake is a configure input, so the
    # second run configures again with every file.
    lists = list(pathlib.Path(cwd).glob("generated/*/sources.cmake"))
    if "undefined symbol" in text and any(p.stat().st_mtime >= started for p in lists):
        print(f"  codegen wrote a new source list during the build in {cwd}: building again with it")
        return run(cmd, cwd=cwd, log=log, path_first=path_first)
    if STALE_PCH not in text:
        return code
    stale = [p for pattern in ("CMakeFiles/*/cmake_pch*.pch", "CMakeFiles/*/cmake_pch*.gch")
             for p in pathlib.Path(build_dir).glob(pattern)]
    for p in stale:
        p.unlink()
    print(f"  stale precompiled header after codegen: {len(stale)} removed in {build_dir}, building again")
    return run(cmd, cwd=cwd, log=log, path_first=path_first)


def gh(*args):
    r = subprocess.run(["gh", *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
    return r.returncode, r.stdout.strip()


def is_clean(repo):
    return not sk.git(repo, "status", "--porcelain")


def write_keeping_format(path, edit):
    """Rewrites a text file through `edit(text) -> text`, keeping its BOM and line endings."""
    raw = path.read_bytes()
    bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw.decode("utf-8-sig")
    crlf = "\r\n" in text
    new = edit(text.replace("\r\n", "\n"))
    if crlf:
        new = new.replace("\n", "\r\n")
    path.write_bytes((b"\xef\xbb\xbf" if bom else b"") + new.encode("utf-8"))


def add_status_entry(repo, title, line):
    """A dated entry at the end of docs/STATUS.md (the launcher has none)."""
    status = sk.repo_dir(repo) / "docs" / "STATUS.md"
    if not status.exists():
        return None
    today = datetime.date.today().isoformat()
    write_keeping_format(status, lambda t: t.rstrip("\n") + f"\n\n## {today}: {title}\n\n- {line}\n")
    return "docs/STATUS.md"


# --- status -------------------------------------------------------------------------------------

def remote_tip(slug, branch):
    out = subprocess.run(["git", "ls-remote", f"https://github.com/{slug}.git", f"refs/heads/{branch}"],
                         capture_output=True, text=True).stdout.split()
    return out[0] if out else None


def cmd_status(a):
    tips = {path: remote_tip(slug, branch) for path, (slug, branch) in sk.SUBMODULES.items()}
    print("%-22s %-6s %-5s %-9s %-14s %-16s %-11s %-11s" % (
        "repository", "branch", "clean", "vs origin", "version", "latest release", "rexglue-sdk", "portal lib"))
    for repo in pick_repos(a.repos):
        d = sk.repo_dir(repo)
        if not d.exists():
            print(f"{repo:22} (no checkout at {d})")
            continue
        sk.git(repo, "fetch", "-q", "origin", check=False)
        branch = sk.git(repo, "branch", "--show-current")
        counts = sk.git(repo, "rev-list", "--left-right", "--count", "HEAD...@{u}", check=False).split()
        vs = f"+{counts[0]}/-{counts[1]}" if len(counts) == 2 else "?"
        code, latest = gh("release", "list", "-R", f"{GH}/{repo}", "--limit", "1", "--json", "tagName",
                          "--jq", ".[0].tagName")
        pins = []
        for path in sk.SUBMODULES:
            entry = sk.git(repo, "ls-tree", "HEAD", path, check=False).split()
            if len(entry) < 3:
                pins.append("-")
                continue
            sha = entry[2]
            pins.append(sha[:7] + ("" if sha == tips[path] else "*"))
        print("%-22s %-6s %-5s %-9s %-14s %-16s %-11s %-11s" % (
            repo, branch, "yes" if is_clean(repo) else "NO", vs, sk.read_version(repo) or "?",
            latest if code == 0 else "?", pins[0], pins[1]))
    print("* = not the tip of the shared branch "
          + ", ".join(f"{slug} {branch} ({(tips[p] or '?')[:7]})" for p, (slug, branch) in sk.SUBMODULES.items()))


# --- bump ---------------------------------------------------------------------------------------

def cmd_bump(a):
    wanted = {"thirdparty/rexglue-sdk": a.sdk, "thirdparty/skylanders-portal": a.lib}
    wanted = {p: s for p, s in wanted.items() if s}
    if not wanted:
        raise SystemExit("give --sdk and/or --lib")
    pathlib.Path(a.message).read_text(encoding="utf-8")  # fails early if the file is missing
    for repo in pick_repos(a.repos):
        d = sk.repo_dir(repo)
        paths = [p for p in wanted if (d / p / ".git").exists()]
        if not paths:
            continue
        # Changes other than these submodules (moved there already for a local test) stop it.
        # (sk.git strips the output, so the first line may have lost the status's leading blank)
        other = [l for l in sk.git(repo, "status", "--porcelain").splitlines()
                 if l.split(None, 1)[-1] not in paths]
        if other:
            raise SystemExit(f"{repo}: not clean ({other[:3]}), nothing done there")
        for p in paths:
            slug, branch = sk.SUBMODULES[p]
            sub = d / p
            sk.git(sub, "fetch", "-q", f"https://github.com/{slug}.git", branch)
            # A bundle's lib/SDK commit reaches its fork branch only at tomain: until then the other games' clones
            # don't have it (next55, 2026-12-12: "git checkout --detach 7c6ccc75: does not take a path argument").
            # It comes from the shared checkout's clone then (Spyro's Adventure's thirdparty/, RULES.md), by full hash.
            shared = sk.repo_dir(sk.GAMES[0].repo) / p
            if (sk.git(sub, "cat-file", "-t", f"{wanted[p]}^{{commit}}", check=False) != "commit"
                    and shared.resolve() != sub.resolve()):
                full = sk.git(shared, "rev-parse", "--verify", f"{wanted[p]}^{{commit}}")
                sk.git(sub, "fetch", "-q", str(shared), full)
            sk.git(sub, "checkout", "-q", "--detach", wanted[p])
            sk.git(repo, "add", p)
        changed = sk.git(repo, "diff", "--cached", "--name-only")
        if not changed:
            print(f"{repo}: already there")
            continue
        if a.status:
            entry = add_status_entry(repo, a.status_title or "shared libraries", a.status)
            if entry:
                sk.git(repo, "add", entry)
        sk.git(repo, "commit", "-q", "-F", str(pathlib.Path(a.message).resolve()))
        if a.push:
            sk.git(repo, "push", "-q", "origin", "HEAD")
        print(f"{repo}: {', '.join(paths)} -> {sk.git(repo, 'log', '-1', '--format=%h')}"
              + (" (pushed)" if a.push else ""))


# --- version ------------------------------------------------------------------------------------

def stale_whats_new(repo, own_tag):
    """The newest version tag (other than own_tag) since which src/whats_new.h hasn't changed, or None. The launcher's
    "What's new" is rewritten for each release; 0.6.0-beta.1 first shipped with the last release's lines (2026-11-29)."""
    if not (sk.repo_dir(repo) / "src" / "whats_new.h").exists():
        return None
    tags = [t for t in sk.git(repo, "tag", "--list", "v*", "--sort=-v:refname").split() if t != own_tag]
    if tags and not sk.git(repo, "diff", "--name-only", tags[0], "HEAD", "--", "src/whats_new.h").strip():
        return tags[0]
    return None


def cmd_version(a):
    if not sk.VERSION_RE.match(a.version):
        raise SystemExit(f"{a.version}: want x.y.z or x.y.z-beta.N with a one-digit N")
    msg_file = pathlib.Path(a.message).resolve() if a.message else None
    for repo in pick_repos(a.repos):
        if not is_clean(repo):
            raise SystemExit(f"{repo}: not clean, nothing done there")
        # Before the version, not only in check: check comes after a build, and twice a release was built with the
        # old What's new first (0.6.0-beta.1 on 2026-11-29, 0.7.0-beta.2 on 2026-12-13).
        stale = stale_whats_new(repo, f"v{a.version}")
        if stale:
            raise SystemExit(f"{repo}: src/whats_new.h is unchanged since {stale}: rewrite it for this release first")
        path, pattern = sk.version_file(repo)
        old = sk.read_version(repo)
        if old == a.version:
            print(f"{repo}: already {a.version}")
            continue
        write_keeping_format(path, lambda t: pattern.sub(lambda m: m.group(1) + a.version + m.group(3), t, count=1))
        files = [str(path.relative_to(sk.repo_dir(repo)))]
        if a.status:
            # --status is the list of what came; a text that already starts with the lead-in keeps one.
            lead = "The setup's version for what came since the last one: "
            text = a.status[len(lead):] if a.status.startswith(lead) else a.status
            entry = add_status_entry(repo, a.version, lead + text)
            if entry:
                files.append(entry)
        sk.git(repo, "add", *files)
        if msg_file:
            sk.git(repo, "commit", "-q", "-F", str(msg_file))
        else:
            tmp = sk.WORK / "release" / "version_msg.txt"
            tmp.parent.mkdir(parents=True, exist_ok=True)
            tmp.write_text(f"{a.version}\n\nThe setup's version and a STATUS entry for what came since the last\n"
                           "release (see STATUS).\n", encoding="utf-8")
            sk.git(repo, "commit", "-q", "-F", str(tmp))
        if a.push:
            sk.git(repo, "push", "-q", "origin", "HEAD")
        print(f"{repo}: {old} -> {a.version} ({sk.git(repo, 'log', '-1', '--format=%h')})"
              + (" pushed" if a.push else ""))


# --- build --------------------------------------------------------------------------------------

# The steps that write an unversioned Linux tarball: the launcher's package_linux.sh and a game's
# `just package-linux`.
TARBALL_STEPS = {"package", "package-linux"}


def remove_stale_package_output(repo, d, arch):
    """Drop this architecture's old tarball and sidecar before packaging writes them again.

    A failed or skipped package step then cannot leave last run's file to be published. Tarballs of
    the other architecture are left alone: they may have been built on another machine, with their
    own sidecar.
    """
    for archive in sk.linux_tarballs(repo, d):
        if not archive.name.endswith(f"-linux-{arch}.tar.gz"):
            continue
        for path in (archive, sk.provenance_path(archive)):
            try:
                path.unlink()
            except FileNotFoundError:
                pass


def stamp_package_provenance(repo, d, version=None, arch=None):
    """Write the version+digest sidecar of the tarball(s) the package step just produced."""
    version = version or sk.read_version(repo)
    if not version:
        raise SystemExit(f"{repo}: no version found; set one before packaging")
    stamped = []
    for archive in sk.linux_tarballs(repo, d):
        if arch is not None and not archive.name.endswith(f"-linux-{arch}.tar.gz"):
            continue
        if not archive.is_file():
            continue
        sk.write_provenance(archive, version)
        stamped.append(archive.name)
    if stamped:
        print(f"{repo}: version+digest sidecar for {', '.join(stamped)} ({version})")
    return stamped


def vcvars():
    found = sorted(glob.glob(r"C:\Program Files\Microsoft Visual Studio\2022\*\VC\Auxiliary\Build\vcvars64.bat"))
    if not found:
        raise SystemExit("vcvars64.bat of Visual Studio 2022 not found")
    return found[-1]


def in_vs(command):
    # One command line, not a list: Python would escape the inner quotes with backslashes, which
    # cmd doesn't read. /s takes the outer quotes off and runs the rest as written.
    return f'cmd /d /s /c "call "{vcvars()}" >nul && {command}"'


def host_arch():
    """The architecture in the Linux preset and package names: amd64 or arm64."""
    machine = platform.machine().lower()
    if machine in ("x86_64", "amd64"):
        return "amd64"
    if machine in ("aarch64", "arm64"):
        return "arm64"
    raise SystemExit(f"unsupported Linux architecture: {machine or 'unknown'} (expected x86_64 or aarch64)")


def _clang_suffixes():
    """The plain name first, then each versioned one (clang-19, clang-20, ...) found or expected."""
    suffixes = [""]
    versioned = set(range(19, 31))
    for directory in os.environ.get("PATH", "").split(os.pathsep):
        try:
            names = os.listdir(directory)
        except OSError:
            continue
        for name in names:
            m = re.fullmatch(r"clang\+\+-(\d+)", name)
            if m:
                versioned.add(int(m.group(1)))
    return suffixes + [f"-{v}" for v in sorted(versioned, reverse=True)]


def linux_compilers(for_games):
    """Select the compiler pair passed to CMake. Ubuntu installs clang-19 under versioned names."""
    for suffix in _clang_suffixes():
        cc = shutil.which("clang" + suffix)
        cxx = shutil.which("clang++" + suffix)
        if not cc or not cxx:
            continue
        version = subprocess.run([cxx, "--version"], capture_output=True, text=True).stdout
        match = re.search(r"clang version (\d+)", version)
        if match and (not for_games or int(match.group(1)) >= 19):
            return [f"-DCMAKE_C_COMPILER={cc}", f"-DCMAKE_CXX_COMPILER={cxx}"]
    if for_games:
        raise SystemExit("the games' Linux build needs clang and clang++ 19 or newer (Ubuntu 24.04: clang-19)")
    raise SystemExit("the launcher's Linux build needs clang and clang++ (Ubuntu 24.04: clang-19)")


def linux_preflight():
    """Check the development packages before starting a game build."""
    missing = []
    modules = (("x11-xcb", "libx11-xcb-dev"), ("libusb-1.0", "libusb-1.0-0-dev"),
               ("libcurl", "libcurl4-openssl-dev"), ("openssl", "libssl-dev"),
               ("libarchive", "libarchive-dev"), ("gl", "libgl1-mesa-dev"))
    if not shutil.which("pkg-config"):
        missing.append("pkg-config")
    else:
        for module, package in modules:
            if subprocess.run(["pkg-config", "--exists", module]).returncode:
                missing.append(f"{module} ({package})")
    if missing:
        raise SystemExit("the games' Linux build needs: " + "; ".join(missing))


def sync_sibling(main, sib):
    """The sibling checkout `sib` at the main checkout's commit, its submodules at the commits that commit asks for
    (fetched from the main checkout's own clones of them: nothing is downloaded)."""
    head = sk.git(main, "rev-parse", "HEAD")
    sk.git(sib, "fetch", "-q", str(main), "HEAD")
    # The sibling build writes generated files anew (generated/rexglue.cmake with LF endings): `git status` calls them
    # modified while `git diff` shows nothing, and the checkout below refused to overwrite them (next42, 2026-12-07).
    # A file whose diff is empty without line endings is put back; any other change still stops the checkout.
    # (sk.git strips the output, so the first line may have lost the status's leading blank)
    for line in sk.git(sib, "status", "--porcelain", "--untracked-files=no").splitlines():
        f = line.split(None, 1)[-1] if line.strip() else ""
        if f and not sk.git(sib, "diff", "--ignore-cr-at-eol", "HEAD", "--", f):
            sk.git(sib, "checkout", "HEAD", "--", f)
    sk.git(sib, "checkout", "-q", "--detach", head)
    for path in sk.SUBMODULES:
        want = sk.git(sib, "rev-parse", f"HEAD:{path}")
        if sk.git(sib / path, "rev-parse", "HEAD", check=False) != want:
            sk.git(sib / path, "fetch", "-q", str(main / path), "HEAD")
            sk.git(sib / path, "checkout", "-q", "--detach", want)
    sk.git(sib, "-c", "protocol.file.allow=always", "submodule", "update", "-q", "--recursive")
    for path in sk.SUBMODULES:
        if sk.git(sib / path, "rev-parse", "HEAD") != sk.git(main / path, "rev-parse", "HEAD"):
            raise SystemExit(f"{sib}: {path} isn't at the main checkout's commit")


def build_siblings(repo, d, value, logs, preset):
    """The exes of the game's other builds (sk.SIBLINGS) into out/siblings/<triple>/ for the package recipes. A listed
    one whose checkout isn't set up stops the build: the game would ship naming an exe that isn't there."""
    # Not str.removesuffix: bundle.ps1 runs this with the PATH's Python 3.8 (2026-11-26).
    triple = preset[:-len("-release")] if preset.endswith("-release") else preset
    out = d / "out" / "siblings" / triple
    if out.exists():
        shutil.rmtree(out)  # never a stale exe from an earlier build
    for name in sk.SIBLINGS.get(repo, []):
        # Its real path: through a junction the compiler saw the target's path while CMake mapped the junction's, so
        # the build folder's path (with the user's name) stayed in the exe (2026-11-26, caught by `check`).
        sib = (sk.WORK / "siblings" / name).resolve()
        if not (sib / "rom" / "default.xex").exists():
            raise SystemExit(f"{repo}: {name} needs its checkout at {sib}, with a disc of that build in rom\\")
        address_map = sk.SIBLING_ADDRESS_MAPS.get(name)
        if address_map:
            # The last build's moved addresses out first: the sync's checkout refuses changed files.
            sk.git(sib, "checkout", "-q", "HEAD", "--", "config", "src")
        sync_sibling(d, sib)
        if address_map:
            tool = pathlib.Path(__file__).resolve().parent / "tools" / "title_update_addresses.py"
            r = subprocess.run([sys.executable, "-I", str(tool), "apply", str(sib), str(sib / address_map)],
                               capture_output=True, text=True)
            print("\n".join(f"{repo}: {name}: {line}" for line in (r.stdout + r.stderr).splitlines()))
            if r.returncode:
                raise SystemExit(f"{repo}: {name}: addresses the map lacks ({address_map}): add them first "
                                 "(maintainer/tools/title_update_addresses.py says how)")
        print(f"{repo}: {name} from {sib} at {sk.git(sib, 'rev-parse', '--short', 'HEAD')}")
        for step, command in (("configure", in_vs(f"cmake --preset {preset} -DSKYLANDERS_PGO_PROFILE={value}")),
                              ("build", in_vs(f"cmake --build --preset {preset}"))):
            log = logs / f"{repo}_{name}_{step}.log"
            started = datetime.datetime.now()
            code = run_build(command, sib, log, sib / "out" / "build" / preset, sib / "out" / "build" / preset)
            took = (datetime.datetime.now() - started).total_seconds()
            print(f"{repo}: {name} {step} {'ok' if code == 0 else 'FAILED'} in {took:.0f} s ({log})")
            if code:
                return False
        out.mkdir(parents=True, exist_ok=True)
        shutil.copy2(sib / "out" / "build" / preset / f"{sk.game(repo).exe}.exe", out / f"{name}.exe")
    return True


def cmd_build(a):
    logs = sk.WORK / "logs"
    failed = []
    linux = sys.platform.startswith("linux")
    preset = f"linux-{host_arch()}-release" if linux else "win-amd64-release"
    repos = pick_repos(a.repos)
    if linux:
        for_games = any(repo != sk.HUB for repo in repos)
        compilers = linux_compilers(for_games)
        if for_games:
            linux_preflight()
    for repo in repos:
        d = sk.repo_dir(repo)
        steps = []
        if repo == sk.HUB:
            if linux:
                steps.append(("configure", ["cmake", "--preset", preset, *compilers]))
                steps.append(("build", ["cmake", "--build", "--preset", preset]))
                if a.test:
                    steps.append(("test", ["ctest", "--test-dir", f"out/build/{preset}", "--output-on-failure"]))
                if a.recipe in ("package-installer", "package-linux"):
                    steps.append(("package", ["bash", str(d / "tools" / "package_linux.sh")]))
                    steps.append(("package-appimage", ["bash", str(d / "tools" / "package_appimage.sh")]))
            else:
                steps.append(("build", in_vs("cmake --build --preset release")))
                # --test ran nothing for Core of Light before (0.5.0-beta.7: "build ok", ctest by hand).
                if a.test:
                    steps.append(("test", in_vs("ctest --test-dir out/build/release --output-on-failure")))
                if a.recipe == "package-installer":
                    steps.append(("package", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                              str(d / "tools" / "package_installer.ps1")]))
        else:
            # A game's profile-guided build (skylanders-portal cmake/pgo.cmake): --pgo takes its
            # profile from SKYLANDERS_WORK\pgo\<Repo>.profdata (made by the scripted training runs);
            # without --pgo, or without that file, the release folder is set back to an ordinary
            # build, so an old profile never stays in its cache unnoticed.
            profile = sk.WORK / "pgo" / f"{repo}.profdata"
            use = a.pgo and profile.exists()
            value = profile.as_posix() if use else ""
            print(f"{repo}: {'profile-guided, ' + profile.name if use else 'no profile'}"
                  + (" (none made yet)" if a.pgo and not use else ""))
            if linux:
                recipe = "package-linux" if a.recipe in ("package-installer", "package-linux") else a.recipe
                steps.append(("configure", ["cmake", "--preset", preset, *compilers,
                                            f"-DSKYLANDERS_PGO_PROFILE={value}"]))
                steps.append((recipe, ["just", recipe]))
                if a.test:
                    steps.append(("test", ["just", "test-release"]))
            else:
                # The other builds' exes first, so the package recipe finds them in out\siblings.
                if a.recipe == "package-installer" and not build_siblings(repo, d, value, logs, preset):
                    failed.append(repo)
                    continue
                steps.append(("configure", in_vs(f"cmake --preset win-amd64-release -DSKYLANDERS_PGO_PROFILE={value}")))
                steps.append((a.recipe, in_vs(f"just {a.recipe}")))
                if a.test:
                    steps.append(("test", in_vs("just test-release")))
        build_dir = d / "out" / "build" / preset
        packages_tarballs = linux and any(name in TARBALL_STEPS for name, _ in steps)
        for name, command in steps:
            # Package into fresh files: an unchanged tarball from an earlier run must not be shipped.
            if packages_tarballs and name in TARBALL_STEPS:
                remove_stale_package_output(repo, d, host_arch())
            log = logs / f"{repo}_{name}.log"
            started = datetime.datetime.now()
            # A codegen run starts the SDK's rexglue, which needs its shared/runtime libraries in PATH.
            code = run_build(command, d, log, None if linux else build_dir, build_dir)
            took = (datetime.datetime.now() - started).total_seconds()
            print(f"{repo}: {name} {'ok' if code == 0 else 'FAILED'} in {took:.0f} s ({log})")
            if code:
                failed.append(repo)
                break
        else:
            if packages_tarballs:
                stamp_package_provenance(repo, d, arch=host_arch())
    if failed:
        raise SystemExit("failed: " + ", ".join(failed))


# --- check --------------------------------------------------------------------------------------

FORBIDDEN = re.compile(r"(^rom/(?!README\.md$).+|\.(xex|iso|dump|bin|igz|iga|bk2)$)", re.I)


MOJIBAKE = re.compile("[\u00c2-\u00f4][\u0080-\u00bf]+")
MOJIBAKE_EXT = (".cpp", ".h", ".inc", ".md", ".toml", ".example", ".iss", ".txt", ".py", ".ps1", ".sh", ".cmake", ".json")


GENERIC_ACCOUNT_NAMES = {"admin", "administrator", "builder", "guest", "root", "runner", "user"}


def user_name_patterns(user):
    """Require a path only for account names that commonly occur in prose."""
    name = re.escape(user)
    if user.casefold() in GENERIC_ACCOUNT_NAMES:
        return [rf"Users[\\/]{name}([\\/]|$)", rf"/home/{name}(/|$)"]
    return [rf"\b{name}\b"]


def undeclared_siblings(repo, cmake_text):
    """The other builds a game's CMakeLists.txt names (SIBLINGS "<exe>@<pin>", UPDATES "<exe>@<sha>@<sha>") that
    sk.SIBLINGS doesn't list, or that lack their address map in sk.SIBLING_ADDRESS_MAPS (a title update's build), as
    problem strings. Without the entry `release.py build` never makes that exe, and the installer's
    skipifsourcedoesntexist ships the setup without it (2026-12-15: the reviews of TT's and SC's title update branches
    found both missing). The game's own exe ends in "recompiled" and is left out."""
    problems = []
    for name in sorted(set(re.findall(r'"(\w+recompiled_\w+)@', cmake_text))):
        if name not in sk.SIBLINGS.get(repo, []):
            problems.append(f"CMakeLists.txt names the build {name}, but maintainer/skylanders.py SIBLINGS doesn't: "
                            "release.py would not build it and the setup would ship without it")
        elif name.endswith("_update") and name not in sk.SIBLING_ADDRESS_MAPS:
            problems.append(f"{name} is a title update's build without its map in "
                            "maintainer/skylanders.py SIBLING_ADDRESS_MAPS")
    return problems


def check_repo(repo, history=False):
    """The problems that stop a release of `repo`, as a list of strings."""
    d = sk.repo_dir(repo)
    user = os.environ.get("USERNAME") or os.environ.get("USER") or ""
    problems = []
    if not is_clean(repo):
        problems.append("uncommitted changes")
    tracked = sk.git(repo, "ls-files").splitlines()
    bad = [p for p in tracked if FORBIDDEN.search(p)]
    if bad:
        problems.append("game data or figure files tracked: " + ", ".join(bad[:5]))
    if user:
        # Vendored source credits may contain a maintainer's name.
        patterns = user_name_patterns(user)
        hits = []
        for pattern in patterns:
            hits += sk.git(repo, "grep", "-I", "-i", "-l", "-E", "-e", pattern, "--", ".",
                            ":!thirdparty", check=False).splitlines()
        if hits:
            problems.append("the maintainer account name in tracked files: " + ", ".join(sorted(set(hits))[:5]))
        if history:
            commits = []
            for pattern in patterns:
                commits += sk.git(repo, "log", "--all", "--format=%h", "-i", "-G", pattern, "--", ".",
                                  ":!thirdparty", check=False).split()
            if commits:
                problems.append("the maintainer account name in the history: commits " + str(commits[:5]))
    # Double-encoded UTF-8 ("\u00c3\u00bc" for "\u00fc", tools/find_mojibake.py): a German help text went out
    # that way in Core of Light 0.3.0-beta.3.
    garbled = []
    for path in tracked:
        if path.startswith("thirdparty/") or not path.endswith(MOJIBAKE_EXT):
            continue
        try:
            text = (d / path).read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError):
            continue
        for m in MOJIBAKE.finditer(text):
            try:
                m.group(0).encode("latin-1").decode("utf-8")
            except (UnicodeEncodeError, UnicodeDecodeError):
                continue
            garbled.append(path)
            break
    if garbled:
        problems.append("double-encoded UTF-8 (tools/find_mojibake.py --fix): " + ", ".join(garbled[:5]))
    emails = set(sk.git(repo, "log", "--all", "--format=%ae%n%ce").split())
    private = [e for e in emails if not e.endswith("users.noreply.github.com") and e != "noreply@github.com"]
    if private:
        problems.append(f"commits with a non-noreply e-mail: {sorted(private)}")
    # The launcher's "What's new" (src/whats_new.h) is rewritten for each release; 0.6.0-beta.1 first shipped with the
    # last release's lines (2026-11-29). Unchanged since the newest version tag: the old text would show as new.
    # The tag of the checkout's own version doesn't count: `publish --add` (the Linux files after the Windows ones)
    # checks a release whose tag is already there (0.6.0-beta.6's Linux upload was refused, 2026-12-06).
    stale = stale_whats_new(repo, f"v{sk.read_version(repo)}")
    if stale:
        problems.append(f"src/whats_new.h is unchanged since {stale}: rewrite it for this release")
    cmake = d / "CMakeLists.txt"
    if cmake.exists():
        problems += undeclared_siblings(repo, cmake.read_text(encoding="utf-8", errors="replace"))
    scan_roots = [d / "installer" / "staging"]
    scan_roots += [p for p in (d / "dist").glob("*-linux-*-release") if p.is_dir()]
    # The other builds' exes (sk.SIBLINGS) in every package: the game names them in its disc check.
    for name in sk.SIBLINGS.get(repo, []):
        for root, exe in ((d / "installer" / "staging", f"{name}.exe"),
                          *((p, name) for p in (d / "dist").glob("*-linux-*-release") if p.is_dir())):
            if root.exists() and not (root / exe).exists():
                problems.append(f"{root.name} lacks {exe} (the game's other build, release.py build makes it)")
    # The other builds' checkouts must not carry the developer kit either.
    for name in sk.SIBLINGS.get(repo, []):
        cache = sk.WORK / "siblings" / name / "out" / "build" / "win-amd64-release" / "CMakeCache.txt"
        if cache.exists() and re.search(r"^SKYLANDERS_DEVKIT_DIR:\w+=\S", cache.read_text(errors="replace"), re.M):
            problems.append(f"the {name} build has SKYLANDERS_DEVKIT_DIR set (private code would ship)")
    if user:
        needles = [f"Users\\{user}", f"Users/{user}", f"/home/{user}"]
        for root in scan_roots:
            if not root.exists():
                continue
            for f in root.rglob("*"):
                if not f.is_file():
                    continue
                is_win_bin = f.suffix.lower() in (".exe", ".dll")
                is_elf = False
                if not is_win_bin:
                    try:
                        with open(f, "rb") as fh:
                            is_elf = fh.read(4) == b"\x7fELF"
                    except OSError:
                        is_elf = False
                if not is_win_bin and not is_elf:
                    continue
                data = f.read_bytes().lower()
                for n in needles:
                    if n.lower().encode("ascii") in data or n.lower().encode("utf-16-le") in data:
                        problems.append(f"{f.name} holds a build machine path ({n})")
                        break
                # The developer kit's log lines all start like this (SkylandersDevKit).
                if b"dev kit: " in data:
                    problems.append(f"{f.name} holds the developer kit")
    # The private repositories (the developer kit, GiantsDecomp) must never be built into a
    # release: their CMake variables stay empty in the release build folder.
    for preset in ("win-amd64-release", "linux-amd64-release", "linux-arm64-release"):
        cache = d / "out" / "build" / preset / "CMakeCache.txt"
        if cache.exists():
            for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
                name, _, value = line.partition("=")
                if name.split(":")[0] in ("SKYLANDERS_DEVKIT_DIR", "GIANTS_DECOMP_DIR") and value.strip():
                    problems.append(f"the {preset} build has {name.split(':')[0]} set (private code would ship)")
    return problems


def cmd_check(a):
    bad = 0
    for repo in pick_repos(a.repos):
        problems = check_repo(repo, a.history)
        bad += bool(problems)
        print(f"{repo}: " + ("ok" if not problems else "; ".join(problems)))
    if bad:
        raise SystemExit(1)


# --- publish ------------------------------------------------------------------------------------

ARCH_LABEL = {"amd64": "x86-64", "arm64": "ARM64"}
LINUX_ARCH_ORDER = ("amd64", "arm64")


def _linux_arches(assets):
    return [a for a in LINUX_ARCH_ORDER if a in assets.arches]


def _file_arches(assets, name_for):
    found = {p.name for p in assets.files}
    return [a for a in LINUX_ARCH_ORDER if name_for(a) in found]


def _hub_linux_install(version, assets, standalone=True):
    tar_arches = _file_arches(assets, lambda a: f"CoreOfLight-linux-{a}.tar.gz")
    img_arches = _file_arches(assets, lambda a: f"CoreOfLight-{version}-{sk.APPIMAGE_ARCH[a]}.AppImage")
    if not tar_arches and not img_arches:
        return ""
    lead = "**Install:** " if standalone else "**On Linux:** "
    parts = []
    if tar_arches:
        if len(tar_arches) == 1:
            a = tar_arches[0]
            source = f"download `CoreOfLight-linux-{a}.tar.gz` ({ARCH_LABEL[a]}) and unpack it"
        else:
            source = ("download `CoreOfLight-linux-amd64.tar.gz` (x86-64) or "
                      "`CoreOfLight-linux-arm64.tar.gz` (ARM64) and unpack it")
        parts.append(f"{lead}{source} (the SDL3 it needs, which Ubuntu 24.04 doesn't package, is inside)")
    if img_arches:
        if len(img_arches) == 1:
            a = img_arches[0]
            images = f"`chmod +x CoreOfLight-{version}-{sk.APPIMAGE_ARCH[a]}.AppImage`"
        else:
            images = (f"`chmod +x CoreOfLight-{version}-x86_64.AppImage` or "
                      f"`chmod +x CoreOfLight-{version}-aarch64.AppImage`")
        parts.append(("take the AppImage: " if tar_arches else lead) + images)
    text = "".join([parts[0], *([", or " + p for p in parts[1:]])]) + ", and run it."
    if tar_arches and img_arches:
        text += (" The tarball updates itself; an AppImage doesn't, so download the new file for a "
                 "newer version.")
    elif img_arches:
        text += " An AppImage doesn't update itself, so download the new file for a newer version."
    return text + "\n"


def _hub_tail(platforms):
    if platforms == {"linux"}:
        download = "tarball"
    elif platforms == {"windows"}:
        download = "setup"
    else:
        download = "package"
    return (
        "On first start it asks for your own Xbox 360 discs as ISO files and installs the games for them, "
        f"downloading each game's {download} from its repository. Nothing of the games comes with this project.")


def _game_linux_install(repo, assets, standalone=True):
    arches = _linux_arches(assets)
    if len(arches) == 1:
        a = arches[0]
        files = f"`{repo}-linux-{a}.tar.gz` ({ARCH_LABEL[a]})"
    else:
        files = f"`{repo}-linux-amd64.tar.gz` (x86-64) or `{repo}-linux-arm64.tar.gz` (ARM64)"
    lead = "**On its own:** " if standalone else "**On Linux:** "
    return (
        f"{lead}download {files}, unpack it, and run "
        "`./linux-setup.sh <your ISO>` (an ISO file or an extracted disc folder). It copies the disc into `rom/` "
        "next to the game and writes the settings file. The README says which disc version it needs.\n")


def footer(repo, version, assets):
    platforms = set(assets.platforms)
    if repo == sk.HUB:
        blocks = []
        if "windows" in platforms:
            lead = "**Install:** " if platforms == {"windows"} else "**On Windows:** "
            blocks.append(
                f"{lead}either download `CoreOfLightSetup-{version}.exe` and run it (no admin rights "
                "needed), or take the ZIP above. Neither is signed, so Windows may show \"Windows protected your "
                "PC\": click \"More info\" > \"Run anyway\".\n")
        if "linux" in platforms:
            block = _hub_linux_install(version, assets, standalone=platforms == {"linux"})
            if block.strip():
                blocks.append(block)
        blocks.append(_hub_tail(platforms))
        if "linux" in platforms and any(str(p).endswith(".AppImage") for p in assets.files):
            blocks.append("If FUSE is unavailable, run the AppImage with `--appimage-extract-and-run`.\n")
        blocks += [
            "This is a beta: expect bugs. Please report them with Launcher settings (LB / Q) > \"Report a problem\" "
            f"and a [new issue](https://github.com/{GH}/{repo}/issues/new/choose) (attach the text file it makes).\n",
            "Not affiliated with Activision, Toys for Bob or Vicarious Visions. Skylanders is a trademark of its owners.\n",
        ]
        return "\n\n".join(b.strip() for b in blocks)
    g = sk.game(repo)
    blocks = [
        f"**The easy way:** install [Core of Light](https://github.com/{GH}/{sk.HUB}/releases), the launcher. It "
        "sets this game up from your disc and keeps it up to date by itself."]
    if "windows" in platforms:
        lead = "**On its own:** " if platforms == {"windows"} else "**On Windows:** "
        blocks.append(
            f"{lead}run `{repo}Setup-{version}.exe` and point it at your own Xbox 360 disc (an ISO file "
            "or an extracted folder). It's not signed, so Windows may show \"Windows protected your PC\": "
            "\"More info\" > \"Run anyway\". The README says which disc version it needs.")
    if "linux" in platforms:
        blocks.append(_game_linux_install(repo, assets, standalone=platforms == {"linux"}).strip())
    blocks += [
        "The game's data (graphics, sound, levels, movies) doesn't come with it: the setup takes it from your own "
        "disc.",
        f"Problems: F4 > Game > \"Report a problem\" in the game, then a [new issue](https://github.com/{GH}/{repo}"
        "/issues/new/choose).",
        f"Not affiliated with Activision or {g.maker}. Skylanders is a trademark of its owners.",
    ]
    return "\n\n".join(blocks)


def note_bullets(text):
    """Each '- ' bullet as (its first words, the set of its words of three letters or more, lower case)."""
    bullets = []
    for line in text.splitlines():
        if re.match(r"\s*-\s+\S", line):
            words = re.findall(r"[a-z0-9']{3,}", line.lower())
            bullets.append((" ".join(words[:4]), set(words)))
    return bullets


def same_news(a, b):
    """Two bullets telling the same thing: most of their words shared (an old and a new wording of one change).
    Bullets that only share a heading ("Extras page:", "Linux:") share few words: the 139 notes files up to next45
    reach at most 0.26 between different bullets; the stale copy that prompted this was at 0.38."""
    if len(a) < 8 or len(b) < 8:
        return False
    return len(a & b) / len(a | b) >= 0.33


def notes_for(repo, version, folder, assets):
    # Two near misses on 2026-12-08: a '-draft' folder next to the final one (the final lacked a line), and an old
    # common.md left in a folder whose <repo>.md had the same bullet newer (it would have gone out twice).
    if folder.name.endswith("-draft"):
        raise SystemExit(f"{repo}: {folder} is a draft folder; publish from the final one")
    head = (f"Core of Light, the launcher for the six recompiled Skylanders games. {version}"
            if repo == sk.HUB else f"{sk.game(repo).title}, {version}")
    head += " (test version)." if "-beta" in version else "."
    parts = [head]
    seen = []  # (file, first words, words) of the bullets so far
    for name in (f"{repo}.md", "common.md"):
        p = folder / name
        if p.exists():
            text = p.read_text(encoding="utf-8").strip()
            # 2026-12-23: a copy of a finished release text went out with the head and the install part twice.
            if head.split(". ")[0] in text or "**Install:**" in text or "Not affiliated with Activision" in text:
                raise SystemExit(f"{repo}: {p} is a finished release text; it needs only the points, the head and the "
                                 "install part are added here")
            for start, words in note_bullets(text):
                for other_name, other_start, other_words in seen:
                    if other_name != name and same_news(words, other_words):
                        raise SystemExit(f"{repo}: '{start} ...' in {name} tells the same as '{other_start} ...' in "
                                         f"{other_name} ({folder}): an old copy left in the folder?")
                seen.append((name, start, words))
            parts.append(text)
    if len(parts) == 1:
        raise SystemExit(f"{repo}: neither {repo}.md nor common.md in {folder}")
    parts.append(footer(repo, version, assets).strip())
    return "\n\n".join(parts) + "\n"


def released_asset_names(repo, version):
    """(True, names) when v<version> is released (its asset file names), else (False, set())."""
    code, out = gh("release", "view", f"v{version}", "-R", f"{GH}/{repo}", "--json", "assets",
                   "--jq", ".assets[].name")
    return (code == 0, set(out.splitlines()) if code == 0 else set())


def assets_with_released(names, assets):
    """The Assets a release holds once `assets` are added to the files already on it (`names`), for its notes:
    the platforms and Linux architectures read from the file names."""
    image_arch = {v: k for k, v in sk.APPIMAGE_ARCH.items()}
    platforms, arches = set(assets.platforms), set(assets.arches)
    names = {n for n in names if "-test-" not in n}  # the testers' files say nothing about what everybody gets
    for n in names:
        if n.endswith(".exe") or n.endswith(".zip"):
            platforms.add("windows")
        for arch in LINUX_ARCH_ORDER:
            if n.endswith(f"-linux-{arch}.tar.gz"):
                platforms.add("linux")
                arches.add(arch)
        if n.endswith(".AppImage"):
            arch = image_arch.get(n[:-len(".AppImage")].rsplit("-", 1)[-1])
            if arch:
                platforms.add("linux")
                arches.add(arch)
    new_names = {p.name for p in assets.files}
    files = [pathlib.Path(n) for n in sorted(names) if n not in new_names] + list(assets.files)
    return sk.Assets(files, platforms, arches)


TEST_MARK = "> **Test version:** "
TEST_TEXT = ("for the testers, about a day before everybody else gets it. Core of Light only finds it with *Test versions* "
             "switched on in its settings.")


def test_name(name, version):
    """The name a file has in the testers' round: <name>-test-<version>, which a launcher without the switch "Test versions" passes
    over (src/updates.h AssetIsWanted). None for a file only players download by hand (an AppImage)."""
    if name.endswith(".AppImage"):
        return None
    if f"-{version}" in name:
        return name.replace(f"-{version}", f"-test-{version}", 1)
    if "-linux-" in name:
        return name.replace("-linux-", f"-test-{version}-linux-", 1)
    raise SystemExit(f"{name}: no version in the name, no launcher would find it as a test file")


def test_files(repo, version, files):
    """Copies of the files under their test names."""
    folder = sk.WORK / "release" / f"test_{repo}_{version}"
    folder.mkdir(parents=True, exist_ok=True)
    copies = []
    for f in files:
        name = test_name(f.name, version)
        if name:
            shutil.copyfile(f, folder / name)
            copies.append(folder / name)
    return copies


RELEASE_GAP_HOURS = 20  # RULES.md: one release a day per game (the owner, 2026-12-22); 20 h so the next day may start earlier


def last_release_age_hours(repo):
    """Hours since the repo's newest GitHub release was published, or None without one (or when gh fails)."""
    code, out = gh("release", "list", "-R", f"{GH}/{repo}", "--limit", "1", "--json", "publishedAt",
                   "--jq", ".[0].publishedAt")
    stamp = out.strip() if code == 0 else ""
    if not stamp or stamp == "null":
        return None
    when = datetime.datetime.strptime(stamp, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc)
    return (datetime.datetime.now(datetime.timezone.utc) - when).total_seconds() / 3600


def cmd_publish(a):
    folder = pathlib.Path(a.notes).resolve()
    platforms = getattr(a, "platforms", None)
    add = getattr(a, "add", False)
    test = getattr(a, "test", False)
    if test and add:
        raise SystemExit("--test is the testers' round; --add afterwards gives it to everybody")
    plan = []
    for repo in pick_repos(a.repos):
        version = sk.read_version(repo)
        if not version or not sk.VERSION_RE.match(version):
            raise SystemExit(f"{repo}: version {version!r} isn't a release version")
        problems = check_repo(repo)
        if problems:
            raise SystemExit(f"{repo}: " + "; ".join(problems))
        sk.git(repo, "fetch", "-q", "origin")
        if sk.git(repo, "rev-parse", "HEAD") != sk.git(repo, "rev-parse", "@{u}"):
            raise SystemExit(f"{repo}: HEAD isn't what origin has; push first")
        released, names = released_asset_names(repo, version)
        if released and not add:
            raise SystemExit(f"{repo}: v{version} is already released (--add uploads the assets it lacks)")
        if add and not released:
            raise SystemExit(f"{repo}: v{version} isn't released; --add only adds to a release")
        if not add and not getattr(a, "early", None):
            # Checked before anything goes up, so a refused repo stops the whole publish (2026-12-05: next38 went out
            # 11 h 40 min after Imaginators' previous release, nothing looked).
            age = last_release_age_hours(repo)
            if age is not None and age < RELEASE_GAP_HOURS:
                left = RELEASE_GAP_HOURS - age
                raise SystemExit(f"{repo}: its last release is {age:.1f} h old, at most one every {RELEASE_GAP_HOURS} h "
                                 f"(RULES.md): wait {int(left)} h {int(left % 1 * 60) + 1} min, or --early \"<why>\" "
                                 "for a crash fix or a broken setup")
        assets = sk.release_assets(repo, version, platforms)
        if add:
            # Nothing new (they went up by hand before --add existed): only the notes are rewritten.
            new = [p for p in assets.files if p.name not in names]
            # The notes for everything on the release afterwards: a Windows release with the Linux tarball added
            # by hand kept notes without the Linux install line (2026-12-04 self-check, five times).
            whole = assets_with_released(names, sk.Assets(new, assets.platforms, assets.arches))
            plan.append((repo, version, sk.Assets(new, assets.platforms, assets.arches),
                         notes_for(repo, version, folder, whole)))
        elif test:
            copies = test_files(repo, version, assets.files)
            # Without the footer: its install lines name the files everybody gets.
            text = notes_for(repo, version, folder, assets).replace(footer(repo, version, assets).strip(), "").rstrip()
            plan.append((repo, version, sk.Assets(copies, assets.platforms, assets.arches), f"{TEST_MARK}{TEST_TEXT}\n\n{text}\n"))
        else:
            plan.append((repo, version, assets, notes_for(repo, version, folder, assets)))
    for repo, version, assets, notes in plan:
        notes_file = sk.WORK / "release" / f"notes_{repo}_{version}.md"
        notes_file.parent.mkdir(parents=True, exist_ok=True)
        notes_file.write_text(notes, encoding="utf-8")
        if add:
            cmds = [["gh", "release", "edit", f"v{version}", "-R", f"{GH}/{repo}", "-F", str(notes_file)]]
            if assets.files:
                cmds.insert(0, ["gh", "release", "upload", f"v{version}", *map(str, assets.files), "-R", f"{GH}/{repo}"])
        else:
            cmd = ["gh", "release", "create", f"v{version}", *map(str, assets.files), "-R", f"{GH}/{repo}",
                   "--title", sk.release_title(repo, version), "-F", str(notes_file), "--target", "main"]
            if "-beta" in version:
                cmd.append("--prerelease")
            cmds = [cmd]
        if a.dry_run:
            shown = "\n  ".join(" ".join(c) for c in cmds)
            print(f"--- {repo} {version}: would run\n  {shown}\n{notes}")
            continue
        code = 0
        for cmd in cmds:
            code = run(cmd)
            if code:
                break
        done = ("assets added, notes updated" if assets.files else "notes updated") if add else "released"
        print(f"{repo}: v{version} {done if code == 0 else 'FAILED'}")
        if code:
            raise SystemExit(1)


YANK_MARK = "> **Withdrawn:** "


def yanked_notes(body, why):
    """The release's notes with the reason on top; with why None, as they were before."""
    lines = body.replace("\r\n", "\n")
    if lines.startswith(YANK_MARK):
        lines = lines.split("\n", 2)[2] if lines.count("\n") >= 2 else ""
    return lines if why is None else f"{YANK_MARK}{why}\n\n{lines}"


def cmd_yank(a):
    """A bad release: its files come down (the launcher then offers new players the release before), the page stays and says why.
    The files are kept in SKYLANDERS_WORK/yanked first, so --undo can put them back."""
    repos = pick_repos(a.repos) if a.repos else []
    if len(repos) != 1:
        raise SystemExit("yank takes exactly one repository (--repos <Repo>)")
    repo, tag = repos[0], f"v{a.version}"
    if not sk.VERSION_RE.match(a.version):
        raise SystemExit(f"{a.version!r} isn't a release version")
    if not a.undo and not (a.why or "").strip():
        raise SystemExit("say why (--why): the text stands on the release page, for players")
    code, out = gh("release", "view", tag, "-R", f"{GH}/{repo}", "--json", "body,assets")
    if code:
        raise SystemExit(f"{repo}: no release {tag}")
    info = json.loads(out)
    online = {x["name"]: x["size"] for x in info["assets"]}
    keep = sk.WORK / "yanked" / f"{repo}-{a.version}"
    if a.undo:
        files = sorted(p for p in keep.glob("*") if p.is_file() and p.name not in online) if keep.is_dir() else []
        if not files and not online:
            raise SystemExit(f"{repo}: nothing kept in {keep}")
        print(f"{repo} {tag}: back up go {', '.join(p.name for p in files) or 'no files'}; the notes as before")
    else:
        if not online:
            raise SystemExit(f"{repo}: {tag} has no files any more")
        print(f"{repo} {tag}: down come {', '.join(sorted(online))} (kept in {keep}); on the page: {a.why}")
    if a.dry_run:
        return
    if not a.undo:
        keep.mkdir(parents=True, exist_ok=True)
        if run(["gh", "release", "download", tag, "-R", f"{GH}/{repo}", "-D", str(keep), "--clobber"]):
            raise SystemExit(f"{repo}: the files couldn't be fetched; nothing changed")
        wrong = [n for n, size in online.items() if not (keep / n).is_file() or (keep / n).stat().st_size != size]
        if wrong:
            raise SystemExit(f"{repo}: not kept whole: {', '.join(wrong)}; nothing changed")
    notes_dir = sk.WORK / "release"
    notes_dir.mkdir(parents=True, exist_ok=True)
    notes_file = notes_dir / f"yank_{repo}_{a.version}.md"
    notes_file.write_text(yanked_notes(info["body"], None if a.undo else a.why.strip()), encoding="utf-8")
    # The page first: nobody finds files missing without a word.
    if run(["gh", "release", "edit", tag, "-R", f"{GH}/{repo}", "-F", str(notes_file)]):
        raise SystemExit(f"{repo}: the page couldn't be changed; the files are untouched")
    if a.undo:
        if files and run(["gh", "release", "upload", tag, *map(str, files), "-R", f"{GH}/{repo}"]):
            raise SystemExit(f"{repo}: upload FAILED")
        print(f"{repo}: {tag} is back")
        return
    for name in sorted(online):
        if run(["gh", "release", "delete-asset", tag, name, "-R", f"{GH}/{repo}", "--yes"]):
            raise SystemExit(f"{repo}: {name} is still there")
    print(f"{repo}: {tag} withdrawn. Who has it already stays on it: release the last good code again under the next "
          f"number (README, Going back)")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("status", help="versions, releases, submodule pins and git state")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("bump", help="move the shared submodules to a commit, commit (and push)")
    s.add_argument("--sdk")
    s.add_argument("--lib")
    s.add_argument("-m", "--message", required=True, help="commit message file")
    s.add_argument("--status", help="a STATUS line for the change")
    s.add_argument("--status-title", help="the STATUS entry's title (default: shared libraries)")
    s.add_argument("--push", action="store_true")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("version", help="set the release version, commit (and push)")
    s.add_argument("version")
    s.add_argument("--status", help="what came since the last release, for the STATUS entry")
    s.add_argument("-m", "--message", help="commit message file (default: the version)")
    s.add_argument("--push", action="store_true")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("build", help="build release binaries/packages, logs in SKYLANDERS_WORK")
    s.add_argument("--recipe", default="build-release",
                   choices=["build-release", "package-installer", "package-linux"])
    s.add_argument("--test", action="store_true", help="also run the tests (the games' test-release, Core of Light's ctest)")
    s.add_argument("--pgo", action="store_true",
                   help="profile-guided: each game with its profile from SKYLANDERS_WORK\\pgo\\<Repo>.profdata")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("check", help="what would stop a release: game data, user names, build paths")
    s.add_argument("--history", action="store_true", help="also search every commit for the user name")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("publish", help="GitHub releases with the built setups")
    s.add_argument("--notes", required=True, help="folder with <Repo>.md and/or common.md")
    s.add_argument("--platforms", nargs="+", metavar="OS",
                   help="assets to publish: windows, linux, or all (default: this machine's); "
                        "the notes describe only what is really there")
    s.add_argument("--test", action="store_true",
                   help="the testers' round: the files go up as <name>-test-<version>, which only a launcher with "
                        "Test versions on takes; --add a day later gives the same release to everybody")
    s.add_argument("--add", action="store_true",
                   help="the release exists: upload the assets it lacks (e.g. --platforms linux after the "
                        "Windows release) and rewrite its notes for everything on it")
    s.add_argument("--early", metavar="WHY",
                   help="publish although a repo's last release is under 20 hours old (a crash fix, a broken setup)")
    s.add_argument("--dry-run", action="store_true")
    s.add_argument("--repos", nargs="*")
    s = sub.add_parser("yank", help="withdraw a bad release: its files down (kept here), the reason on its page")
    s.add_argument("version")
    s.add_argument("--repos", nargs="*", required=True, help="exactly one")
    s.add_argument("--why", help="for the players, on the release page")
    s.add_argument("--undo", action="store_true", help="the files back up, the notes as before")
    s.add_argument("--dry-run", action="store_true")
    a = p.parse_args()
    {"status": cmd_status, "bump": cmd_bump, "version": cmd_version, "build": cmd_build,
     "check": cmd_check, "publish": cmd_publish, "yank": cmd_yank}[a.cmd](a)


if __name__ == "__main__":
    main()
