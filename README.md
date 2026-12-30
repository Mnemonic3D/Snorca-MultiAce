# Snorca Multi-Ace Patch Installer 19

The guided firmware upgrade installs **PAXX 2.2.0 rolling-1721d0f with standalone MultiACE 2.01 (6f11b089)** on a supported Snapmaker U1 over your local network. Choose **Firmware upgrade** in the Linux or Windows installer. The wizard reads the running firmware build, profile and MultiACE revision before it offers an upgrade.

## Required starting versions for the firmware upgrade

| Running PAXX firmware | Profile | Required running MultiACE |
| --- | --- | --- |
| 2.2.0 develop-750ff7f | extended-multiace | Managed 2.00 (fc2142e0) |
| 2.1.2 paxx12-25 or rolling-9ebad4a | extended-decay71 | Standalone 1.99 (50a9d549), 1.99.1 (931800f6), or 2.00 (cb9d1305) |

Other starting builds are ineligible for this guided firmware change. In particular, 2.0.0 build 23 or 24 with MultiACE 1.97 can receive matching Snorca patches through **Choose patches**. Updating the firmware is a separate operation. A printer already on the exact target can verify its installation and review patches without reflashing.

## Firmware and recovery

Use an idle U1 with an empty print queue, an available SSH login, a working Firmware Config service, and an external backup drive. Keep the printer powered on through the restarts. Confirm the printer’s SSH fingerprint when prompted. The installer uploads over its pinned printer connection.

The wizard can download the publisher's matching combined bundle or verify a local copy. The target image contains PAXX and MultiACE together. The installer checks the trusted size and SHA-256 before upload. [Download the combined firmware ZIP](https://postapocalyptic-diy.com/download/2803/) · [Publisher’s firmware guide](https://postapocalyptic-diy.com/mult1ace-multi-ace-pro-software-for-snapmaker-u1/)

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| Publisher ZIP | 244458260 | `37fec0a391d0e072ce91dace806c50209117906dc009bf5b3ea8ef6a2ae10fb5` |
| firmware.bin | 268389986 | `97b0d405347b5dac6e8df4af58a2293c875fce0a20d94a533b582b386b3cc3e0` |

The installer saves and reads back a private recovery archive before modifying the printer. Where required, it restores the previous Snorca patches, waits for the verified restart, then disables the managed provider through Firmware Config and verifies removal. After flashing it reconnects, checks the printer identity, changed boot and firmware slot, verifies the running target and checks the transfer file for safe removal. The stock printer updater clears the debug and persistence flags during an upgrade. The recovery archive preserves any existing copies of those markers and stays on the selected drive. An interrupted upload requires checking the printer and reopening the wizard with the same drive.

## Standalone slicer patches

Mnemonic3D maintains this installer. The standalone installer selects a patch by the fingerprint of the installed files. These patch combinations were exercised against extracted firmware and provider files.

| U1 firmware | PAXX build | MultiACE |
| --- | --- | --- |
| 2.0.0 | paxx12-23 and paxx12-24 | 1.97, 1.99, 1.99.1, 2.00 |
| 2.1.2 | paxx12-25 | 1.99, 1.99.1, 2.00 |
| 2.1.2 | rolling-9ebad4a | 1.99, 1.99.1, 2.00 |
| 2.2.0 | rolling-1721d0f | 2.01 |

Builds 23 and 24 share a touchscreen binary. The touchscreen option recognizes that binary and the exact screen binaries for the listed 2.1.2 and 2.2.0 releases. The managed editions for 750ff7f and cf0fc0d have separate patch profiles. The guided transition from the specific managed 750ff7f build is listed above. Newer touchscreen profiles have been tested in an isolated emulator; physical screen and printer checks remain pending.

The wizard checks the files on your printer before enabling installation. Use an idle printer with SSH and persistent system changes enabled. Enter its LAN address, verify the host fingerprint, and use its root password. The password stays in memory for SSH authentication.

| Patch | What it does |
| --- | --- |
| Snorca slicer compatibility (required) | Enables per-tool Pressure Advance, the loaded direct-feed route for printers without an ACE, and job-scoped cancellation for supported Snorca print jobs. |
| Faster direct-feed preparation (optional) | Shortens preparation when every chosen material uses a direct feeder. |
| Compressed uploads (optional) | Reduces the amount of data a compatible Snorca slicer sends for a print. |
| Touchscreen ACE labels (optional) | Adds ACE labels on a recognized PAXX touchscreen listed above. |

Read the per-feature results after installing. Restart only when prompted, then recheck the per-feature status. Confirm the labels on the printer's physical touchscreen if you installed them. Use **Restore options** to return to the backed-up firmware files.

Report [installer, patch, and Snorca MultiAce slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Report upstream [MultiACE firmware issues](https://github.com/decay71/multiACE/issues) or [PAXX firmware issues](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/issues) to their maintainers.

## Larger G-code uploads for RC2

This patch-only update is for an existing Snorca Multi-Ace 19 RC2 installation on the Snapmaker U1 with **PAXX 2.2.0 rolling-1721d0f and standalone MultiACE 2.01 (6f11b089)**. It does not require a new slicer or firmware flash when that exact firmware is already installed.

On an idle printer with persistence enabled, open **Choose printer patches**, select **Compressed uploads**, apply it, and restart and verify the printer when prompted. If an older compatible compressed receiver is installed, the option shows **Update available**. The existing normal 110 MiB limit can extend up to 256 MiB of uncompressed G-code only when there is enough memory and staging storage on the printer. Both ordinary and compressed uploads are covered. Larger uploads are refused if the printer is busy or lacks capacity; print checks, spool mapping and guarded start remain in place. **Restore options** removes the optional receiver without removing the required slicer compatibility patch.

## Printer identity confirmation

Normal reconnects to the same verified printer do not ask for a new fingerprint. When your computer already trusts the printer's current connection, the installer prefers that compatible key and can reuse it; if the previously verified printer serial matches, a single confirmation is enough. If the printer has an unexpected identity that the computer has not verified, the installer asks for the physical serial and independently verified fingerprint, and identifies which detail does not match. Never accept a changed printer identity you do not recognize.

## Build from source

The desktop app uses Go 1.26.12, FLTK 1.4.5, and the embedded payloads in `src/payload`. The same source builds both x64 packages. Extract the pinned [Go toolchain](https://go.dev/dl/#go1.26.12) and set `COMPANION_GO_ROOT` to its directory. Use the Podman setup and dependency scripts under `build/` to prepare the Linux and MinGW toolchains and Go module cache.

Run `build/build.sh <dependency-dir> <build-cache-dir>` for the network-disabled final build. It checks the pinned Go version, runs `go vet` on both targets, writes both executables, and records their SHA-256 sums in `out/`.

The source for each embedded ARM touchscreen helper is in `screen-helpers/`. To rebuild the three ARM libraries, run `screen-helpers/build.sh <extracted-firmware-root>` with Clang and LLD installed. Compare the resulting files in `screen-helpers/out/` to the embedded files under `src/payload/` before packaging the installer.

The installer checks the MultiACE backend, Klipper, and Moonraker files against the selected profile before any install, restore, or installer-requested reboot. The optional direct-feed and compressed-upload patches also check their source and result hashes.
