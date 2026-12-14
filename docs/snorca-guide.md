# Snorca MultiAce guide

[Back to Snorca MultiAce](../README.md) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Install Snorca

Download [Snorca MultiAce 2.4.1-snorca.17](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.17), the paired stable build for Windows and Linux x64.

| Platform | How to start |
| --- | --- |
| Windows x64 | Run the installer, or extract the entire portable ZIP and open `SnorcaMultiAce.exe`. Install WebView2 if prompted. |
| Linux x64 | Make the AppImage executable and run it. If FUSE is unavailable, use `--appimage-extract-and-run`. |

### Previously saved printers

Builds containing automatic printer migration check your existing settings on startup. On a normal Linux installation, the old profile is `Snapmaker_Orca` under `$XDG_CONFIG_HOME` (usually `~/.config`). On Windows it is `%APPDATA%\Snapmaker_Orca`. Portable installations using a `data_dir` folder and launches using `--datadir` look for the old `Snapmaker_Orca.conf` inside that chosen folder. Keep its `user` subdirectory with it.

Open **Prepare → Printer** to find your named presets, including their saved LAN addresses. Snorca keeps your current selection and your edits. When the selection is still **Default Printer**, it can restore the previous selection. Profiles with conflicting names retain the destination copy. Import is limited to the matching preset account folder. A previous cloud login or a printer address alone does not establish a Device-tab connection. If a printer exists only in an old backup or on another computer, use the saved preset from that location.

## Printer firmware and compatibility

Installing Snorca 17 **does not flash or upgrade the printer**. The slicer connects to the Snapmaker U1 by local IP over Wi-Fi or Ethernet. The Snapmaker cloud route is not supported by this build. The standard U1 profile can be used for ordinary slicing and printing without multiACE.

| Printer setup | What to know |
| --- | --- |
| **PAXX 2.0.0 build 24 + multiACE 1.27b** | This is the documented legacy multiACE setup. For individual-tool Pressure Advance, use the [matching 1.27b companion patch](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.12-test), not a patch meant for 1.97. If the backend does not support an individual-tool selection, Snorca asks whether to calibrate all used tools or skip calibration. |
| **Compatible PAXX build 24 files + multiACE 1.97** | The [separate RC2 U1 add-on](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2) is still a **test installer**. It checks recognized firmware files. Its hand-fed multiACE route uses the active toolhead’s enabled sensor and declared material/color. A connected but empty ACE is not the same as zero ACE units. The add-on guards per-tool calibration so an unloaded or wrong active tool does not calibrate. |
| **Optional ACE touchscreen label** | Separate from the stable slicer; requires a supported **PAXX 2.0.0 build 24** touchscreen binary. Not needed for normal slicer use. |

The 1.97 RC2 add-on was tested separately with the Test 15 slicer and simulated printer setups, including zero to four ACE units. That is not a physical-print certification for Snorca 17, and it does not imply support for every PAXX or multiACE version. [See the RC2 test scope](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2#verification).

## Local connections and phone monitoring

Snorca MultiAce currently supports local LAN printer connections. Snapmaker cloud/account-based remote connections are not supported in this build. **Wi-Fi still works for a local LAN connection**; LAN does not mean an Ethernet cable is required. Add the printer by its local IP address in Home or Device.

For remote phone access, follow **[PAXX's Tailscale setup instructions](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/vpn.md)**. PAXX supports installing Tailscale directly on the printer through Firmware Config > Remote Access > VPN Provider. Complete the login steps in their guide and connect your phone to the same Tailscale network. This printer-direct method does not require a PC to stay powered on.

You can access the printer's Fluidd/Mainsail web interface from your phone browser over Tailscale. For a monitoring app, see **[PAXX's monitoring documentation](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/monitoring.md#moonraker-api-built-in-metrics)**, which lists Mobileraker and OctoApp as Moonraker clients; follow your chosen app's connection instructions as well. This provides access to the printer's interface, not a browser version of the Snorca desktop slicer.

PAXX marks VPN remote access **experimental** and warns that its CPU/memory use may affect printing; follow their performance guidance. Tailscale is optional for normal local printing. These links describe PAXX's supported route, not a claim that Snorca remote slicing, printer discovery or ACE printing over Tailscale has been tested.

## First setup on a new computer

1. Open **Help > Setup Wizard** and choose the **Snapmaker U1 four-toolhead profile**. Run the wizard yourself if it does not appear on first launch.
2. In **Home** or **Device**, add your printer by its LAN IP address, complete the printer's pairing prompt, and connect to it.
3. In the printer preset, select **multiACE** as the material system, enter that same printer IP as the multiACE address, and select the topology that matches your multiACE dashboard. Save the preset.
4. Return to **Prepare**, select that preset, and press the filament **sync** button. Check that its colours, materials and nozzle routes match the printer.
5. Turn **Auto** on if you want the list to follow the printer automatically. Auto starts off on a fresh profile. When switching printers, connect the matching printer in Home or Device as well.

Switching printers and refreshing their information is not instant. Snorca waits for the selected printer to respond, so allow a moment for the Device tab and filament list to catch up; response time varies by printer and connection.

A missing connection or an IP mismatch keeps your previous palette and explains what to correct. Existing legacy LAN pairings remain supported. Do not copy another computer's pairing credentials to make a fresh installation work.

## Filament sync

![Snorca 17 Prepare showing the current ACE slots](images/snorca-17/prepare.png)

In **Prepare**, sync the filament list from the selected printer. With **Auto** on, switching printers refreshes the list after the selected printer responds. The sidebar shows columns for synced and hand-placed slots, with unavailable slots shown as empty. An empty slot does not erase your saved project colors. After importing a 3MF, check the local printer selection, material, and which colors actually matched loaded spools.

## Print options

![Snorca 17 Print Options and Pressure Advance controls](images/snorca-17/print-options.png)

In **Preview → Print**, choose the print-area, full-bed, or no bed calibration. In the multiACE Print Options dialog, the **Tool 1** through **Tool 4** choices select the used physical toolheads for Pressure Advance. Individual tool calibration requires a compatible printer-side patch or add-on. The slicer remembers your selections.

The [RC2 U1 add-on instructions](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2) cover the supported multiACE 1.97 printer-side setup. RC2 is a separate test installer, not part of the stable slicer download. For qualifying hand-fed setups, the add-on requires an enabled filament sensor that detects filament on the active toolhead before calibration.

## Chamber heater and top cover

![The Print window on a printer with a DragonBreath: air filter and chamber heat ticked together](images/snorca-chamber-dragonbreath.png)

If your printer has a chamber heater (Panda Breath or DragonBreath), the window asks whether to heat the chamber, to what temperature, and whether to wait for it before printing. The heater switches off when the print ends.

![The Print window on a printer with a Panda Breath and the Snapmaker top cover](images/snorca-chamber-panda-top-cover.png)

With the Snapmaker top cover you also get the air filter (on when the print starts, off 1 minute after it finishes) and the exhaust fan. On a DragonBreath the filter and the heat can run together. The slicer only shows what your printer reports, and it remembers what you picked.

## Spool routing after you press Print

### Snorca 17

1. In **Preview → Print**, choose your calibration options and click **Select Filaments**. Each used filament has a list of compatible physical feeds. Two spools with the same color can be distinguished by their ACE unit and slot.
2. Select **Review Filaments**. Check the destination and each feed. **Back to Filament Selection** keeps your choices for editing. Closing the dialog or choosing **Cancel** discards the unsent job.
3. Select **Start Print** to send the file for preflight. Snorca checks that the selected spools and toolheads are still available before requesting a print. If the result is uncertain, check the printer before trying again.
4. In the started-job window, **Cancel Print** asks for confirmation before requesting a normal stop. Check the cancellation result in Snorca. If it is unconfirmed, check the printer directly. Moonraker applies cancellation to its current job, so avoid starting a replacement job while cancellation is pending.

![Snorca 17 Review Print shows physical spool assignments and swatches](images/snorca-17/review-print.png)

### Earlier releases

![After Print: multiACE started the job and shows which spool feeds which filament](images/snorca-single-filament-started.png)

Every print on a multiACE printer opens the Print window and goes through multiACE, also a job with one filament on a normally fed head. Afterwards you see which printer is printing and which spool feeds each colour. If a job cannot start, it says why in plain words.

## Optional ACE label on the printer touch screen

The optional label shows **ACE** beneath the connected toolhead on the U1 touchscreen. The slicer works without this patch.

![The U1 touchscreen showing ACE under the connected toolhead](images/snorca-touch-screen-label.png)

1. Download the [U1 add-on RC2 installer for Windows or Linux x64](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2). The release lists checksums and documents the correction for the RC1 installer’s SSH EOF error. The [earlier screen-label-only installers](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.3.2-snorca.3) are also available.
2. Start with an idle U1, SSH enabled in PAXX, the printer’s root password, and a supported **PAXX 2.0.0 build 24** touchscreen binary. The installer checks the binary before applying the label.
3. Enter the printer’s LAN address and continue with the screen-label workflow. The separate **Install or restore per-tool Pressure Advance instead** option changes calibration support.
4. Sign in and follow the compatibility and installation prompts. If the installer offers to enable persistent system changes, read its reboot and Wi-Fi instructions first. To undo the label, return to the screen-label workflow and choose **Remove the label**.

The earlier standalone installer shows the label workflow below.

<img src="images/snorca-label-installer-step1.png" alt="Standalone installer discovers an idle U1" width="300"> <img src="images/snorca-label-installer-step3.png" alt="Standalone installer offers to install the label" width="300">

## Source and builds

This repository holds the full source: upstream FOrcaSlicer v2.3.2-fos.8.6.8 (commit `0b1f80cd22793785d8ae5c4296d2fe4a9248bd21` of [jiyang1018/FOrcaSlicer](https://github.com/jiyang1018/FOrcaSlicer)) with the Snorca MultiAce changes on top, merged with [Snapmaker Orca](https://github.com/Snapmaker/OrcaSlicer) v2.4.1 (commit `bac6fd5c1e1c23ddf057cf6471ba4ed7ed621c4c`, full history). The upstream build instructions are in [README-FOrcaSlicer-upstream.md](../README-FOrcaSlicer-upstream.md). The platform build workflows are in `.github/workflows/`. They support manual runs; Windows also runs when its workflow file changes on the `ci-windows-macos` branch. Mac can reuse exact dependency caches so each architecture can start independently.

The [RC2 installer source and build instructions](https://github.com/Mnemonic3D/Snorca-MultiAce/tree/u1-addon-multiace-1.97-rc2/ace-label-installer) cover both the touchscreen label and per-tool calibration workflows.
