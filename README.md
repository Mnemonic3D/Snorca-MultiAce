# Snorca Multi-Ace

**English** | [简体中文](README.zh_CN.md)

**By Mnemonic3D.** A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Snorca Multi-Ace 18 RC2 installation guide (older screenshots)](docs/installation-18.md)

[Features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable slicer — Snorca Multi-Ace 18

[Download the latest stable slicer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/latest) for Windows and Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`.

[Changes since Snorca Multi-Ace 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#changes) · [Bug fixes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#bug-fixes)

## Printer firmware and patches

[Download Patch Installer 19 (Windows or Linux x64)](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-19) · [Windows x64 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/download/patch-installer-19/Snorca-U1-Patch-Installer-19-windows-x64.exe) · [Linux x64 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/download/patch-installer-19/Snorca-U1-Patch-Installer-19-linux-x64)

Choose **Firmware upgrade** to download one verified image containing PAXX 2.2.0 and MultiACE 2.01. [Check supported starting versions](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-19#required-starting-versions).

## Optional slicer beta

[Download Snorca Multi-Ace 19 RC1-r1 (beta)](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc1-r1) for Windows and Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

This is a slicer-only beta. It includes the integrated Device Canvas for compatible MultiACE printers. Compatible with existing Patch Installer 18 patches on the tested setup; no new touchscreen patch is included or required for this slicer beta.

Touch interface RC1 coming soon.

[Join beta testing and report issues](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/10).

## Snorca Multi-Ace 18 features

[View all features and full UI screenshots](docs/snorca-guide.md).

**Mnemonic3D support.** Report [installer, patch, and Snorca Multi-Ace slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Include the release or installer name. Older Windows packages from this repository use the filename `FOrcaSlicer.exe`.

Snorca Multi-Ace is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, [FOrcaSlicer (jiyang1018)](https://github.com/jiyang1018/FOrcaSlicer), multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).

## Acknowledgements

A special thank-you to the creators and contributors who made Snorca Multi-Ace possible.

- **[Dragg (Dragg30000)](https://github.com/Dragg30000/munch-3mf)** — creator of Munch-3MF (formerly Mange-3MF), the converter behind our Munch-3MF integration.
- **[paxx12 and contributors](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware)** — Snapmaker U1 Extended Firmware.
- **[decay71 and the multiACE contributors](https://github.com/decay71/multiACE)** — multiACE+ development and ongoing support.
- **[BlackFrogKok](https://github.com/BlackFrogKok/SnapAce)** — creator of the original SnapACE integration that laid the foundation for multiACE.
- **[Snapmaker](https://github.com/Snapmaker/OrcaSlicer)** — the U1, its firmware and Snapmaker Orca.

Without their hard work, this would have never come to fruition.

— Mnemonic3D
