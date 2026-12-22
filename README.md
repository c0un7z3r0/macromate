# MacroMate

A Linux HID configurator for supported macropads.

## Components

- `macromate-lib`: device registry, capabilities, HID transport, protocols, configuration validation and serialization.
- `macromate-logging`: Quill lifecycle, log levels and rotating file sink. No CLI11, FTXUI or HIDAPI dependency.
- `macromate-cli`: CLI11-based configuration and LED commands, with a colored console sink.
- `macromate-tui`: standalone FTXUI interface and bounded log history.

## Build and test

A C++23 compiler and standard library, CMake 3.21 or newer, Ninja (for the supplied presets) and HIDAPI's hidraw development package are required. CPM resolves the remaining dependencies.

```sh
cmake --preset clang-debug
cmake --build --preset clang-debug
ctest --test-dir build/clang-debug --output-on-failure
```

The two applications and test executables are located in the `bin/` subdirectory of the preset's build directory. To build just the device and logging libraries, configure with `-DMACROMATE_BUILD_CLI=OFF -DMACROMATE_BUILD_TUI=OFF -DMACROMATE_BUILD_TESTS=OFF`. These switches also avoid downloading the corresponding UI and testing dependencies.

Use `MACROMATE_COMPILE_DEFINITIONS` for semicolon-separated preprocessor definitions applied to MacroMate targets (including tests), e.g. `-DMACROMATE_COMPILE_DEFINITIONS="MY_CUSTOM_OPTION=1;ANOTHER_OPTION=42"`. The supplied user presets demonstrate the mechanism.

## Applications

```sh
./build/clang-debug/bin/macromate-cli --help
./build/clang-debug/bin/macromate-cli read-device config.toml
./build/clang-debug/bin/macromate-cli --trace read-device config.toml
./build/clang-debug/bin/macromate-tui --fullscreen --verbose
```

The previous `interactive` subcommand is now the separate `macromate-tui` application. The original CLI device commands remain available.

Both applications accept the same logging switches:

| Options | Minimum level |
| --- | --- |
| Neither | Info (including Notice, Warning, Error and Critical) |
| `--verbose` | Debug |
| `--trace` | Trace (all trace levels, including complete TX/RX reports and serialized configuration dumps) |

Trace takes precedence when both switches are specified. The CLI writes to the console and `macromate-cli.log`; the TUI writes to its own log viewer and `macromate-tui.log`. Files rotate at 10 MiB or daily at 23:30, retaining up to five backups. Log files are relative to the current working directory.

See [configuration bindings](docs/config-bindings.md) for the configuration grammar.
