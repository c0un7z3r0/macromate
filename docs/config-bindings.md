# MacroMate configuration bindings

- `""`: leave the existing binding unchanged (no per-key report is sent).
- `"{clear}"`: write an empty keyboard binding (Mod=0, KeyCode=0).
  Full 884x readbacks use this token for empty bindings so backups can restore
  them. The 8890 uses its normal reset report followed by one empty step.
  Verify empty-binding behavior on the target firmware.
- `"Ctrl-A,B"`: write a sequence of keyboard actions. The syntax of existing
  valid macros and the JSON/YAML/TOML formats are unchanged.

Each layer must have exactly the numbers of buttons and encoders declared
by `device_type`. Keep unused positions as empty strings. The button array
is serialized as a JSON string containing an array. `num_layers` must equal
the length of `layers` (1–3 for the supported models). A configuration
consisting entirely of skipped bindings has no assignments to program.

Reading always retrieves every layer declared by the selected device's
capabilities. A timeout on any supported layer fails the operation; the
program does not write an incomplete backup. Configuration reading is not
supported by the 8890 protocol. There is no `--layers` CLI option.

On Linux, configuration saves use a same-directory temporary file and an
atomic rename. A failure before the rename leaves the existing file intact.
Symbolic links are not accepted as destinations. The TUI requires confirmation
for existing files and uses an atomic no-replace rename when reading to a new
file (the Linux filesystem must support that operation). The CLI retains its
normal replacement behavior. This is not a guarantee of
durability after sudden power loss; the directory is not separately synced.

HID writes are not transactional: if transmission fails after writing begins,
the device may be partially modified. The TUI displays progress and prevents
parallel operations. Configuration and LED writes require explicit TUI
confirmation before starting. Cancellation is not supported after a write begins.

## LED settings

Use the horizontal layer selector and select one mode and color. All five
modes and all eight colors remain visible; unavailable entries are dimmed
and cannot be selected. Cyan is the default color. White is selectable only
in Backlight mode, and no color is selectable in Off mode or on the 8890.
The 8890 supports Off, Backlight and Shock 1.
