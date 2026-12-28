#!/usr/bin/env python3
"""Unit checks for the release tool's asset discovery, provenance, notes and helpers.

    python3 -m unittest maintainer/test/test_release.py -v

Synthetic files only: nothing is built, published or read from a real checkout.
"""
import importlib.util
import os
import pathlib
import sys
import tempfile
import types
import unittest
from unittest import mock

HERE = pathlib.Path(__file__).resolve().parent
MAINT = HERE.parent
sys.path.insert(0, str(MAINT))

import release  # noqa: E402
import skylanders as sk  # noqa: E402


def touch(path, mtime=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"x")
    if mtime is not None:
        os.utime(path, (mtime, mtime))


def packaged(path, version):
    """An unversioned tarball with the sidecar the packaging step writes."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"archive " + path.name.encode())
    sk.write_provenance(path, version)
    return path


class AssetDiscovery(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_linux_game_assets(self):
        packaged(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz", "1.0.0")
        assets = sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)
        self.assertEqual(assets.platforms, {"linux"})
        self.assertEqual(assets.arches, {"amd64"})
        self.assertEqual([p.name for p in assets], ["SSARecomp-linux-amd64.tar.gz"])

    def test_tarball_without_sidecar_is_rejected(self):
        touch(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz")
        with self.assertRaises(SystemExit):
            sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)

    def test_tarball_from_another_version_is_rejected(self):
        packaged(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz", "0.9.0")
        with self.assertRaises(SystemExit):
            sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)

    def test_changed_tarball_is_rejected(self):
        tarball = packaged(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz", "1.0.0")
        with open(tarball, "ab") as f:
            f.write(b"changed after packaging")
        with self.assertRaises(SystemExit):
            sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)

    def test_mtime_does_not_matter_with_a_sidecar(self):
        tarball = packaged(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz", "1.0.0")
        os.utime(tarball, (1000, 1000))  # older than any version file
        assets = sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)
        self.assertEqual(assets.arches, {"amd64"})

    def test_empty_set_is_rejected(self):
        with self.assertRaises(SystemExit):
            sk.release_assets("SSARecomp", "1.0.0", ["linux"], root=self.root)

    def test_mixed_os_keeps_only_present_architectures(self):
        out = self.root / "installer" / "Output"
        for name in ("CoreOfLightSetup-1.0.0.exe", "CoreOfLightPortable-1.0.0.zip"):
            touch(out / name)
        packaged(out / "CoreOfLight-linux-amd64.tar.gz", "1.0.0")
        touch(out / "CoreOfLight-1.0.0-x86_64.AppImage")
        assets = sk.release_assets(sk.HUB, "1.0.0", ["windows", "linux"], root=self.root)
        self.assertEqual(assets.platforms, {"windows", "linux"})
        self.assertEqual(assets.arches, {"amd64"})
        notes = release.footer(sk.HUB, "1.0.0", assets)
        self.assertIn("CoreOfLightSetup-1.0.0.exe", notes)
        self.assertIn("CoreOfLight-linux-amd64.tar.gz", notes)
        self.assertNotIn("CoreOfLight-linux-arm64.tar.gz", notes)

    def test_partial_linux_architecture_is_described_honestly(self):
        out = self.root / "installer" / "Output"
        packaged(out / "CoreOfLight-linux-amd64.tar.gz", "1.0.0")  # AppImage not built
        assets = sk.release_assets(sk.HUB, "1.0.0", ["linux"], root=self.root)
        self.assertEqual(assets.arches, {"amd64"})
        notes = release.footer(sk.HUB, "1.0.0", assets)
        self.assertIn("CoreOfLight-linux-amd64.tar.gz", notes)
        self.assertNotIn("AppImage", notes)

    def test_versioned_appimage_needs_no_sidecar(self):
        touch(self.root / "installer" / "Output" / "CoreOfLight-1.0.0-x86_64.AppImage")
        assets = sk.release_assets(sk.HUB, "1.0.0", ["linux"], root=self.root)
        self.assertEqual(assets.arches, {"amd64"})

    def test_unknown_platform_is_rejected(self):
        with self.assertRaises(SystemExit):
            sk.platform_list(["beos"])


class Provenance(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_roundtrip_records_version_and_digest(self):
        archive = packaged(self.root / "SSARecomp-linux-amd64.tar.gz", "1.0.0")
        self.assertEqual(sk.read_provenance(archive),
                         ("1.0.0", sk.sha256_file(archive)))
        self.assertIsNone(sk.provenance_problem(archive, "1.0.0"))

    def test_missing_sidecar_has_no_provenance(self):
        archive = self.root / "SSARecomp-linux-amd64.tar.gz"
        touch(archive)
        self.assertIsNone(sk.read_provenance(archive))
        self.assertIsNotNone(sk.provenance_problem(archive, "1.0.0"))

    def test_problem_names_the_other_version_and_a_changed_digest(self):
        archive = packaged(self.root / "SSARecomp-linux-amd64.tar.gz", "0.9.0")
        self.assertIn("0.9.0", sk.provenance_problem(archive, "1.0.0"))
        archive.write_bytes(b"not the packaged bytes")
        self.assertIn("digest", sk.provenance_problem(archive, "0.9.0"))


class BuildProvenance(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_stamps_the_freshly_built_tarball(self):
        archive = self.root / "dist" / "SSARecomp-linux-amd64.tar.gz"
        archive.parent.mkdir(parents=True)
        archive.write_bytes(b"the newly packaged archive")
        stamped = release.stamp_package_provenance("SSARecomp", self.root, "1.0.0", arch="amd64")
        self.assertEqual(stamped, ["SSARecomp-linux-amd64.tar.gz"])
        self.assertEqual(sk.read_provenance(archive), ("1.0.0", sk.sha256_file(archive)))

    def test_removes_only_this_architectures_output(self):
        amd = packaged(self.root / "dist" / "SSARecomp-linux-amd64.tar.gz", "0.9.0")
        arm = packaged(self.root / "dist" / "SSARecomp-linux-arm64.tar.gz", "0.9.0")
        release.remove_stale_package_output("SSARecomp", self.root, "amd64")
        self.assertFalse(amd.exists())
        self.assertFalse(sk.provenance_path(amd).exists())
        self.assertTrue(arm.exists())
        self.assertTrue(sk.provenance_path(arm).exists())

    def test_does_not_stamp_another_architecture(self):
        arm = packaged(self.root / "dist" / "SSARecomp-linux-arm64.tar.gz", "0.9.0")
        stamped = release.stamp_package_provenance("SSARecomp", self.root, "1.0.0", arch="amd64")
        self.assertEqual(stamped, [])
        self.assertEqual(sk.read_provenance(arm)[0], "0.9.0")

    def test_no_tarball_means_nothing_to_stamp(self):
        self.assertEqual(release.stamp_package_provenance("SSARecomp", self.root, "1.0.0", arch="amd64"), [])


class Notes(unittest.TestCase):
    def test_windows_only_footer_names_the_setup(self):
        assets = sk.Assets([pathlib.Path("CoreOfLightSetup-1.0.0.exe")], {"windows"}, set())
        notes = release.footer(sk.HUB, "1.0.0", assets)
        self.assertIn("CoreOfLightSetup-1.0.0.exe", notes)
        self.assertNotIn("CoreOfLight-linux", notes)

    def test_game_footer_lists_only_built_architectures(self):
        assets = sk.Assets([pathlib.Path("SSARecomp-linux-amd64.tar.gz")], {"linux"}, {"amd64"})
        notes = release.footer("SSARecomp", "1.0.0", assets)
        self.assertIn("SSARecomp-linux-amd64.tar.gz", notes)
        self.assertNotIn("SSARecomp-linux-arm64.tar.gz", notes)

    def test_testers_round_names(self):
        name = release.test_name
        self.assertEqual(name("GiantsRecompSetup-0.12.0-beta.3.exe", "0.12.0-beta.3"), "GiantsRecompSetup-test-0.12.0-beta.3.exe")
        self.assertEqual(name("GiantsRecomp-linux-amd64.tar.gz", "0.12.0-beta.3"), "GiantsRecomp-test-0.12.0-beta.3-linux-amd64.tar.gz")
        self.assertIsNone(name("CoreOfLight-1.0.0-x86_64.AppImage", "1.0.0"))
        with self.assertRaises(SystemExit):
            name("readme.txt", "1.0.0")
        # A Linux file for the testers alone doesn't put Linux into the notes everybody reads.
        whole = release.assets_with_released({"SSARecomp-test-1.0.0-linux-amd64.tar.gz"}, release.sk.Assets([], set(), set()))
        self.assertEqual((set(whole.platforms), set(whole.arches), list(whole.files)), (set(), set(), []))

    def test_add_describes_the_released_files_and_the_new_ones(self):
        # publish --add: a Windows release gets the Linux tarball; the notes name both.
        new = sk.Assets([pathlib.Path("SSARecomp-linux-amd64.tar.gz")], {"linux"}, {"amd64"})
        whole = release.assets_with_released({"SSARecompSetup-1.0.0.exe"}, new)
        self.assertEqual(whole.platforms, {"windows", "linux"})
        self.assertEqual(whole.arches, {"amd64"})
        notes = release.footer("SSARecomp", "1.0.0", whole)
        self.assertIn("SSARecompSetup-1.0.0.exe", notes)
        self.assertIn("SSARecomp-linux-amd64.tar.gz", notes)

    def test_add_reads_architectures_from_released_names(self):
        # An arm64 tarball and an AppImage already on the release count for the notes' architecture list.
        new = sk.Assets([], {"linux"}, set())
        whole = release.assets_with_released(
            {"CoreOfLight-linux-arm64.tar.gz", "CoreOfLight-1.0.0-x86_64.AppImage"}, new)
        self.assertEqual(whole.arches, {"arm64", "amd64"})
        self.assertEqual(whole.platforms, {"linux"})


class LeakPatterns(unittest.TestCase):
    def test_paths_match_but_prose_does_not(self):
        import re
        patterns = release.user_name_patterns("root")
        for text in ("/home/root/project", r"C:\Users\root\project", "Users/root/x"):
            self.assertTrue(any(re.search(p, text) for p in patterns), text)
        self.assertFalse(any(re.search(p, "the root directory") for p in patterns))

    def test_personal_name_matches_whole_words_in_prose(self):
        import re
        pattern, = release.user_name_patterns("FrostFixture")
        self.assertIsNotNone(re.search(pattern, "A note by frostfixture.", re.I))
        self.assertIsNone(re.search(pattern, "A note by FrostFixtureSuffix.", re.I))

    def test_generic_names_are_case_insensitive(self):
        self.assertEqual(release.user_name_patterns("ROOT"), [p.replace("root", "ROOT")
                         for p in release.user_name_patterns("root")])


class Compilers(unittest.TestCase):
    def test_versioned_clang_is_found(self):
        def which(name):
            return f"/usr/bin/{name}" if name in ("clang-20", "clang++-20") else None

        with mock.patch.object(release.shutil, "which", side_effect=which), \
                mock.patch.object(release.subprocess, "run",
                                  return_value=types.SimpleNamespace(stdout="clang version 20.1.0")):
            flags = release.linux_compilers(for_games=True)
        self.assertIn("/usr/bin/clang-20", flags[0])
        self.assertIn("/usr/bin/clang++-20", flags[1])


class BuildRetry(unittest.TestCase):
    """run_build builds once more when codegen wrote a new source list during a build that then missed symbols."""

    def build(self, writes_list, log_text):
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            log = root / "build.log"
            sources = root / "generated" / "default" / "sources.cmake"
            touch(sources, mtime=1_000_000)  # from long ago
            calls = []

            def run(cmd, cwd, log, path_first):
                calls.append(cmd)
                if len(calls) > 1:
                    return 0
                if writes_list:
                    touch(sources)  # now: written during this build
                log.write_text(log_text, encoding="utf-8")
                return 1

            with mock.patch.object(release, "run", side_effect=run):
                code = release.run_build("build", root, log, None, root / "out")
            return code, len(calls)

    def test_new_source_list_and_missing_symbols_build_again(self):
        self.assertEqual(self.build(True, "lld-link: error: undefined symbol: PPCImageConfig\n"), (0, 2))

    def test_old_source_list_is_a_real_failure(self):
        self.assertEqual(self.build(False, "lld-link: error: undefined symbol: PPCImageConfig\n"), (1, 1))

    def test_other_errors_are_not_retried(self):
        self.assertEqual(self.build(True, "error: expected ';' after expression\n"), (1, 1))


class DiscCheckArch(unittest.TestCase):
    def load(self):
        path = MAINT.parent / "tests" / "check_discs.py"
        spec = importlib.util.spec_from_file_location("check_discs", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def test_unknown_architecture_is_rejected(self):
        module = self.load()
        with mock.patch.object(module.platform, "machine", return_value="riscv64"):
            with self.assertRaises(SystemExit):
                module.host_arch()


class UndeclaredSiblings(unittest.TestCase):
    """CMakeLists.txt's other builds against skylanders.py SIBLINGS (2026-12-15, the title update reviews)."""

    SIBS = {"ExampleRecomp": ["examplerecompiled_other", "examplerecompiled_update"]}
    MAPS = {"examplerecompiled_update": "config/title_update_addresses.txt"}

    def run_check(self, text, sibs=None, maps=None):
        with mock.patch.object(sk, "SIBLINGS", self.SIBS if sibs is None else sibs), \
                mock.patch.object(sk, "SIBLING_ADDRESS_MAPS", self.MAPS if maps is None else maps):
            return release.undeclared_siblings("ExampleRecomp", text)

    def test_listed_builds_pass(self):
        text = ('SIBLINGS "examplerecompiled_other@82450000:ab12"\n'
                'UPDATES "examplerecompiled_update@cd34@ef56"\n')
        self.assertEqual(self.run_check(text), [])

    def test_own_exe_is_left_out(self):
        self.assertEqual(self.run_check('SIBLINGS "examplerecompiled@82450000:ab12"\n'), [])

    def test_unlisted_update_build_is_a_problem(self):
        problems = self.run_check('UPDATES "examplerecompiled_update@cd34@ef56"\n', sibs={"ExampleRecomp": []})
        self.assertEqual(len(problems), 1)
        self.assertIn("examplerecompiled_update", problems[0])

    def test_update_build_without_map_is_a_problem(self):
        problems = self.run_check('UPDATES "examplerecompiled_update@cd34@ef56"\n', maps={})
        self.assertEqual(len(problems), 1)
        self.assertIn("SIBLING_ADDRESS_MAPS", problems[0])


class Yank(unittest.TestCase):
    """`yank` against a pretended GitHub: the order of its steps, and that nothing is deleted before it is kept."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.work = pathlib.Path(self._tmp.name)
        self.body = "- **A fix.**\n\nInstall text\n"
        self.assets = {"ExampleSetup-1.0.0-beta.2.exe": b"setup", "Example-linux.tar.gz": b"linux"}
        self.calls = []
        self.cut_download = False

    def tearDown(self):
        self._tmp.cleanup()

    def gh(self, *args):
        import json
        if self.body is None:
            return 1, ""
        return 0, json.dumps({"body": self.body, "assets": [{"name": n, "size": len(d)} for n, d in self.assets.items()]})

    def run_cmd(self, cmd, **_):
        what = cmd[2]
        self.calls.append(what)
        if what == "download":
            for name, data in self.assets.items():
                (pathlib.Path(cmd[cmd.index("-D") + 1]) / name).write_bytes(data[:2] if self.cut_download else data)
        elif what == "edit":
            self.body = pathlib.Path(cmd[cmd.index("-F") + 1]).read_text(encoding="utf-8")
        elif what == "delete-asset":
            del self.assets[cmd[4]]
        elif what == "upload":
            for f in cmd[4:cmd.index("-R")]:
                self.assets[pathlib.Path(f).name] = pathlib.Path(f).read_bytes()
        return 0

    def yank(self, **kw):
        a = types.SimpleNamespace(version="1.0.0-beta.2", repos=["SSARecomp"], why="Saves can get lost.", undo=False, dry_run=False)
        a.__dict__.update(kw)
        with mock.patch.object(release, "gh", self.gh), mock.patch.object(release, "run", self.run_cmd), \
                mock.patch.object(sk, "WORK", self.work), mock.patch("builtins.print"):
            release.cmd_yank(a)

    def test_files_are_kept_then_removed_and_come_back(self):
        before, files = self.body, dict(self.assets)
        self.yank()
        self.assertEqual(self.calls, ["download", "edit", "delete-asset", "delete-asset"])
        self.assertEqual(self.assets, {})
        self.assertTrue(self.body.startswith(release.YANK_MARK + "Saves can get lost."))
        self.yank(undo=True)
        self.assertEqual(self.assets, files)
        self.assertEqual(self.body, before)

    def test_a_cut_download_deletes_nothing(self):
        self.cut_download = True
        with self.assertRaises(SystemExit):
            self.yank()
        self.assertEqual(self.calls, ["download"])
        self.assertEqual(len(self.assets), 2)

    def test_dry_run_and_bad_calls_change_nothing(self):
        self.yank(dry_run=True)
        for bad in ({"why": " "}, {"repos": ["SSARecomp", "GiantsRecomp"]}, {"version": "latest"}):
            with self.assertRaises(SystemExit):
                self.yank(**bad)
        self.assertEqual(self.calls, [])

    def test_a_second_reason_replaces_the_first(self):
        once = release.yanked_notes("Text\n", "One.")
        self.assertEqual(release.yanked_notes(once, "Two."), release.YANK_MARK + "Two.\n\nText\n")
        self.assertEqual(release.yanked_notes(once, None), "Text\n")


if __name__ == "__main__":
    unittest.main()
