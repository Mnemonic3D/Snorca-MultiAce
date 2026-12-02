# Snorca MultiAce

**A custom fork of the Snapmaker Orca slicer, for the Snapmaker U1 with the multiACE add-on.**

It makes ACE colour printing on the U1 simple: pick your printer, the slicer reads what is loaded, and Print does the rest.

> **This is a community fork by Mnemonic3D.** It is not made or supported by Snapmaker, OrcaSlicer, FOrcaSlicer or the multiACE project. It is a test release: free, open source, use at your own risk.

**[Download (Linux and Windows)](https://github.com/Mnemonic3D/Snorca-MultiAce/releases)** · **[Watch the 2½-minute tour](https://youtu.be/1fYa3H8Mst8)** · **[Report a problem](https://github.com/Mnemonic3D/Snorca-MultiAce/issues)**

**Get the updates as they come:** star and watch this repository, and follow and like [Mnemonic ThreeDs on Facebook](https://www.facebook.com/profile.php?id=61565356706003) and [Mnemonic3D on YouTube](https://youtube.com/@Mnemonic3D).

> **New, 16 November: 2.4.1-snorca.2 (Windows and Linux).** The Windows installer and portable ZIP are now available. Fixes fresh-profile filament sync and missing Windows portable web files, keeps the older Auto preference, and fixes Linux launching from folders with spaces. Windows Home and Prepare passed clean-profile startup checks; the author also checked Linux on his setup. Switching printers takes a moment while the printer responds. [Download and release notes](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.2)

---

For issues with Snorca MultiAce, [report them to Mnemonic3D](https://github.com/Mnemonic3D/Snorca-MultiAce/issues).

## What it does

### 1. Pick your printer. The filament list fills itself in.

![The filament panel: pick a printer, press sync, and the list shows exactly what is loaded](docs/images/snorca-filament-panel.png)

No more building the list by hand, and no rows left over from your other printers.

### 2. Press Print. Choose bed and flow calibration in one window.

![The window that opens when you press Print: bed calibration and flow calibration](docs/images/snorca-print-options.png)

Print area only, full bed, or no bed calibration. Flow calibration on or off. It remembers what you picked.

### 3. Chamber heater and top cover in the same window.

![The Print window on a printer with a DragonBreath: air filter and chamber heat ticked together](docs/images/snorca-chamber-dragonbreath.png)

If your printer has a chamber heater (Panda Breath or DragonBreath), the window asks whether to heat the chamber, to what temperature, and whether to wait for it before printing. The heater switches off when the print ends.

![The Print window on a printer with a Panda Breath and the Snapmaker top cover](docs/images/snorca-chamber-panda-top-cover.png)

With the Snapmaker top cover you also get the air filter (on when the print starts, off 1 minute after it finishes) and the exhaust fan. On a DragonBreath the filter and the heat can run together. The slicer only shows what your printer reports, and it remembers what you picked.

### 4. The filament list keeps up by itself.

With Auto sync on, switching printers refreshes the list on its own. If your objects use a filament the new printer does not have, they move to the same material in the closest colour, and one line tells you what moved. Edit > Undo puts the objects and the list back.

### 5. A clear answer after you press Print, on every print.

![After Print: multiACE started the job and shows which spool feeds which filament](docs/images/snorca-single-filament-started.png)

Every print on a multiACE printer opens the Print window and goes through multiACE, also a job with one filament on a normally fed head. Afterwards you see which printer is printing and which spool feeds each colour. If a job cannot start, it says why in plain words.

### 6. Optional: "ACE" on the printer's touch screen.

![The printer's touch screen showing ACE under the toolhead that has an ACE connected](docs/images/snorca-touch-screen-label.png)

A small separate patch for the printer. Experimental. The slicer works without it.

**New: an installer with a window.** No firmware update and no command line. Download the installer for Windows or Linux, start it, type your printer's IP address and follow three steps: find your printer, sign in, install.

<img src="docs/images/snorca-label-installer-step1.png" alt="Installer step 1: Snapmaker U1 found, printer is idle, click Next" width="300"> <img src="docs/images/snorca-label-installer-step3.png" alt="Installer step 3: install the label" width="300">

- It checks that the printer is a U1, is idle and runs the right firmware before it changes anything.
- If the printer does not keep system changes yet, it tells you, unlocks it for you and waits while the printer reboots.
- It copies the two label files, checks them and asks before it reboots the printer.
- "Remove the label" takes it off again.
- Your printer password is used for the sign-in only. It is not saved and goes nowhere but your printer.

You need SSH switched on in the PAXX extended firmware settings and the printer's root password.

---

## What you need

| | |
|---|---|
| **Printer** | Snapmaker U1 |
| **Printer firmware** | [PAXX extended firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) 2.0.0, build 24 |
| **multiACE add-on** | [multiACE](https://github.com/decay71/multiACE) 1.27b |

Those two projects are made by other people; follow their instructions to install them. Without multiACE the slicer still works and prints the normal way.

## Download

Get the files from the **[Releases page](https://github.com/Mnemonic3D/Snorca-MultiAce/releases)**.

**Newest: [2.4.1-snorca.2](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.2)** (Windows and Linux, built on Snapmaker Orca 2.4.1, includes the fresh-install and packaging fixes).

| System | What to download |
|---|---|
| **Linux** (64-bit) | The `Snorca-MultiAce-2.4.1-snorca.2-linux-x86_64.tar.xz` file from the newest release. Unpack it and run `AppRun`. It uses the same settings folder as snorca.3; back it up first. |
| **Windows** (64-bit) | The `Snorca_MultiAce_Windows_Installer_V2.4.1-snorca.2.exe` or `Snorca_MultiAce_Windows_Portable_V2.4.1-snorca.2.zip` from the newest release. Extract the entire ZIP before starting `SnorcaMultiAce.exe` (older Snorca packages used `FOrcaSlicer.exe`). Back up your settings first. Windows shows an "unknown publisher" warning; allow WebView2 installation if the app prompts for it. |
| **Mac** | [Apple Silicon and Intel builds](https://github.com/Mnemonic3D/Snorca-MultiAce/actions/workflows/build_macos.yml) are being built and checked. Downloads are not ready yet; these builds will be ad-hoc signed, without Apple notarization. |
| **Touch-screen label installer** (optional) | Windows: the `...ACE-screen-label-installer-EXPERIMENTAL-windows-x64.exe` file. Linux: the `...ACE-screen-label-installer-EXPERIMENTAL-linux-x64` file; make it executable (`chmod +x`) and run it. One file, nothing to install on your PC. Windows shows an "unknown publisher" warning. |

## Local connections and phone monitoring

Snorca MultiAce currently supports local LAN printer connections. Snapmaker cloud/account-based remote connections are not supported in this build. **Wi-Fi still works for a local LAN connection**; LAN does not mean an Ethernet cable is required. Add the printer by its local IP address in Home or Device.

For remote phone access, follow **[PAXX's Tailscale setup instructions](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/vpn.md)**. PAXX supports installing Tailscale directly on the printer through Firmware Config > Remote Access > VPN Provider. Complete the login steps in their guide and connect your phone to the same Tailscale network. This printer-direct method does not require a PC to stay powered on.

You can access the printer's Fluidd/Mainsail web interface from your phone browser over Tailscale. For a monitoring app, see **[PAXX's monitoring documentation](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/blob/develop/docs/monitoring.md#moonraker-api-built-in-metrics)**, which lists Mobileraker and OctoApp as Moonraker clients; follow your chosen app's connection instructions as well. This provides access to the printer's interface, not a browser version of the Snorca desktop slicer.

PAXX marks VPN remote access **experimental** and warns that its CPU/memory use may affect printing; follow their performance guidance. Tailscale is optional for normal local printing. These links describe PAXX's supported route, not a claim that Snorca remote slicing, printer discovery or ACE printing over Tailscale has been tested.

## First setup on a new computer

1. Open **Help > Setup Wizard** and choose the **Snapmaker U1 four-toolhead profile**. Run the wizard yourself if it does not appear on first launch.
2. In **Home** or **Device**, add your printer by its LAN IP address, complete the printer's pairing prompt, and connect to it.
3. In the printer preset, select **multiACE** as the material system, enter that same printer IP as the multiACE address, and select the **head** topology for the usual U1 setup. Save the preset.
4. Return to **Prepare**, select that preset, and press the filament **sync** button. Check that its colours, materials and nozzle routes match the printer.
5. Turn **Auto** on if you want the list to follow the printer automatically. Auto starts off on a fresh profile. When switching printers, connect the matching printer in Home or Device as well.

Switching printers and refreshing their information is not instant. Snorca waits for the selected printer to respond, so allow a moment for the Device tab and filament list to catch up; response time varies by printer and connection.

A missing connection or an IP mismatch keeps your previous palette and explains what to correct. Existing legacy LAN pairings remain supported. Do not copy another computer's pairing credentials to make a fresh installation work.

## Where it stands

- **2.4.1-snorca.2** was built and tested with an empty profile on Linux, and the author confirmed it works on his Linux setup. The Windows installer and portable ZIP passed empty-profile Home and Prepare startup checks on fresh Windows Server 2022 GitHub runners; packaged web assets and checksums were verified. Physical printer testing on Windows 10/11 remains unverified. Mac builds are in progress; no Mac binary is published yet.

- **2.4.1-snorca.1** (Snapmaker Orca 2.4.1 base) was tried by the author on Linux. Not tried yet: Windows and Mac, mixed filaments with multiACE sync, Snapmaker sign-in, usage data switched on. Details on the release page.
- **Test release.** Tried on two real U1 printers and on a simulated printer. Expect rough edges.
- **snorca.3** (chamber options, automatic filament move, Print window on every print) was tried by the author on his own printer on Linux. A full print with the DragonBreath filter and heat on together has not been run yet.
- **Windows 2.4.1-snorca.2** has been installed and launched from both package formats on clean build runners, with Home and Prepare screenshots reviewed. It has not been tested against a physical printer on Windows 10/11.
- **More than one ACE at once** is written for but only tested with one.
- **The touch-screen label installer** was run by the author from Linux on one of his own printers, which was already unlocked. The unlock step and the Windows program have only been run against a simulated printer (Windows in a Windows 11 test machine).
- Some screens in other languages still show the old name.

<details>
<summary><b>Full list of changes from the stock slicer</b></summary>

| | Stock slicer | Snorca MultiAce |
|---|---|---|
| **Filament list** | You set it up by hand, and filaments from your other printers get mixed in. | Pick your printer and the list fills itself in, in the printer's own order. |
| **Switching printers** | Old rows stay behind and pile up. | The list changes with the printer. |
| **Getting the list back** | Rebuild it by hand. | One click on the sync button. Painted objects move to the same material in the closest colour. |
| **Printing ACE colours** | The print window only knows four heads, so two colours can land on the same slot. | Press Print. It spots an ACE job, sends it to multiACE and starts the print. |
| **Picking spools** | You match them yourself on the printer. | Material must match exactly; colour picks the closest and tells you when it is not exact. |
| **Bed and flow calibration** | The ACE path had no way to ask. | Pick them when you press Print. *(new in snorca.2)* |
| **Chamber heater and top cover** | No chamber choices when you press Print. | Pick heat, temperature, wait, air filter and exhaust fan when you press Print. Only what your printer reports is shown. *(new in snorca.3)* |
| **Auto sync and your objects** | Objects keep filaments the printer does not have. | They move to the same material in the closest colour; Edit > Undo goes back. *(new in snorca.3)* |
| **Jobs with no ACE colours** | Went to the stock print window. | Every job on a multiACE printer gets the same Print window and goes through multiACE. *(new in snorca.3)* |
| **After you press Print** | No clear answer. | A window says "Printing on your printer" with each colour, its name and its ACE slot. |
| **When a job can't start** | An unclear error. | A plain reason, what the job needs next to what is loaded, and a button that opens the multiACE page. |
| **Saving settings** | Some line-width and speed boxes do not save. | Every one of those boxes saves into your own profile. |
| **Sending a job** | Could crash the slicer now and then. | Fixed. |

**Fixed in snorca.2:** in snorca.1, every ACE job started from Print ran with bed and flow calibration switched off. If you use snorca.1 for ACE prints, update.

</details>

<details>
<summary><b>For developers: source and building</b></summary>

This repository holds the full source: upstream FOrcaSlicer v2.3.2-fos.8.6.8 (commit `0b1f80cd22793785d8ae5c4296d2fe4a9248bd21` of [jiyang1018/FOrcaSlicer](https://github.com/jiyang1018/FOrcaSlicer)) with the Snorca MultiAce changes on top, merged with [Snapmaker Orca](https://github.com/Snapmaker/OrcaSlicer) v2.4.1 (commit `bac6fd5c1e1c23ddf057cf6471ba4ed7ed621c4c`, full history). The upstream build instructions are in [README-FOrcaSlicer-upstream.md](README-FOrcaSlicer-upstream.md). The platform build workflows are in `.github/workflows/`. They support manual runs; Windows also runs when its workflow file changes on the `ci-windows-macos` branch. Mac can reuse exact dependency caches so each architecture can start independently.

The touch-screen label installer is in [`ace-label-installer/`](ace-label-installer/): Go with an FLTK window, built by the scripts in its `build/` folder.

</details>

## Credits and licence

Built on the work of the OrcaSlicer, Snapmaker Orca and FOrcaSlicer projects, the multiACE add-on, and the PAXX extended firmware for the Snapmaker U1. Thank you to their makers.

Open source, under the same licence as the slicer it is built on. Anyone may use and modify it.
