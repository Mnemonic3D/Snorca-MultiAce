# Snorca MultiAce guide

[Back to Snorca MultiAce](../README.md) · [Stable release history](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Afalse&expanded=true) · [Test releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases?q=prerelease%3Atrue&expanded=true)

## Install Snorca

Choose one slicer version for your computer. Both releases below have matching Windows and Linux x64 downloads.

| Slicer download | Windows x64 | Linux x64 |
| --- | --- | --- |
| [Stable 2.4.1-snorca.2](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.2) | Run the installer, or extract the entire portable ZIP and open `FOrcaSlicer.exe`. | Extract the archive and run `AppRun`. |
| [Test 16 (prerelease)](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.16-test) | Run the installer, or extract the portable ZIP into a fresh folder and open `SnorcaMultiAce.exe`. | Extract the archive and run `AppRun`. |

On Windows, the unsigned installer may show an unknown-publisher warning. Install WebView2 if prompted.

For ACE printing, the stable slicer documents a **Snapmaker U1**, [PAXX extended firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) **2.0.0 build 24**, and [multiACE](https://github.com/decay71/multiACE) **1.27b**. Install the printer firmware separately. The U1 profile also supports ordinary printing without multiACE. For per-tool calibration with Tests 15 and 16 on multiACE 1.97, see [Print options](#print-options).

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

A missing connection or an IP mismatch keeps your previous palette and explains what to correct. The [stable .2 release notes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.2) also document a Windows connection warning that can appear even when the addresses match. Existing legacy LAN pairings remain supported. Do not copy another computer's pairing credentials to make a fresh installation work.

## Filament sync

![Test 12 Prepare sidebar with round filament swatches](images/snorca-12-filament-swatches.png)

The screenshot shows the Test 12 sidebar. The list refreshes from the selected printer. With **Auto** on, switching printers refreshes the list on its own. In stable .2, when a filament is unavailable, Snorca can move the affected objects to the closest colour of the same material and report what moved. Use **Edit → Undo** to restore the previous assignments and list.

## Print options

![Stable-style Print window with bed calibration choices and one flow calibration checkbox](images/snorca-print-options.png)

The print dialog offers print-area, full-bed, or no bed calibration. In stable .2, use the single flow calibration checkbox. In Tests 12, 14, 15 and 16, **Preview → Print** lets you select **Tool 1** through **Tool 4** for Pressure Advance. Calibration applies to the selected physical toolheads used by the sliced plate. The slicer remembers your choices.

![Released Windows Test 15 slicer with Tool 1 selected, running under Wine](images/snorca-test15-print-options.png)

For the .12-test slicer on a matching multiACE 1.27b backend, use the [1.27b companion patch](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.12-test). With Tests 15 and 16 on multiACE 1.97, use the [RC2 U1 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc2). Start with an idle U1, SSH enabled and persistent system changes enabled. RC2 recognizes supported normal and ACE mode-switch files, including the earlier RC1 update. After it stages the files, reboot and sign in again to confirm activation.

With no ACE units attached, the multiACE route can match directly loaded toolheads with a declared material and color. The add-on checks that the active toolhead’s sensor is enabled and detects filament before running calibration. A missing or disabled sensor prevents calibration. Physical printing on the tester’s machine remains unverified.

## Chamber heater and top cover

![The Print window on a printer with a DragonBreath: air filter and chamber heat ticked together](images/snorca-chamber-dragonbreath.png)

If your printer has a chamber heater (Panda Breath or DragonBreath), the window asks whether to heat the chamber, to what temperature, and whether to wait for it before printing. The heater switches off when the print ends.

![The Print window on a printer with a Panda Breath and the Snapmaker top cover](images/snorca-chamber-panda-top-cover.png)

With the Snapmaker top cover you also get the air filter (on when the print starts, off 1 minute after it finishes) and the exhaust fan. On a DragonBreath the filter and the heat can run together. The slicer only shows what your printer reports, and it remembers what you picked.

## Spool routing after you press Print

### Test 16

1. In **Preview → Print**, choose your calibration options and click **Select Filaments**. Each used filament has a list of compatible physical feeds. Two spools with the same color can be distinguished by their ACE unit and slot.
2. Select **Review Filaments**. Check the destination and each feed. **Back to Filament Selection** keeps your choices for editing. Closing the dialog or choosing **Cancel** discards the unsent job.
3. Select **Start Print** to send the file for preflight. Snorca checks that the selected spools and toolheads are still available before requesting a print. If the result is uncertain, check the printer before trying again.
4. In the started-job window, **Cancel Print** asks for confirmation before requesting a normal stop. Check the cancellation result in Snorca. If it is unconfirmed, check the printer directly. Moonraker applies cancellation to its current job, so avoid starting a replacement job while cancellation is pending.

![Test 16 on Linux showing ACE 1, slot 2 selected for the first filament](images/snorca-test16-filament-selection.png)

![Test 16 on Linux showing the physical spool, Back to Filament Selection, and Start Print](images/snorca-test16-review-print.png)

![Test 16 on Linux asking whether to cancel the simulated print](images/snorca-test16-cancel-confirmation.png)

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
