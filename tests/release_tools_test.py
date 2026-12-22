#!/usr/bin/env python3
"""Exercise release helpers without building binaries or accessing hardware."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent


def run(*args, cwd=ROOT, ok=True, input_text=None):
    result = subprocess.run(args, cwd=cwd, input=input_text, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if (result.returncode == 0) != ok:
        raise AssertionError(f"{args}: exit {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result.stdout.strip()


def put(root, name, contents="test\n", executable=False):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(contents)
    if executable:
        path.chmod(0o755)
    return path


class ReleaseToolsTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)
        self.repo = self.work / "repo"
        self.repo.mkdir()
        shutil.copytree(ROOT / "scripts", self.repo / "scripts")
        shutil.copytree(ROOT / "packaging", self.repo / "packaging")
        shutil.copyfile(ROOT / ".gitattributes", self.repo / ".gitattributes")
        put(self.repo, "CMakeLists.txt", "project(MacroMate VERSION 1.2.3 LANGUAGES CXX)\n")
        put(self.repo, "CHANGELOG.md", "## [1.2.30] - Other\nWrong\n## [1.2.3] - Release\n\n- Feature\n"
            "## [1.2.2]\nOld\n")
        put(self.repo, "src/main.cpp", "committed source\n")
        put(self.repo, "test.toml")
        put(self.repo, "accumulated.log")
        put(self.repo, ".vscode/settings.json")
        self.git("init", "--quiet")
        self.git("config", "user.name", "Fixture")
        self.git("config", "user.email", "fixture@example.invalid")
        self.git("config", "commit.gpgsign", "false")
        self.git("config", "tag.gpgsign", "false")
        self.git("add", ".")
        self.git("commit", "--quiet", "-m", "Fixture")

    def git(self, *args):
        return run("git", *args, cwd=self.repo)

    def script(self, name, *args, ok=True, input_text=None):
        return run(str(self.repo / "scripts" / name), *map(str, args),
                   cwd=self.repo, ok=ok, input_text=input_text)

    def source(self, name="out"):
        out = self.work / name
        self.script("release-source.sh", out)
        return out

    def test_cmake_minimum_and_pinned_ubuntu_toolchain(self):
        presets = json.loads((ROOT / "CMakePresets.json").read_text())
        minimum = presets["cmakeMinimumRequired"]
        version = f"{minimum['major']}.{minimum['minor']}"
        self.assertIn(f"cmake_minimum_required(VERSION {version})",
                      (ROOT / "CMakeLists.txt").read_text())
        self.assertIn(f"'cmake>={version}'", (ROOT / "packaging/arch/PKGBUILD.in").read_text())
        pinned = (ROOT / "packaging/cmake-ubuntu24.04.txt").read_text()
        self.assertRegex(pinned, r"(?m)^cmake==3\.31\.10 --hash=sha256:[0-9a-f]{64}$")
        self.assertGreaterEqual((3, 31), (minimum["major"], minimum["minor"]))

    def test_version(self):
        self.assertEqual(self.script("project-version.sh"), "1.2.3")
        self.assertEqual(self.script("project-version.sh", "-", input_text="project(MacroMate VERSION 2.0.10)\n"), "2.0.10")
        for value in ("01.2.3", "1.2", "1.2.3.4", "1.2.3-rc1"):
            with self.subTest(value=value):
                self.script("project-version.sh", "-", ok=False,
                            input_text=f"project(MacroMate VERSION {value})\n")
        self.script("project-version.sh", "-", ok=False, input_text="project(MacroMate VERSION 1.0.0)\n" * 2)

    def test_notes(self):
        self.assertEqual(self.script("release-notes.sh", "1.2.3"), "- Feature")
        self.script("release-notes.sh", "3.0.0", ok=False)
        put(self.repo, "CHANGELOG.md", "## [1.2.3]\n\n## [1.2.2]\nOld\n")
        self.script("release-notes.sh", "1.2.3", ok=False)

    def test_annotated_matching_tag(self):
        self.git("tag", "v1.2.3")
        self.script("validate-release-ref.sh", "refs/tags/v1.2.3", ok=False)
        self.git("tag", "-d", "v1.2.3")
        self.git("tag", "-a", "v1.2.3", "-m", "Release")
        self.script("validate-release-ref.sh", "refs/tags/v1.2.3")
        self.script("validate-release-ref.sh", "refs/tags/v1.2.4", ok=False)
        self.git("commit", "--allow-empty", "--quiet", "-m", "Different commit")
        self.script("validate-release-ref.sh", "refs/tags/v1.2.3", ok=False)

    def test_committed_sources_and_checksum(self):
        first = self.source("first")
        put(self.repo, "src/main.cpp", "uncommitted source\n")
        put(self.repo, "CMakeLists.txt", "project(MacroMate VERSION 9.9.9)\n")
        second = self.source("second")
        filename = "macromate-1.2.3-source.tar.gz"
        archive = first / filename
        self.assertEqual(archive.read_bytes(), (second / filename).read_bytes())
        self.assertEqual((first / "PKGBUILD").read_bytes(), (second / "PKGBUILD").read_bytes())
        self.assertEqual((first / "SOURCE_COMMIT").read_text().strip(), self.git("rev-parse", "HEAD"))
        with tarfile.open(archive, "r:gz") as source:
            names = source.getnames()
            self.assertTrue(all(n == "macromate-1.2.3" or n.startswith("macromate-1.2.3/") for n in names))
            for forbidden in ("test.toml", "accumulated.log", ".vscode/settings.json"):
                self.assertNotIn(f"macromate-1.2.3/{forbidden}", names)
            with source.extractfile("macromate-1.2.3/src/main.cpp") as content:
                self.assertEqual(content.read(), b"committed source\n")
        checksum = hashlib.sha256(archive.read_bytes()).hexdigest()
        self.assertIn(f"sha256sums=('{checksum}')", (first / "PKGBUILD").read_text())
        self.assertIn("pkgver=1.2.3", (first / "PKGBUILD").read_text())

    def test_deb_preflight_rejects_missing_tools_before_build(self):
        # Restrict PATH to deterministic tools; no real package build or
        # CMake installation is needed for either failure scenario.
        tool_dir = self.work / "tools"
        tool_dir.mkdir()
        for name in ("bash", "dirname", "realpath", "uname"):
            target = shutil.which(name)
            self.assertIsNotNone(target, name)
            (tool_dir / name).symlink_to(target)
        for name in ("cpack", "dpkg-deb", "dpkg-shlibdeps"):
            put(tool_dir, name, "#!/bin/sh\nexit 0\n", executable=True)

        build_dir = self.work / "build"
        output_dir = self.work / "out"
        env = dict(os.environ, PATH=str(tool_dir))
        cmd = [str(self.repo / "scripts/build-package.sh"), "DEB", "ubuntu24.04",
               str(build_dir), str(output_dir)]
        for missing in ("file", "dpkg-shlibdeps"):
            with self.subTest(missing=missing):
                result = subprocess.run(cmd, env=env, cwd=self.repo, text=True,
                                        capture_output=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(f"Missing required DEB packaging tool: {missing}", result.stderr)
                self.assertFalse(build_dir.exists())
                self.assertFalse(output_dir.exists())
                put(tool_dir, "file", "#!/bin/sh\nexit 0\n", executable=True)
                if (tool_dir / "dpkg-shlibdeps").exists():
                    (tool_dir / "dpkg-shlibdeps").unlink()

    def test_package_names_and_matrix(self):
        expected = {"DEB": "macromate_1.2.3-1_amd64.deb", "RPM": "macromate-1.2.3-1.x86_64.rpm",
                    "ARCH": "macromate-1.2.3-1-x86_64.pkg.tar.zst", "TGZ": "macromate-1.2.3-linux-x86_64.tar.gz"}
        for kind, filename in expected.items():
            self.assertEqual(self.script("package-name.sh", kind, "1.2.3"), filename)
        self.script("package-name.sh", "ZIP", "1.2.3", ok=False)
        self.script("package-name.sh", "DEB", "01.2.3", ok=False)
        targets = json.loads((self.repo / "packaging/targets.json").read_text())
        builds = {(job["format"], job["target"]) for job in targets["build"]}
        self.assertEqual(len(builds), 3)
        self.assertEqual({job["format"] for job in targets["build"]}, {"DEB", "RPM", "TGZ"})
        verified = {(job["format"], job["target"]) for job in targets["verify"]}
        self.assertEqual(verified, builds | {("ARCH", "archlinux")})

    def test_asset_set_rejects_mismatches(self):
        output = self.source()
        source_name = "macromate-1.2.3-source.tar.gz"
        source = output / source_name
        checksum = hashlib.sha256(source.read_bytes()).hexdigest()
        srcinfo = put(output, "SRCINFO", f"""pkgbase = macromate
\tpkgver = 1.2.3
\tpkgrel = 1
\tarch = x86_64
\tsource = {source_name}::https://github.com/c0un7z3r0/macromate/releases/download/v1.2.3/{source_name}
\tsha256sums = {checksum}

pkgname = macromate
""")
        for kind in ("DEB", "RPM", "TGZ", "ARCH"):
            put(output, self.script("package-name.sh", kind, "1.2.3"))
        commit = self.git("rev-parse", "HEAD")

        def check(ok=True, source_commit=commit):
            run("python3", str(self.repo / "scripts/check-release-assets.py"), str(output),
                "1.2.3", source_commit, ok=ok)
        check()
        check(False, "0" * 40)
        unexpected = put(output, "unexpected")
        check(False)
        unexpected.unlink()
        original = srcinfo.read_text()
        srcinfo.unlink()
        check(False)
        srcinfo.write_text(original.replace("pkgver = 1.2.3", "pkgver = 1.2.2"))
        check(False)
        srcinfo.write_text(original)
        source.write_bytes(source.read_bytes() + b"bad")
        check(False)

    def test_native_install_commands_preserve_documentation(self):
        # Capture package-manager arguments without installing anything
        # on the test host. The Arch fixture also checks the temporary config.
        tools = self.work / "native-tools"
        tools.mkdir()
        args_file = self.work / "manager-args"
        config_file = self.work / "pacman-config"
        package = put(self.work, "package with spaces")
        capture = '#!/bin/sh\nprintf "%s\\n" "$@" > "$MOCK_ARGS"\n'
        for name in ("apt-get", "dnf"):
            put(tools, name, capture, executable=True)
        put(tools, "pacman-conf", """#!/bin/sh
cat <<'CONFIG'
[options]
Architecture = x86_64
NoExtract = usr/share/doc/*
  NoExtract = usr/share/man/*
SigLevel = Required DatabaseOptional
[core]
Server = https://mirror.example.invalid/core/os/x86_64
CONFIG
""", executable=True)
        put(tools, "pacman", capture + 'test "$1" = --config && cat "$2" > "$MOCK_CONFIG"\n', executable=True)
        env = dict(os.environ, PATH=f"{tools}:{os.environ['PATH']}", TMPDIR=str(self.work),
                   MOCK_ARGS=str(args_file), MOCK_CONFIG=str(config_file))
        script = self.repo / "scripts/install-native-package.sh"

        def install(kind):
            subprocess.run([script, kind, package], cwd=self.repo, env=env, check=True)
            return args_file.read_text().splitlines()

        deb = install("DEB")
        self.assertIn("Dpkg::Options::=--path-include=/usr/share/doc/macromate/*", deb)
        self.assertIn("Dpkg::Options::=--path-include=/usr/share/licenses/macromate/*", deb)
        self.assertEqual(deb[-1], str(package))
        self.assertEqual(install("RPM"), ["--setopt=tsflags=", "install", "-y", str(package)])
        arch = install("ARCH")
        self.assertEqual(arch[0], "--config")
        self.assertEqual(arch[2:], ["-U", "--noconfirm", str(package)])
        self.assertFalse(Path(arch[1]).exists())  # Temporary config cleaned up.
        config = config_file.read_text()
        self.assertNotIn("NoExtract", config)
        self.assertIn("SigLevel = Required DatabaseOptional", config)
        self.assertIn("Server = https://mirror.example.invalid/core/os/x86_64", config)

    def test_install_and_uninstall_checks(self):
        prefix = self.work / "prefix"
        for app in ("cli", "tui"):
            put(prefix, f"bin/macromate-{app}", '#!/bin/sh\ncase "$1" in\n--version) echo "MacroMate 1.2.3";;\n--help) echo Help;;\n*) exit 1;;\nesac\n', True)
        for file in ("README.md", "CHANGELOG.md", "LICENSE", "THIRD_PARTY_NOTICES.txt",
                     "docs/config-bindings.md", "docs/releasing.md"):
            put(prefix, f"share/doc/macromate/{file}")
        put(prefix, "share/macromate/udev/70-macromate.rules")
        self.script("check-install.sh", prefix, "1.2.3", "full", "OFF", "OFF")
        # A stripped container can successfully install the binaries but
        # omit documentation. This must remain a failure with a useful error.
        readme = prefix / "share/doc/macromate/README.md"
        readme.unlink()
        result = subprocess.run(
            [self.repo / "scripts/check-install.sh", prefix, "1.2.3", "full", "OFF", "OFF"],
            capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(f"missing or empty file: {readme}", result.stderr)
        put(prefix, "share/doc/macromate/README.md")
        library = put(prefix, "lib/x86_64-linux-gnu/libmacromate.a")
        self.script("check-install.sh", prefix, "1.2.3", "full", "OFF", "OFF", ok=False)
        library.unlink()
        self.script("check-install.sh", prefix, "0.0.0", "full", "OFF", "OFF", ok=False)
        self.script("check-install.sh", prefix, "1.2.3", "cli", "OFF", "OFF", ok=False)
        docs = put(prefix, "share/doc/macromate/api/index.html")
        self.script("check-install.sh", prefix, "1.2.3", "full", "ON", "OFF")
        self.script("check-install.sh", prefix, "1.2.3", "full", "OFF", "OFF", ok=False)
        shutil.rmtree(docs.parent)
        self.script("check-install.sh", prefix, "1.2.3", "full", "OFF", "ON", ok=False)
        put(prefix, "lib/udev/rules.d/70-macromate.rules")
        put(prefix, "share/doc/macromate/copyright")
        put(prefix, "share/licenses/macromate/LICENSE")
        self.script("check-install.sh", prefix, "1.2.3", "full", "OFF", "ON")

        # A missing comparator, a real difference and an I/O failure
        # must all fail, with distinct and accurate diagnostics.
        script = self.repo / "scripts/check-install.sh"
        command = [script, prefix, "1.2.3", "full", "OFF", "ON"]
        native_rule = prefix / "lib/udev/rules.d/70-macromate.rules"
        native_rule.write_text("different rule\n")
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("udev rule differs from packaged rule", result.stderr)
        put(prefix, "lib/udev/rules.d/70-macromate.rules")

        limited = self.work / "compare-tools"
        limited.mkdir()
        (limited / "bash").symlink_to(shutil.which("bash"))
        env = dict(os.environ, PATH=str(limited))
        result = subprocess.run(command, env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("missing verification tool: cmp", result.stderr)
        self.assertNotIn("udev rule differs", result.stderr)

        put(limited, "cmp", "#!/bin/sh\nexit 2\n", executable=True)
        result = subprocess.run(command, env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot compare udev rules (cmp exit 2)", result.stderr)
        self.assertNotIn("udev rule differs", result.stderr)

        self.script("check-uninstall.sh", prefix, ok=False)
        shutil.rmtree(prefix)
        self.script("check-uninstall.sh", prefix)


if __name__ == "__main__":
    unittest.main(verbosity=2)
