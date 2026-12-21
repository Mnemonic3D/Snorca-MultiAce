# Snorca Multi-Ace

**By Mnemonic3D.** A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

**[Step-by-Step Installation Guide](docs/installation-18.md)** — Follow the screenshots to set up multiACE, Snorca Multi-Ace 18 and Patch Installer 18 Companion.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca Multi-Ace 18](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1) for Windows and Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`.

[Changes since Snorca Multi-Ace 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#changes) · [Bug fixes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#bug-fixes)

## Snorca Multi-Ace 18 features

[![Feature comparison between stock Snapmaker OrcaSlicer 2.4.1 and Snorca Multi-Ace 18, including per-tool Pressure Advance, bed calibration, physical ACE slots, automatic LAN reconnect, Munch-3MF, and slicing tools](docs/images/snorca-18-homepage/feature-comparison.png)](docs/images/snorca-18-homepage/feature-comparison.png)

The Windows Munch-3MF package checks mentioned in the comparison are complete.

### Print options and live progress

Choose bed calibration, individual toolheads for Pressure Advance with the compatible Companion patch, and available chamber settings. The Sending print window shows preparation, elapsed time, and printer-reported progress.

<img src="docs/images/snorca-18-homepage/print-options.png" width="430" alt="Print Options with bed calibration, Pressure Advance for tools 1–4, chamber settings, and Start Print"> <img src="docs/images/snorca-18-homepage/sending-print.png" width="360" alt="Sending print window with preparation progress and elapsed time">

### Saved printers and Munch-3MF

Selecting a saved LAN printer in Prepare connects automatically. Each printer keeps its own synced filament list. Open **Details** for long status messages. The **Munch-3MF** tab next to **Project** lets you choose a target printer, review material assignments, and convert an unsliced 3MF on Windows and Linux. The Windows installer and portable ZIP bundle the conversion runtime. On Linux, install Python 3 and Bubblewrap.

<img src="docs/images/snorca-18-homepage/printer-details.png" width="480" alt="Scrollable printer status details after a simulated filament sync timeout">

### Patch Installer 18 Companion

[Download Patch Installer 18 Companion](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion.1) for Windows or Linux x64.

The required compatibility patch enables per-tool Pressure Advance and cancellation of the submitted job. Faster direct-feed preparation, compressed uploads, and touchscreen ACE labels are optional on supported printers.

<img src="docs/images/snorca-18-homepage/companion-help.png" width="520" alt="Companion Help with separate issue links for the installer, MultiACE firmware, and PAXX firmware">

**Mnemonic3D support.** Report [installer, patch, and Snorca Multi-Ace slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Include the release or installer name. Older Windows packages from this repository use the filename `FOrcaSlicer.exe`.

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's MultiACE setup. In version 18, selecting a previously paired printer in Prepare automatically connects to its saved LAN address.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca Multi-Ace is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).

## Acknowledgements

A special thank-you to the creators and contributors who made Snorca Multi-Ace possible.

- **[Dragg (Dragg30000)](https://github.com/Dragg30000/munch-3mf)** — creator of Munch-3MF (formerly Mange-3MF), the converter behind our Munch-3MF integration.
- **[paxx12 and contributors](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware)** — Snapmaker U1 Extended Firmware.
- **[decay71 and the multiACE contributors](https://github.com/decay71/multiACE)** — multiACE+ development and ongoing support.
- **[BlackFrogKok](https://github.com/BlackFrogKok/SnapAce)** — creator of the original SnapACE integration that laid the foundation for multiACE.
- **[Snapmaker](https://github.com/Snapmaker/OrcaSlicer)** — the U1, its firmware and Snapmaker Orca.

Without their hard work, this would have never come to fruition.

— Mnemonic3D
