# Install multiACE and Snorca Multi-Ace 18 RC2 on a Snapmaker U1

The **Snorca Multi-Ace slicer compatibility** patch must be active on the printer before printing from Snorca Multi-Ace. If it is already active, no reinstall is needed. [Current printer patch instructions and supported setups](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc1-r1). On supported firmware, choose **Snorca Multi-Ace slicer compatibility** in **Choose patches**. Use the separate firmware upgrade only if your setup needs it and meets its starting-version requirements. Touchscreen ACE labels are optional.

**Historical walkthrough:** The screenshots below show Snorca 18 RC2 and Patch Installer 18 Companion.

Start with the printer, then install the slicer on your computer. Run the Companion last. If your ACE units already work in the multiACE dashboard, start at section 2. If your slicer is already paired and synced, start at section 3.

## 1. Install multiACE and set up your ACE units

Use the [multiACE creators’ GitHub guides](https://github.com/decay71/multiACE) to install their firmware and set up your ACE units. The links and printer screenshots in this section are for multiACE **2.00**. The Companion also supports specific **1.97** builds. If you already have a working setup, check its compatibility before changing firmware.

### 1.1 Connect your ACE hardware

Follow the [multiACE hardware quickstart](https://github.com/decay71/multiACE/blob/v2.00/wiki/Quickstart.md). Choose the wiring and tube layout for your ACE model and the number of units you have.

### 1.2 Install multiACE on the U1

Start with an idle printer and unloaded toolheads. Open the [multiACE installation guide](https://github.com/decay71/multiACE/blob/v2.00/wiki/Installation.md) and follow the route for your setup.

For the USB route, use the U1 firmware bundle containing multiACE 2.00. The guide shows how to prepare the USB stick. On the U1, open **Settings → About → Firmware Version → Local Update**. Select the firmware file, confirm, and let the printer restart.

![U1 touchscreen showing Local Update](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/install/localupdate.png)

### 1.3 Enable printer access

On the U1, open **Settings → Maintenance → Advanced Mode**. Read the prompt, choose **Agree**, then **Open**. Follow the multiACE installation guide to enable **Root Access** and SSH for your firmware. These let the Companion sign in to the printer later.

![U1 Maintenance screen showing Advanced Mode](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/install/advancedmode.png)

### 1.4 Check your ACE units in the dashboard

On the U1, find its IP address under **Settings → Network**. On a computer connected to the same network, open `http://YOUR-PRINTER-IP/multiace/` in a browser. Replace `YOUR-PRINTER-IP` with the address on the U1.

In **Config → Devices**, assign each ACE unit to its place. In **Config → Settings**, choose the mode that matches your tube layout. Follow the creators’ [calibration and spool-loading instructions](https://github.com/decay71/multiACE/blob/v2.00/wiki/Quickstart.md#8-calibrate-the-bowden-paths).

![multiACE dashboard showing units, physical slots and toolheads](https://raw.githubusercontent.com/decay71/multiACE/v2.00/wiki/images/ui/dashboard-multi.png)

**Ready to install the slicer?** Check that the dashboard shows every connected ACE and that the loaded spool appears on the correct head. If an ACE is missing here, get help from the [multiACE creators](https://github.com/decay71/multiACE/issues).

---

## 2. Install Snorca Multi-Ace 18 RC2 on your computer

### 2.1 Download and open the slicer

Open the [Snorca Multi-Ace 18 RC2 prerelease](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-rc2). Under **Assets**, choose one file for your computer.

| Computer | File to choose | How to open it |
| --- | --- | --- |
| Windows x64 | Windows **Installer** (`.exe`) | Run it, finish setup, then open Snorca Multi-Ace. |
| Windows x64, portable | Windows **Portable** (`.zip`) | Extract the whole ZIP. Open `SnorcaMultiAce.exe` inside. |
| Linux x64 | Linux **AppImage** | In the file’s properties, allow it to run as a program. Open it. |

### 2.2 Choose the U1 profile

In the slicer, open **Help → Setup Wizard**. In **Printer Selection**, select **Snapmaker U1** and click **Confirm**.

![Printer Selection showing the U1 checkbox and Confirm button](images/installation-18/select-u1.png)

### 2.3 Pair with your printer

In **Home** or **Device**, add your U1 using the IP address from its touchscreen. Follow the pairing prompt. Your computer and U1 must be on the same network.

**Asked for a phone number?** Close the cloud sign-in window and continue with LAN pairing. If you also want a Snapmaker account sign-in, choose your region under **Preferences → General Settings → Login Region**, then reopen sign-in.

### 2.4 Save your multiACE preset

In **Prepare**, edit the U1 printer preset. Choose **multiACE** as the material system. Enter the same IP address and choose the same mode you used in the multiACE dashboard. Save the preset with a name you recognize.

### 2.5 Sync the loaded spools

Select your saved preset and click **Sync** in the Printer panel. The spool materials and colors should match the multiACE dashboard. Turn on **Auto** if you want them to refresh when you switch saved printers. Once synced, **Device** provides separate **Snapmaker**, **Fluidd** and **MultiACE** interfaces for the selected printer, without a separate dashboard address.

![Prepare panel showing loaded spools grouped by toolhead](images/snorca-filament-panel.png)

---

## 3. Install the printer patches with Patch Installer 18 Companion

### 3.1 Open the Companion on your computer

Open the [Patch Installer 18 Companion release](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-18-companion.1). Under **Assets**, choose the file for your computer.

- **Windows x64:** Run `Snorca-U1-Patch-Installer-windows-x64.exe`.
- **Linux x64:** Allow `Snorca-U1-Patch-Installer-linux-x64` to run as a program, then open it.

### 3.2 Connect to the idle U1

Enter the IP address from **Settings → Network** on your U1. Click **Check printer**, then **Next**. If prompted, compare the SSH fingerprint with the trusted fingerprint for your printer before accepting it.

![Companion Connect screen showing the printer IP field and Check printer button](images/installation-18/connect.png)

### 3.3 Sign in to the printer

At **Sign in to your printer**, enter the U1’s **root password**. This is the password for the printer’s SSH service. The Snapmaker account password and LAN pairing code are separate credentials.

![Companion sign-in screen showing Printer root password](images/installation-18/sign-in.png)

### 3.4 Choose your patches

Check the **MultiACE** and **PAXX** versions the installer detected. **Snorca Multi-Ace slicer compatibility** is required. Choose any optional features you want, then click **Install patches**.

The optional features are **Faster direct-feed preparation**, **Compressed uploads**, and **Touchscreen ACE labels**. The labels require a recognized PAXX 2.0.0 build 24 touchscreen.

![Choose printer patches screen showing the required patch and optional features](images/installation-18/choices.png)

### 3.5 Restart and verify

If a patch shows **Staged**, make sure the U1 is idle. In the Companion, click **Reboot and verify** and confirm when prompted. The Companion requests the printer restart. Leave it open while the U1 restarts and reconnects.

On **Printer patch status**, check each feature you installed. The example below shows **Active** for slicer compatibility and compressed uploads, and **Files verified** for faster direct-feed preparation and touchscreen labels. If you selected the labels, check that they appear on the U1 touchscreen. **Installation is complete once your selected patches pass these checks.**

![Printer patch status showing Active and Files verified for the selected patches](images/installation-18/verified.png)

### Optional first print

You can close the Companion. When you want to try a print, open **Snorca Multi-Ace**.

1. In **Prepare**, select your saved U1 printer and click **Sync**. Check the spools against your dashboard.

2. Open a small model and slice the plate. In **Preview**, click **Print** and check that the destination is your U1.

3. Choose **Select Filaments** and review the physical spool assigned to each color. Choose **Start Print** when you are ready to send the job.

---

## If you get stuck

- **The Companion rejects the password.** Check that root access and SSH are enabled on the U1. Enter its current root password in the Companion.
- **The printer restarted but verification timed out.** Check Wi-Fi and the current IP under **Settings → Network** on the printer. Reconnect to that address and click **Check status again**.
- **The Companion reports unsupported files or firmware.** Stop and save the installer log. Remove credentials, network addresses, and identifying information before sharing it.

| Where the problem occurs | Who can help |
| --- | --- |
| ACE wiring, spool detection in the dashboard, or multiACE firmware | [multiACE creators](https://github.com/decay71/multiACE/issues) |
| PAXX extended firmware | [PAXX creators](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware/issues) |
| Snorca Multi-Ace slicer, Companion installer, or Mnemonic3D patches | [Mnemonic3D](https://github.com/Mnemonic3D/Snorca-MultiAce/issues) |
