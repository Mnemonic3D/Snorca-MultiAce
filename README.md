# Snorca Multi-Ace

[简体中文](README.zh_CN.md)

Mnemonic3D’s slicer for the Snapmaker U1 with multiACE.

- [Stable Release: 18](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/latest)
- [Beta Test Release: 19](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc2)

[Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml)

## OrcaSlicer vs. Snorca Multi-Ace

Snorca keeps the familiar Orca slicing workflow and adds more control over your Snapmaker U1 and MultiACE setup.

- **Device Canvas:** see your toolheads, ACE slots, direct feeds and active filament path, with camera and touchscreen previews where supported.
- **Filament management:** choose the exact physical spool, sync per-printer palettes, edit eligible direct-fed filament and assign registered spool profiles.
- **Print options:** calibrate Pressure Advance per eligible toolhead, choose bed probing modes, review feeds, track preparation and cancel the confirmed job.
- **More built in:** Fluidd and MultiACE controls, local printer reconnect, offline Munch-3MF conversion, day/night styling and selected upstream slicing improvements.
- **Patch Installer 19:** compatibility, optional faster direct-feed preparation, compressed uploads and touchscreen labels, including the published feeder-only, large-upload and printer sign-in fixes.

[See the complete feature comparison, patch requirements and known limitations](docs/rc2-features-19.md).

## Credits

Mnemonic3D maintains Snorca Multi-Ace, built on [OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer), Snapmaker Orca and [FOrcaSlicer by jiyang1018](https://github.com/jiyang1018/FOrcaSlicer), the source of Snorca’s filament-to-nozzle map and per-nozzle slot grid.

- [Dragg (Dragg30000)](https://github.com/Dragg30000/munch-3mf) created Munch-3MF (formerly Mange-3MF).
- [paxx12 and contributors](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) maintain Snapmaker U1 Extended Firmware.
- [decay71 and the multiACE contributors](https://github.com/decay71/multiACE) develop and support multiACE+.
- [BlackFrogKok](https://github.com/BlackFrogKok/SnapAce) created the original SnapACE integration.
- [Snapmaker](https://github.com/Snapmaker/OrcaSlicer) created the U1, its firmware and Snapmaker Orca.
