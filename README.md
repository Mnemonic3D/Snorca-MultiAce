# Snorca MultiAce

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download OrcaSlicer 18 — Snorca MultiAce](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18) for Windows and Linux x64. Choose the Windows installer, Windows portable ZIP, or Linux AppImage under **Assets**.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`.

[See what changed since 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18#changes) · [Bug fixes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18#bug-fixes) · [Stable 17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17)

![The Munch-3MF tab and native printer selector in OrcaSlicer 18, using test profiles](docs/images/snorca-18/snorca-18-munch-3mf.png)

The **Munch-3MF** tab is available in the Linux AppImage. Conversion requires Python 3 and Bubblewrap on the host. The Windows packages have the regular 3MF open and import features.

### Patch Installer 18 Companion

[Download the Companion for Windows or Linux x64](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion) for an idle Snapmaker U1 with recognized MultiACE 1.97 or 2.00 and matching PAXX firmware. The installer applies Snorca's required printer compatibility patch and offers three optional features: faster direct-feed preparation, compressed uploads, and touchscreen ACE labels. The slicer download leaves printer firmware as it is.

**Snorca support.** Older Windows packages from this repository use the filename `FOrcaSlicer.exe`. If you downloaded the package here, report issues to [Mnemonic3D’s Snorca MultiAce issue tracker](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) and include the release or installer name.

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's MultiACE setup. Previously paired printers can reconnect from their saved LAN address when selected in Prepare.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca MultiAce is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).
