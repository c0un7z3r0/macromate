# Changelog

All notable changes to MacroMate are documented here. MacroMate follows
[Semantic Versioning](https://semver.org/).

## [1.0.0] - Initial stable release

### Added

- Standalone CLI and TUI applications sharing the HID device and logging
  libraries.
- Configurable compiler definitions, independent build profiles and automated
  regression tests.
- Version reporting, standard CMake installation, optional Doxygen API
  documentation and device-specific udev access rules.
- GitHub Actions CI and release packaging for Linux x86_64 with DEB, RPM,
  Arch Linux and binary/source archives, including installation/removal
  checks, SHA-256 verification, tag-version validation, GitHub Pages API
  documentation and draft GitHub Releases.
- Asynchronous TUI device operations with progress, capability-aware controls,
  navigation tabs, confirmation before overwriting or programming, and a
  filterable bounded log history.

### Changed

- Support for USB IDs 1189:8840, 1189:8842 and 1189:8890 is described by a
  single device registry. All supported layers are read automatically.
- Keyboard macros support 18 user modifier/keycode pairs on 884x devices and
  five on 8890 devices; delay is supported on 884x.
- The CLI and TUI use Info by default, Debug with `--verbose`, and Trace
  with `--trace`. Complete report dumps are reserved for Trace.
- Configuration files support JSON, YAML and TOML, including the distinction
  between skipped and explicitly cleared bindings.
- TUI and CLI messages, documentation and source comments are in English.
  The former interactive CLI command is replaced by the independent TUI.

### Fixed

- HID interface selection preserves exact identity and rejects ambiguous or
  missing devices. Transport initialization and handles have controlled lifetime.
- Packet sizes, offsets, zero padding, byte order, modifier resets, macro
  limits and device capabilities are validated before programming.
- Invalid configurations, incomplete reads and partial transfers are reported
  instead of silently programming or saving incomplete data.
- Configuration saves use a same-directory temporary file and atomic commit;
  reading to a new TUI destination cannot overwrite a file created concurrently.
- Unsupported LED settings are disabled and the complete color palette fits
  the compact interface.

[1.0.0]: https://github.com/c0un7z3r0/macromate/releases/tag/v1.0.0
