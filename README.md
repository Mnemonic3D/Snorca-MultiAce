# Snorca MultiAce

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca MultiAce 2.4.1-snorca.17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17) for Windows or Linux x64. Under **Assets**, choose the Windows installer, Windows portable ZIP, or Linux AppImage.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, run it with `--appimage-extract-and-run`.

## What's new in Snorca 17

- **Updated Prepare, sliced Preview, and print dialogs.** Blue controls, lighter slate panels, rounded corners, and actual spool color swatches instead of hex codes.
- **See all your ACE units and slots.** Prepare includes synced and hand-placed slots; empty slots no longer look like loaded spools.
- **Keep imported 3MF colors and spool assignments.** Retain your local U1 and project palette, match compatible loaded spools, preserve a synced spool’s slot when it still matches, and apply whole-object filament changes without clearing modifier settings.
- **Check the spools before sending.** Choose the physical feeds, review them, go back to fix a choice, and request a normal cancellation once the printer confirms the job started.
- **Pressure Advance by toolhead.** Select the used toolheads to calibrate with a compatible printer-side add-on. Firmware and the add-on are separate from the slicer.
- **Windows and Linux stable packages.** Windows uses `SnorcaMultiAce.exe` with installer and portable options. Linux gets an AppImage, and models opened from Files reuse the running slicer.

- **Printer compatibility.** The stable slicer uses local LAN. The documented legacy setup is PAXX 2.0.0 build 24 with multiACE 1.27b; the separate RC2 add-on covers supported 1.97 configurations. See the [firmware and multiACE compatibility table](docs/snorca-guide.md#printer-firmware-and-compatibility).

See the [full changes from the previous stable builds](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17#whats-new-in-snorca-17).

| Prepare | Sliced Preview |
| --- | --- |
| [![Prepare with rounded panels and empty ACE slots](docs/images/snorca-17/prepare.png)](docs/images/snorca-17/prepare.png) | [![Sliced Preview with blue controls and slate panels](docs/images/snorca-17/preview.png)](docs/images/snorca-17/preview.png) |

| Print Options | Review Print |
| --- | --- |
| [![Blue Print Options with rounded corners](docs/images/snorca-17/print-options.png)](docs/images/snorca-17/print-options.png) | [![Review Print with visible spool swatches](docs/images/snorca-17/review-print.png)](docs/images/snorca-17/review-print.png) |

Screenshots are from the Linux desktop app with a simulated U1, not a physical print.

### Printer screen patch and Pressure Advance add-on (RC2)

**RC2 is the test installer for the U1 printer.** It adds per-tool Pressure Advance and supports hand-fed prints through multiACE 1.97 when no ACE units are connected. Calibration requires an enabled filament sensor reporting filament on the active toolhead. The optional touchscreen label requires a supported PAXX 2.0.0 build 24 GUI. [Windows x64 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/download/u1-addon-multiace-1.97-rc2/Snorca_U1_Addon_Installer_multiACE-1.97_RC2_windows-x64.exe) · [Linux x64 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/download/u1-addon-multiace-1.97-rc2/Snorca_U1_Addon_Installer_multiACE-1.97_RC2_linux-x64) · [RC2 setup instructions and checksums](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2).

The earlier [screen-label-only installers](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.3.2-snorca.3) are also available under Assets. Look for `ACE-screen-label-installer` in the filename.

**Snorca support.** Older Windows packages from this repository use the filename `FOrcaSlicer.exe`. If you downloaded the package here, report issues to [Mnemonic3D’s Snorca MultiAce issue tracker](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) and include the release or installer name.

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's multiACE setup.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca MultiAce is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).
