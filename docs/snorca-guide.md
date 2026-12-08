# Snorca MultiAce guide

[Back to Snorca MultiAce](../README.md)

## Install Snorca

Choose the package for your system from [Releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases).

- **Linux x64.** Extract the archive and run `AppRun`.
- **Windows x64.** Run the installer or extract the entire portable ZIP and open `FOrcaSlicer.exe`. If prompted, install WebView2. The installer is unsigned, so Windows may show an unknown publisher warning.

For multiACE features, follow the [PAXX firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) and [multiACE](https://github.com/decay71/multiACE) installation guides. Check the Snorca release notes for version requirements. The U1 profile also supports regular printing without multiACE.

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

![Prepare sidebar with round filament swatches](images/snorca-12-filament-swatches.png)

The list refreshes from the selected printer. With **Auto** on, switching printers refreshes the list on its own. When a filament is unavailable, Snorca can move the affected objects to the closest colour of the same material and report what moved. Use **Edit → Undo** to restore the previous assignments and list.

## Print options

![Print dialog with bed calibration choices and Pressure Advance checkboxes for Tool 1 through Tool 4](images/snorca-12-pressure-advance.png)

The print dialog offers print-area, full-bed, or no bed calibration. The .12-test dialog also lets you select **Tool 1** through **Tool 4** for Pressure Advance. Calibration applies to the selected physical toolheads used by the sliced plate. The slicer remembers your choices.

For the .12-test slicer on a matching multiACE 1.27b backend, use the [1.27b companion patch](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.12-test). For Test 14 or Test 15 on multiACE 1.97, use the [U1 add-on RC1 installer](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/u1-addon-multiace-1.97-rc1) and follow its activation checks before selecting individual tools. The release notes describe the supported files, the verification performed and a reported installer EOF error. When per-tool calibration is unavailable, select all four for automatic calibration or clear all four to skip it.

## Chamber heater and top cover

![The Print window on a printer with a DragonBreath: air filter and chamber heat ticked together](images/snorca-chamber-dragonbreath.png)

If your printer has a chamber heater (Panda Breath or DragonBreath), the window asks whether to heat the chamber, to what temperature, and whether to wait for it before printing. The heater switches off when the print ends.

![The Print window on a printer with a Panda Breath and the Snapmaker top cover](images/snorca-chamber-panda-top-cover.png)

With the Snapmaker top cover you also get the air filter (on when the print starts, off 1 minute after it finishes) and the exhaust fan. On a DragonBreath the filter and the heat can run together. The slicer only shows what your printer reports, and it remembers what you picked.

## Spool routing after you press Print

![After Print: multiACE started the job and shows which spool feeds which filament](images/snorca-single-filament-started.png)

Every print on a multiACE printer opens the Print window and goes through multiACE, also a job with one filament on a normally fed head. Afterwards you see which printer is printing and which spool feeds each colour. If a job cannot start, it says why in plain words.

## Optional ACE label on the printer touch screen

![The printer's touch screen showing ACE under the toolhead that has an ACE connected](images/snorca-touch-screen-label.png)

A small separate patch for the printer. Experimental. The slicer works without it.

Download the experimental label installer for Windows or Linux from [Releases](https://github.com/Mnemonic3D/Snorca-MultiAce/releases), start it, enter the printer IP, and follow the sign-in and install steps.

<img src="images/snorca-label-installer-step1.png" alt="Installer step 1: Snapmaker U1 found, printer is idle, click Next" width="300"> <img src="images/snorca-label-installer-step3.png" alt="Installer step 3: install the label" width="300">

- It checks that the printer is a U1, is idle and runs the right firmware before it changes anything.
- If the printer does not keep system changes yet, it tells you, unlocks it for you and waits while the printer reboots.
- It copies the two label files, checks them and asks before it reboots the printer.
- "Remove the label" takes it off again.
- Your printer password is used for the sign-in only. It is not saved and goes nowhere but your printer.

You need SSH switched on in the PAXX extended firmware settings and the printer's root password.

## Source and builds

This repository holds the full source: upstream FOrcaSlicer v2.3.2-fos.8.6.8 (commit `0b1f80cd22793785d8ae5c4296d2fe4a9248bd21` of [jiyang1018/FOrcaSlicer](https://github.com/jiyang1018/FOrcaSlicer)) with the Snorca MultiAce changes on top, merged with [Snapmaker Orca](https://github.com/Snapmaker/OrcaSlicer) v2.4.1 (commit `bac6fd5c1e1c23ddf057cf6471ba4ed7ed621c4c`, full history). The upstream build instructions are in [README-FOrcaSlicer-upstream.md](../README-FOrcaSlicer-upstream.md). The platform build workflows are in `.github/workflows/`. They support manual runs; Windows also runs when its workflow file changes on the `ci-windows-macos` branch. Mac can reuse exact dependency caches so each architecture can start independently.

The touch-screen label installer is in [`ace-label-installer/`](../ace-label-installer/): Go with an FLTK window, built by the scripts in its `build/` folder.
