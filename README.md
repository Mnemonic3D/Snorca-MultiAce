# Snorca Multi-Ace

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca Multi-Ace 18](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1) for Windows or Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`.

<a id="whats-new-in-snorca-17"></a>

[Changes since 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#changes) · [Bug fixes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1#bug-fixes)

## Snorca Multi-Ace 18 RC2

The **Device** tab includes separate Snapmaker, Fluidd and MultiACE views. Fluidd and MultiACE open the corresponding printer-hosted dashboards without embedding the MultiACE interface as a Fluidd camera.

The **Munch-3MF** tab is available on Windows and Linux. It preserves standard 3MF part and face colors through conversion and slicing. The Windows installer and portable ZIP bundle the conversion runtime. On Linux, conversion requires Python 3 and Bubblewrap on the host.

### Patch Installer 18 Companion

[Download Patch Installer 18 Companion](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion.1) for Windows or Linux x64. Mnemonic3D’s installer supports an idle Snapmaker U1 with recognized MultiACE 1.97 or 2.00 and matching PAXX firmware. Its required compatibility patch enables per-tool Pressure Advance and job-scoped cancellation. Faster direct-feed preparation, compressed uploads, and touchscreen ACE labels are optional.

**Mnemonic3D support.** Report [installer, patch, and Snorca Multi-Ace slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Include the release or installer name. Older Windows packages from this repository use the filename `FOrcaSlicer.exe`.

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's MultiACE setup. Previously paired printers can reconnect from their saved LAN address when selected in Prepare.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca Multi-Ace is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).
