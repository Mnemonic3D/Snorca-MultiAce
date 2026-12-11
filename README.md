# Snorca MultiAce

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca MultiAce 2.4.1-snorca.17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17) for Windows or Linux x64. Under **Assets**, choose the Windows installer, Windows portable ZIP, or Linux AppImage.

- **Windows:** Run the installer, or extract the portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux:** Make the AppImage executable and run it. If FUSE is unavailable, run it with `--appimage-extract-and-run`.

## What's new in Snorca 17

- **Blue and slate, with rounded corners.** Prepare, sliced Preview and the print dialogs share blue controls and tighter corners. Review Print shows spool swatches instead of hex codes.
- **Review spools before starting.** Choose the physical spools, check the job and go back if anything is wrong. Once the printer confirms the start, **Cancel Print** requests cancellation.
- **Empty ACE slots look empty.** Prepare no longer paints unavailable slots with old spool colors. Saved project colors stay intact.
- **More reliable filament assignment.** A synced filament keeps its original slot when it still holds a matching spool, even if another spool looks the same. Changing a whole object's filament clears stale part-level assignments without removing modifier settings.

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

## Earlier changes in Test 12

- **Updated Snorca colours and round filament swatches.** The toolbar, tabs, sidebar, and Print dialog use the blue-grey and teal palette. Light swatches have a clean round outline.
- **Pressure Advance by toolhead.** In **Preview → Print**, check **Tool 1** through **Tool 4** to pick which toolheads to calibrate. Snorca calibrates the selected heads used by the plate. Individual selection requires the [companion multiACE 1.27b patch](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.12-test).
- **Linux fixes.** Opening a model from the file manager uses the existing Snorca instance. Mixed-material checks account for filaments used on the plate.

<p>
  <a href="docs/images/snorca-12-filament-swatches.png"><img src="docs/images/snorca-12-filament-swatches.png" width="44%" alt="Prepare sidebar with round filament swatches and an outlined white swatch"></a>
  <a href="docs/images/snorca-12-pressure-advance.png"><img src="docs/images/snorca-12-pressure-advance.png" width="44%" alt="Print dialog with bed calibration choices and Pressure Advance checkboxes for Tool 1 through Tool 4"></a>
</p>

## Set up your U1

1. Choose the **Snapmaker U1 four-toolhead profile** in **Help → Setup Wizard**.
2. In **Home** or **Device**, connect to the printer by its local IP. Wi-Fi and Ethernet both work on the local network.
3. In the printer preset, select **multiACE**, enter that same IP, and choose the mode that matches the printer's multiACE setup.
4. In **Prepare**, click **Sync** to read the loaded spools. Turn on **Auto** to refresh the list when switching printers.

The [setup and features guide](docs/snorca-guide.md) covers [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [multiACE](https://github.com/decay71/multiACE), Tailscale phone monitoring, chamber and top-cover controls, and the optional touch-screen label.

Snorca MultiAce is maintained by Mnemonic3D and builds on OrcaSlicer, Snapmaker Orca, FOrcaSlicer, multiACE, and PAXX extended firmware. [Watch the tour](https://youtu.be/1fYa3H8Mst8).
