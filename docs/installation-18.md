# Install multiACE and Snorca Multi-Ace 18 on a Snapmaker U1

Start at **1** for a new U1 setup. If your printer already runs multiACE, check its dashboard at the end of **1** and continue at **2**. If the slicer is also installed and paired, go straight to **3**.

## 1. Install multiACE on the printer and set up your ACE units

**Start with the [multiACE project by decay71](https://github.com/decay71/multiACE).** This walkthrough follows multiACE **2.00**. Patch Installer 18 Companion also recognizes specific **1.97** builds. Check the multiACE version separately from the PAXX version. If yours is newer or unrecognized, check compatibility before changing any firmware.

1. **Connect the hardware.** Follow the multiACE creators’ [hardware and tube-routing quickstart](https://github.com/decay71/multiACE/blob/v2.00/wiki/Quickstart.md). Use the wiring and splitter layout for your ACE model and the number of units you have. Before a fresh firmware install, idle the printer and unload all four heads.
2. **Install one supported multiACE build.** For the USB route, get the **U1 PAXX bundle containing multiACE 2.00** from the firmware image page linked in the [upstream installation walkthrough](https://github.com/decay71/multiACE/blob/v2.00/wiki/Installation.md). Unzip it, copy the `.bin` to a FAT32 USB stick, and insert it in the U1’s rear USB port. On the touchscreen, choose **Settings → About → Firmware Version → Local Update**, select that file and confirm. Let the printer finish and reboot. If you maintain an existing firmware installation over SSH instead, follow **Route B** on that same upstream page. Use only the route for your installation.

![U1 touchscreen showing where to tap Local Update in the firmware version screen](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/install/localupdate.png)

3. **Enable printer access.** On the touchscreen open **Settings → Maintenance → Advanced Mode**, read the prompt, select **Agree**, then **Open**. Enable **Root Access** as shown for your firmware. Follow the upstream SSH/persistence steps for that installation. If Wi-Fi needs to be reconnected after reboot, do that now.

![U1 Maintenance screen showing where to open Advanced Mode](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/install/advancedmode.png)

4. **Open the dashboard.** Read the printer’s current IP under **Settings → Network**. On a computer on the same network, open `http://YOUR-PRINTER-IP/multiace/`, replacing the words with that address.
5. **Set up the feeds.** On 2.00, open **Config → Devices** and assign each detected unit to its place. Use **Locate** to identify it and **Restart Firmware** if prompted. Under **Config → Settings**, choose the mode matching your tubing. In head mode assign the correct feed to each head. Follow the upstream [calibration and spool-loading steps](https://github.com/decay71/multiACE/blob/v2.00/wiki/Quickstart.md#8-calibrate-the-bowden-paths) for your hardware.

![multiACE dashboard in multi mode showing the units, physical slots and toolheads](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/ui/dashboard-multi.png)

**Ready for step 2?** The dashboard opens, each connected ACE appears, and a test-loaded spool shows the expected material and head. If an ACE is missing here, resolve that with [multiACE support](https://github.com/decay71/multiACE/issues) before setting up the slicer. The printer and dashboard screenshots above are from the upstream multiACE 2.00 guide.

## 2. Install Snorca Multi-Ace 18 on your computer and pair the U1

1. Open the [Snorca Multi-Ace 18 release](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-r1). Expand **Assets**. Choose **one** download for your computer.

   | Computer | Download | What to do |
   | --- | --- | --- |
   | Windows x64 | `Snorca_MultiAce_Windows_Installer_V2.4.1-snorca.18-r1.exe` | Run it, finish the installer and open Snorca Multi-Ace. |
   | Windows x64, portable | `Snorca_MultiAce_Windows_Portable_V2.4.1-snorca.18-r1.zip` | Extract the entire ZIP, then open `SnorcaMultiAce.exe` inside. |
   | Linux x64 | `Snorca_MultiAce_Linux_V2.4.1-snorca.18-r1.AppImage` | In the file’s properties, allow execution, then open it. |

2. In Snorca, open **Help → Setup Wizard**. In **Printer Selection**, tick **Snapmaker U1** and confirm.

![Printer Selection showing the Snapmaker U1 as the first printer](images/installation-18/select-u1.png)

3. Open **Home** or **Device** and add the printer using the LAN IP from step 1. Complete the pairing prompt. Your computer and printer can use Wi-Fi or Ethernet. A Snapmaker cloud account is optional for this LAN workflow.
4. In **Prepare**, edit the U1 printer preset. Choose **multiACE** as its material system, enter the same printer IP for multiACE, and choose the mode you selected on the dashboard. Save the preset with a name you recognize.
5. Select that saved printer and press **Sync** in the Printer panel. Compare the loaded materials and colors to the printer dashboard. Turn on **Auto** if you want the slicer to refresh when switching saved printers.

![Example of the Prepare sidebar after sync, with loaded colors grouped by toolhead](images/snorca-filament-panel.png)

**Phone number prompt?** Close the cloud sign-in window and continue with LAN pairing. If you also want account sign-in, open **Preferences → General Settings → Login Region** and choose your actual region, such as **North America** or **Europe**, then reopen sign-in. The printer root password belongs in the Companion in step 3.

## 3. Install Patch Installer 18 Companion and verify the patches

1. On the computer, open the [Patch Installer 18 Companion release](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion.1). Under **Assets**, download **Snorca-U1-Patch-Installer-windows-x64.exe** or **Snorca-U1-Patch-Installer-linux-x64**. On Linux, allow the file to run as a program. Launch it while the printer is idle.
2. Enter the **printer’s LAN IP** and click **Check printer**. Continue with **Next** when available. Confirm the SSH fingerprint against your printer’s trusted fingerprint when prompted.

![Companion Connect screen with the printer IP field and Check printer button](images/installation-18/connect.png)

3. At **Sign in to your printer**, enter the **printer’s root password**. This credential is for the printer’s SSH service. The Snapmaker website account password and printer pairing code serve different purposes. Enter credentials only in the installer. The screenshots below use a test printer address; use the address from your own touchscreen.

![Companion sign-in screen showing the Printer root password field](images/installation-18/sign-in.png)

4. Read the detected **MultiACE** and **PAXX** versions. **Snorca Multi-Ace slicer compatibility** is required. Choose any available optional patches you want: **Faster direct-feed preparation**, **Compressed uploads**, or **Touchscreen ACE labels**. The screen labels require a recognized PAXX 2.0.0 build 24 touchscreen. Click **Install patches**.

![Choose printer patches screen showing required compatibility and optional features](images/installation-18/choices.png)

5. If the installer reports **Staged**, wait for **Reboot and verify**, confirm that the printer is idle, and use that button. Wait for the printer to finish restarting. Check the status of **each selected feature**. A staged result still needs verification. If you selected touchscreen labels, check the physical U1 screen too.

![Companion after verification, showing individual patch results](images/installation-18/verified.png)

6. Back in **Prepare**, select the saved U1 and press **Sync**. To try a first print, slice a small model, open **Preview → Print**, and check the destination printer. Use **Select Filaments** to review the physical slots before choosing **Start Print**.

**If verification stops:** If sign-in fails, verify that root access and SSH are enabled on this printer and use its current root credential. If reconnecting times out after reboot, confirm the printer is back on Wi-Fi and recheck its IP under **Settings → Network**. Reconnect to that address and use **Check status again**. If the installer reports unsupported files or firmware, stop and save the installer log. Remove addresses, credentials, and identifying information before sharing a log.

**Where to get help:** [Mnemonic3D — slicer, Companion installer and patches](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) · [multiACE creators — ACE wiring, configuration and multiACE firmware](https://github.com/decay71/multiACE/issues) · [PAXX creators — PAXX extended firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/issues)
