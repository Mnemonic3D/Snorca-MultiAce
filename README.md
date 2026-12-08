# Snorca MultiAce

A community slicer for the **Snapmaker U1** with **multiACE**. Sync the loaded spools in Prepare, choose your print options, and see which spools the job will use.

[Setup and features](docs/snorca-guide.md) · [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Stable release

[Download Snorca MultiAce slicer 2.4.1-snorca.2 for Windows and Linux x64](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.2). Both platforms use the same slicer version, based on Snapmaker Orca 2.4.1. Under **Assets**, choose the Windows installer or portable ZIP, or the Linux archive.

For ACE printing, the [setup guide for this release](https://github.com/Mnemonic3D/Snorca-MultiAce/blob/v2.4.1-snorca.2/README.md) lists a Snapmaker U1 running **PAXX extended firmware 2.0.0 build 24** with the **multiACE 1.27b** add-on.

## Test releases

[Download Test 16 for Windows or Linux x64](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.16-test). Before printing through multiACE, choose the physical spool for each filament. **Back to Filament Selection** lets you change your choices. **Start Print** sends the file. If the printer confirms that the job started, **Cancel Print** requests a normal cancellation.

- **Windows.** Run the installer or extract the entire portable ZIP and open `SnorcaMultiAce.exe`.
- **Linux.** Extract the archive and run `AppRun`.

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
