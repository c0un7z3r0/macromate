# MacroMate

A Linux HID configurator for supported macropads, with a command-line
application and an interactive terminal interface.

## Supported devices

| USB VID:PID | Read configuration | Write configuration | Layers | Keyboard macro steps | Macro delay | LED colors |
| --- | --- | --- | --- | --- | --- | --- |
| 1189:8840 | Yes | Yes | 3 | 18 | Yes | Yes |
| 1189:8842 | Yes | Yes | 3 | 18 | Yes | Yes |
| 1189:8890 | No | Yes | 3 | 5 | No | No |

Macro limits count user modifier/keycode pairs, not protocol-only reset
reports. All three models support keyboard, multimedia and mouse bindings
and LED mode programming. Actual layouts and firmware behavior may vary.

## Requirements

- Linux with HIDAPI's hidraw backend and development headers.
- A C++23 compiler and standard library, including `std::format` and
  `std::expected`.
- CMake 3.31 or newer (required by Glaze), pkg-config, Git and Ninja (for the supplied presets).
- Internet access for the initial CPM dependency download, or a populated
  CPM source cache.
- Doxygen only if building API documentation.

For example, on Arch Linux:

```sh
sudo pacman -S --needed base-devel clang cmake ninja git hidapi
```

On Debian/Ubuntu, install the equivalent packages, including
`libhidapi-dev`, and select a sufficiently recent C++23 toolchain.

## Build and test

```sh
cmake --preset clang-debug
cmake --build --preset clang-debug
ctest --test-dir build/clang-debug --output-on-failure
```

Release builds can use `clang-release` or `gcc-release`. GCC and
Clang debug presets are also available. The supplied user presets
`clang-debug-opt` and `clang-release-opt` build both applications and
tests; their `-cli` and `-tui` variants build only the specified application,
without tests.

The executable files are located in the `bin/` directory of the build.
Use these CMake options to control the build:

| Option | Default | Purpose |
| --- | --- | --- |
| `MACROMATE_BUILD_CLI` | ON | Build `macromate-cli` |
| `MACROMATE_BUILD_TUI` | ON | Build `macromate-tui` |
| `MACROMATE_BUILD_TESTS` | ON | Build and register regression tests |
| `MACROMATE_BUILD_DOCS` | OFF | Generate API documentation using Doxygen |
| `MACROMATE_ENABLE_SANITIZERS` | OFF | Enable ASan and UBSan with GCC or Clang |

For example, a standalone CLI build:

```sh
cmake -S . -B build/cli -DCMAKE_BUILD_TYPE=Release \
  -DMACROMATE_BUILD_CLI=ON -DMACROMATE_BUILD_TUI=OFF -DMACROMATE_BUILD_TESTS=OFF
cmake --build build/cli
```

Disable CLI, TUI and tests to build only the internal device and logging
libraries. The options also avoid downloading the corresponding interface
and testing dependencies. Use `MACROMATE_COMPILE_DEFINITIONS` to optionally
pass semicolon-separated preprocessor definitions to MacroMate targets.

## Release downloads

Get the combined CLI/TUI package for Linux x86_64 from
[GitHub Releases](https://github.com/c0un7z3r0/macromate/releases).
The release workflow targets Ubuntu 24.04/26.04 and Debian 13 (DEB),
Fedora 44/45 (RPM), and Arch Linux rolling (PKGBUILD and binary package).
It also builds a portable tar.gz and a committed source tar.gz.

For version 1.0.0, install the matching downloaded native package:

```sh
sudo apt install ./macromate_1.0.0-1_amd64.deb
sudo dnf install ./macromate-1.0.0-1.x86_64.rpm
sudo pacman -U ./macromate-1.0.0-1-x86_64.pkg.tar.zst
```

Use only the command corresponding to your distribution. Native packages
install both applications and the udev rule under `/usr/lib/udev/rules.d`;
reconnect the device after reloading the rules. For the portable archive,
extract it and run the applications in its `bin/` directory, install the
HIDAPI hidraw runtime and follow the manual udev instructions below.
Verify downloaded files against the release's SHA256SUMS.

See the [changelog](CHANGELOG.md), [API documentation](https://c0un7z3r0.github.io/macromate/)
and [release maintenance guide](docs/releasing.md).

## Installation

Build first, then install to a user-writable prefix:

```sh
cmake --preset clang-release
cmake --build --preset clang-release
cmake --install build/clang-release --prefix "$HOME/.local"
```

Ensure `$HOME/.local/bin` is on your PATH. For system-wide installation, use
the same command with administrator privileges and a system prefix (usually
`/usr/local`). CMake installs only the applications enabled in that build,
the project license, third-party notices, the README and bindings guide,
and the udev rules as data. API documentation is installed if enabled and
generated. The internal static libraries and their headers are not installed
as a public SDK. Standard GNUInstallDirs variables control install paths.

The version is defined in the top-level `CMakeLists.txt` and compiled into
both applications. Check either executable without accessing a device:

```sh
macromate-cli --version
macromate-tui --version
```

## HID permissions (udev)

On systems using systemd-logind, the included rule grants access only to the
supported hidraw devices for the active local session. Normal installation
does not modify system rules or require root.

Install the rule once from the source directory:

```sh
sudo install -m 0644 udev/70-macromate.rules /etc/udev/rules.d/70-macromate.rules
sudo udevadm control --reload-rules
```

Alternatively use the copy installed under
`<prefix>/share/macromate/udev/70-macromate.rules` (with the default data
directory). Unplug and reconnect the macropad after reloading the rules.
For headless or SSH sessions, arrange a distribution-appropriate,
device-specific group permission with your administrator instead of granting
world-writable HID access. Do not run MacroMate as root merely to bypass
normal USB permissions.

## Command-line interface

```sh
macromate-cli --help
macromate-cli read-device config.toml
macromate-cli write-device config.toml
macromate-cli led 1 Backlight Cyan
```

Use the command-specific `--help` for available options. For example, select
a particular device model or exact HID interface:

```sh
macromate-cli read-device config.toml --vid 1189 --pid 8842
macromate-cli write-device config.toml --path /dev/hidraw3
```

VID and PID values are hexadecimal. In ambiguous cases use the reported
exact HID path; `--serial` can additionally constrain selection. An
ambiguous or missing interface is an error, not a fallback to another device.

Supported configuration extensions are `.json`, `.yaml` and `.toml`.
Reading captures all supported layers; the 8890 is write-only. The CLI
operates without interactive prompts, so verify your destination and backup
before running a write or overwriting a configuration file.

See [configuration bindings](docs/config-bindings.md) for the grammar,
including skipped bindings, explicit clears and keyboard sequences.

## Terminal interface

```sh
macromate-tui
macromate-tui --fullscreen --verbose
```

The device and configuration file stay visible above the Configuration,
LED settings and Logs tabs. Use F1/F2/F3 to switch tabs, Tab or Shift+Tab
to move between controls, and Enter or the mouse to activate them. Escape
returns from a device/file picker or confirmation page to the previous tab.
The TUI asks for confirmation before overwriting an existing file on read,
writing configuration to a device, or programming LEDs. Cancel is selected
by default; reading to a new file does not prompt and will fail rather than
overwrite a file created in the meantime. Confirmed HID operations may not
be interrupted, and a failed write may leave the device partially updated.

The workspace adapts to the terminal size. Normal terminal-output mode keeps
short pages compact; fullscreen uses all available rows and columns. The LED
palette retains three columns, with unsupported modes/colors dimmed. A terminal
of at least 44 columns by 21 rows is required.

## Logging

Both applications accept the same logging switches:

| Options | Minimum level |
| --- | --- |
| Neither | Info (including Notice, Warning, Error and Critical) |
| `--verbose` | Debug |
| `--trace` | Trace (all trace levels, including complete TX/RX reports and serialized configuration dumps) |

Trace takes precedence when both switches are specified. The CLI writes to
the console and `macromate-cli.log`; the TUI writes to its own log viewer
and `macromate-tui.log`. Files rotate at 10 MiB or daily at 23:30, retaining
up to five backups. Log files are relative to the current working directory.

The TUI log viewer offers Info+ and Warning+ filters, plus Debug+ with
`--verbose` or Trace+ with `--trace`. Filters do not change the logging
session's capture level. The viewer supports Follow, arrow keys, Page Up/Down,
Home/End and the mouse wheel. Complete trace reports are also available in
the log file. Trace logs can contain configured key sequences: inspect them
before sharing.

## Architecture and API documentation

- `macromate-lib`: device registry, capabilities, HID transport, protocols,
  configuration validation and serialization.
- `macromate-logging`: Quill lifecycle, log levels and rotating file sink.
  No CLI11, FTXUI or HIDAPI dependency.
- `macromate-cli`: CLI11-based configuration and LED commands, with a colored
  console sink.
- `macromate-tui`: standalone FTXUI interface and bounded log history.

Both applications use the same device and logging libraries. The device
registry defines supported USB IDs and capabilities. The TUI owns a single
background worker; the main thread controls navigation and confirmation.

Install Doxygen, then configure and build the optional documentation target:

```sh
cmake --preset clang-debug -DMACROMATE_BUILD_DOCS=ON
cmake --build --preset clang-debug --target macromate-docs
```

Open `build/clang-debug/docs/html/index.html`. The generated HTML contains
the project overview, configuration bindings and source/API references, and
uses the same version as both executables. To skip documentation in a later
build, configure with `-DMACROMATE_BUILD_DOCS=OFF`.

## License

MacroMate is distributed under the MIT license (see LICENSE). The build
collects dependency license texts in `bin/THIRD_PARTY_NOTICES.txt`.
