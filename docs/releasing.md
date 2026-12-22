# Release and package maintenance

MacroMate releases contain both the CLI and TUI in one package for Linux
x86_64. The version in the root `CMakeLists.txt` is the source of truth.
The package release number is 1. Each new application release uses a stable
Semantic Versioning version and an annotated Git tag of the form `vX.Y.Z`.

## Continuous integration

The CI workflow runs on branch pushes, pull requests, manual runs and as a
reusable release gate. It builds the full CLI/TUI/test profile with GCC
and Clang in Release, runs CTest and validates staged installations.
A separate Clang Debug build uses AddressSanitizer and
UndefinedBehaviorSanitizer. The GCC Release build produces Doxygen HTML
and another job tests the release scripts. Independent CLI/TUI and
ordinary Debug builds remain available locally but are not duplicated in CI.

The build and install checks do not require a physical macropad. Hardware
validation is still a separate manual release check.

## Release targets

| Deliverable | Build environment | Verification environments |
| --- | --- | --- |
| DEB | Ubuntu 24.04, GCC 14 | Ubuntu 24.04, Ubuntu 26.04, Debian 13 |
| RPM | Fedora 44 | Fedora 44, Fedora 45 |
| Arch package + recipe | Arch Linux rolling | Arch Linux rolling |
| Binary tar.gz | Ubuntu 24.04, GCC 14 | Ubuntu 24.04, Ubuntu 26.04, Debian 13 |
| Source tar.gz | Committed Git tree | Arch package build and source checks |

The matrix is defined in `packaging/targets.json`. These are intended
compatibility targets, enforced by the release installation checks; they
are not a guarantee of compatibility with older distributions. Each
binary format is built once. The native package managers resolve runtime
dependencies and install the udev rule. The portable tarball needs the
HIDAPI hidraw runtime and a compatible C++ runtime.

Minimal container images may intentionally omit installed documentation.
The native verification job overrides those exclusions for the test
installation (dpkg path includes, DNF transaction flags, and a temporary
pacman configuration without NoExtract filters). It verifies all
expected files and both applications, then removes the package. Native
installation checks require diffutils (cmp) for byte-for-byte comparison
of the installed udev rule with its packaged data copy. The verification
containers explicitly install diffutils. This does not change user
package-manager configuration or package contents.

Release assets for 1.0.0:

- `macromate_1.0.0-1_amd64.deb`
- `macromate-1.0.0-1.x86_64.rpm`
- `macromate-1.0.0-1-x86_64.pkg.tar.zst`
- `macromate-1.0.0-linux-x86_64.tar.gz`
- `macromate-1.0.0-source.tar.gz`
- `PKGBUILD`, `SRCINFO`, `SOURCE_COMMIT` and `SHA256SUMS`

The Arch job generates the real `.SRCINFO` using `makepkg --printsrcinfo`.
It is uploaded as `SRCINFO` because GitHub normalizes leading periods in
release asset names. After verifying SHA256SUMS, rename it to `.SRCINFO`
if using the recipe in an Arch packaging repository. The PKGBUILD contains
the exact version and SHA-256 hash of the committed source archive.

Packages include applications, licenses, third-party notices, user
documentation and device rules, not internal libraries, test executables,
developer headers or Doxygen HTML. Doxygen is deployed separately to Pages.

## Initial repository setup

1. Enable GitHub Actions for the repository and permit the pinned official
   GitHub actions used by the workflows. No additional repository secret
   is required: the release workflow uses the built-in GitHub token.
2. In **Settings → Pages**, select **GitHub Actions** as the build source.
3. In **Settings → Environments → github-pages**, permit deployments from
   release tags matching `v*` (add a tag policy if deployments are
   restricted). The Pages deployment needs that environment and uses
   job-scoped Pages and ID-token permissions.
4. Push the workflow changes on the default branch and wait for CI.

## Creating a release

1. Set the version in the top-level `CMakeLists.txt` and add a nonempty
   matching version section to `CHANGELOG.md` (for example
   `## [1.0.0] - Initial stable release`). Review changes, commit them
   and push the branch.
2. Confirm CI passes and validate device programming and reading on
   supported hardware.
3. Open **Actions → Release packages → Run workflow** and choose the
   branch. This is a preflight: all package builds, install/remove
   checks, checksums and the final downloadable artifact are produced,
   but no release is created and Pages is not deployed.
4. On the exact tested commit, create and push an annotated release tag:

   ```sh
   git tag -a v1.0.0 -m "Release 1.0.0"
   git push origin v1.0.0
   ```

The tag workflow repeats CI and the package checks. It rejects a
lightweight tag and any tag whose version does not match CMake. It
creates the source archive from the tagged commit, builds the Arch
recipe against that source checksum, tests installation, help, version
and removal in clean containers, and verifies the exact asset set.
Only after all checks pass does it deploy Doxygen HTML to Pages and
create a **draft** GitHub Release from the matching changelog section.
Pages shows the latest successful tag deployment.

Review the draft and publish it manually on GitHub. All uploaded files,
including the Arch recipe's versioned source URL, then become available
to users. Do not move or reuse a published tag. If a failed run has
already created a partial draft, review/remove that draft manually
before re-running the release creation job; the workflow does not
silently overwrite an existing release.

## Local build and packaging

Run from the root of a clean checkout. Use separate build directories
per compiler, build profile and package type.

```sh
scripts/build.sh build/local Release full g++
MACROMATE_BUILD_DOCS=ON scripts/build.sh build/docs Release full g++
MACROMATE_ENABLE_SANITIZERS=ON scripts/build.sh build/sanitized Debug full clang++
python3 tests/release_tools_test.py
```

In Ubuntu 24.04, install GCC 14, build-essential, Ninja, Git,
pkg-config, libhidapi-dev, dpkg-dev and python3-venv. For DEB packaging,
also install `file` so CPack can detect ELF binaries and compute shared
library dependencies using dpkg-shlibdeps. The system CMake
3.28 is too old for Glaze 8.3.0. Use CMake 3.31 or newer, or install the
same pinned CMake 3.31.10 toolchain as the release workflow into a
private virtual environment. This provides cmake, ctest and cpack
without changing the distro, compiler or runtime package dependencies:

```sh
python3 -m venv "$HOME/.venvs/macromate-cmake"
"$HOME/.venvs/macromate-cmake/bin/python" -m pip install \
  --require-hashes --only-binary=:all: -r packaging/cmake-ubuntu24.04.txt
. "$HOME/.venvs/macromate-cmake/bin/activate"
cmake --version
```

Build a DEB or a portable tarball:

```sh
scripts/build-package.sh DEB ubuntu24.04 build/pkg-deb dist/deb g++-14
scripts/build-package.sh TGZ linux build/pkg-tgz dist/tgz g++-14
```

In Fedora 44, install gcc-c++, cmake, ninja-build, git,
pkgconf-pkg-config, hidapi-devel, rpm-build, cpio, tar and gzip:

```sh
scripts/build-package.sh RPM fedora44 build/pkg-rpm dist/rpm g++
```

The target parameter labels the build environment; it does not change
the canonical filename or guarantee compatibility. The scripts build,
run CTest, stage the install and check the extracted package; they never
install it on the host.

On Arch Linux, install base-devel, cmake, ninja, git, pkgconf and hidapi:

```sh
scripts/release-source.sh dist/source HEAD
cd dist/source
makepkg --cleanbuild --clean
makepkg --printsrcinfo > .SRCINFO
```

Run makepkg as a non-root user. The source tarball must be the one
generated together with PKGBUILD, or the published release source
archive. The full packages build and test in a clean environment with
network access for CPM dependencies, or an available source cache.

## Verifying downloaded assets

Download the needed assets and SHA256SUMS from the same GitHub Release.
If you download the full set, run:

```sh
sha256sum --check SHA256SUMS
```

For an individual file, select its line from SHA256SUMS and check it.
SHA-256 detects corruption; it is not a cryptographic signature of the
release. SOURCE_COMMIT records the exact source commit used by the
release workflow.
