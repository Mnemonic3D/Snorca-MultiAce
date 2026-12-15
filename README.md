# Snorca MultiAce

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca MultiAce 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17) for Windows and Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`.

### What's new in Snorca 17

[Read the Snorca 17 release notes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17) for changes and firmware compatibility.

![Snorca 17 Prepare with printer and filament controls](docs/images/snorca-17/prepare.png)

### Version 18 downloads

The Snorca MultiAce 18 and Patch Installer 18 Companion downloads were withdrawn.

**Mnemonic3D support.** Report [installer, patch, and Snorca MultiAce slicer fork bugs](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml) to Mnemonic3D. Include the release or installer name. Older Windows packages from this repository use the filename `FOrcaSlicer.exe`.

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's MultiACE setup. Previously paired printers can reconnect from their saved LAN address when selected in Prepare.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca MultiAce is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).
