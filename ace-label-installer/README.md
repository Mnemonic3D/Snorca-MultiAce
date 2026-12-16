# Patch Installer 18 Companion

Mnemonic3D maintains this installer. Apply its printer patches to an idle Snapmaker U1 with recognized MultiACE 1.97 or 2.00 and matching PAXX extended firmware files. Download the Windows or Linux x64 package from [Patch Installer 18 Companion](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion.1).

The wizard checks the files on your printer before enabling installation. Use an idle printer with SSH and persistent system changes enabled. Enter its LAN address, verify the host fingerprint, and use its root password. The password stays in memory for SSH authentication.

| Patch | What it does |
| --- | --- |
| Snorca slicer compatibility (required) | Enables per-tool Pressure Advance, the loaded direct-feed route for printers without an ACE, and job-scoped cancellation for supported Snorca print jobs. |
| Faster direct-feed preparation (optional) | Shortens preparation when every chosen material uses a direct feeder. |
| Compressed uploads (optional) | Reduces the amount of data a compatible Snorca slicer sends for a print. |
| Touchscreen ACE labels (optional) | Adds ACE labels on a recognized PAXX 2.0.0 build 24 touchscreen. |

Read the per-feature results after installing. Restart only when prompted, then recheck the per-feature status. Confirm the labels on the printer's physical touchscreen if you installed them. Use **Restore options** to return to the backed-up firmware files.

Report [installer, patch, and Snorca MultiAce slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Report upstream [MultiACE firmware issues](https://github.com/decay71/multiACE/issues) or [PAXX firmware issues](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/issues) to their maintainers.

## Build from source

The desktop app uses Go 1.26.12, FLTK 1.4.5, and the embedded payloads in `src/payload`. The same source builds both x64 packages. Extract the pinned [Go toolchain](https://go.dev/dl/#go1.26.12) and set `COMPANION_GO_ROOT` to its directory. Use the Podman setup and dependency scripts under `build/` to prepare the Linux and MinGW toolchains and Go module cache.

Run `build/build.sh <dependency-dir> <build-cache-dir>` for the network-disabled final build. It checks the pinned Go version, runs `go vet` on both targets, writes both executables, and records their SHA-256 sums in `out/`.

The job-scoped cancellation payload targets the exact Snapmaker and Moonraker files in [PAXX 2.0.0 build 24](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/releases/tag/v2.0.0-paxx12-24) with the pinned MultiACE 1.97 or 2.00 builds. The installer validates the firmware file hashes before applying or restoring patches.
