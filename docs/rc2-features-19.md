# OrcaSlicer vs. Snorca Multi-Ace

**Same familiar slicing tools. More control over your Snapmaker U1 and MultiACE setup.**

[OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer) is the original, general-purpose slicer. [Snapmaker Orca](https://github.com/Snapmaker/OrcaSlicer) is Snapmaker's version for its printers. Snorca builds on both, with contributions from FOrcaSlicer, to make working with a U1 and multiple filament feeds easier.

The comparison below uses **stock Snapmaker Orca 2.4.1**, the base of Snorca 19 RC2. It is not a claim that a feature is absent from every newer Orca release.

## At a glance

| What you want to do | Stock Snapmaker Orca 2.4.1 | Snorca Multi-Ace 19 RC2 |
| --- | --- | --- |
| Slice models and prepare prints | Normal Orca slicing tools and U1 presets | Familiar workflow retained, with additional U1 tools |
| See where filament is coming from | Standard toolhead and filament controls | Visual U1, ACE units, slots and direct-feed paths |
| Manage the printer | Snapmaker Device view | Device Canvas, Snapmaker, Fluidd and MultiACE controls in one window |
| Choose the exact spool | Match by material and color, or manually | Match by physical ACE and slot, even when two spools have the same color |
| Calibrate Pressure Advance | One Flow Dynamics choice for the print | Choose each eligible toolhead separately (printer patch required) |
| Level the bed | Bed leveling on or off | Print area only, full bed, or reuse the existing bed map |
| Prepare and send the print | Standard print preferences and send progress | Filament review, timed preparation, verified job start and job-specific cancellation (printer patch required) |
| Convert another printer's 3MF | Standard import and separate converter for some files | Munch-3MF inside the slicer, offline |
| Manage saved printer setups | Standard saved profiles and pairing | Automatic LAN reconnect, per-printer filament lists and eligible profile migration |
| Choose the look | Stock interface | Day and night themes with clearer, consistent controls |

## Everything we've added or changed

### 1. A visual Device Canvas

- See the actual configured U1 toolheads, connected ACE units and filament paths in one diagram.
- See ACE-fed, side-spool and direct-fed tools together in the supported Normal, Multi and Head configurations, with empty or unavailable slots clearly marked.
- The loaded route stays visible at rest. During a print, only a confirmed active tool or ACE slot animates.
- Open Device Canvas automatically when a matching print starts.
- Preview the camera and printer touchscreen from the canvas where those services are supported.
- Open the original Snapmaker controls, Fluidd or the full MultiACE interface without leaving the slicer. These views follow the selected printer and remember the selected view.

[See the RC2 Device Canvas screenshot](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/download/v2.4.1-snorca.19-rc2/device-canvas-19-rc2.png) (shown with a simulated printer).

### 2. Filament and spool management

- All twelve slots stay visible when three four-slot ACEs are configured.
- Match project material and color to the actual toolhead, ACE unit and physical slot. Two identical-colored spools remain separate choices.
- Review Print and Back preserve your selected physical feeds and project colors.
- Manually synchronize filament information from the selected printer or turn on Auto refresh. Switching printers keeps their palettes separate, and failed refreshes retain the last known list.
- Edit eligible direct-fed filament material and color from the Slot inspector, with mouse or keyboard material selection and readback of the printer's result.
- See supported ACE temperature, humidity and dryer status, and open slot labeling, remaining-weight and dryer controls where identified by the provider.
- Assign a matching filament profile to a verified registered spool. Choose a local profile or import one, and use Prepare Sync to apply the exact assignment. Supported external inventories retain their own spool name and data; the Snorca assignment is local.

The filament-to-nozzle map and per-nozzle slot grid originate from [FOrcaSlicer](https://github.com/jiyang1018/FOrcaSlicer). Snorca integrates these with its U1 and MultiACE workflow. Features depend on the actual provider, connected hardware and available printer state.

### 3. Better print preparation and control

- Choose Pressure Advance calibration separately for the eligible Tool 1, 2, 3 or 4 used by your print.
- Choose print-area bed probing, full-bed probing, or reuse the saved bed map.
- On detected supported hardware, choose chamber heat temperature and timing, cover and filter or exhaust settings. These choices are remembered, and heating timing is inactive when heat is off.
- Start directly after a valid filament match or review every feed first. Back and Cancel are available before sending.
- See print preparation, elapsed time and printer-reported progress in a dedicated sending window.
- The slicer checks the loaded feeds again before starting and waits for confirmation of the matching print.
- After confirmed start, Cancel Print checks that the job is the one Snorca submitted before sending a stop request, including supported paused jobs.

Per-tool Pressure Advance, loaded hand-fed printing with no ACE, and job-specific cancellation require the matching Snorca compatibility patch. The sending window does not provide a mid-upload stop button.

### 4. Local printer connection and setup

- Select a saved U1 printer in Prepare and reconnect automatically to its stored LAN address over Wi-Fi or Ethernet.
- Carry eligible stock printer profiles and their addresses forward when upgrading, preserving the current selection and edits. Existing destination profiles take priority if names conflict.
- Read complete connection or retry messages via Details rather than clipped text.
- The Network Test can ask for the LAN device address for either individual or sequence testing. For another sequence in RC2, close and reopen the Network Test window.
- Printer operation in this build is LAN-focused; Snapmaker's account-based cloud routing is not a substitute for the verified local U1 workflow.

### 5. Munch-3MF inside the slicer

- A dedicated Munch-3MF tab on both Windows and Linux converts supported unsliced 3MF files to a compatible target printer without uploading your model.
- Select a manufacturer or saved custom printer, then review plates and material assignments before conversion.
- Supported model and face colors are preserved as filament assignments, including supported colors from referenced components.

Munch-3MF was created by [Dragg](https://github.com/Dragg30000/munch-3mf). Snorca integrates and extends the converter. Standard 3MF import remains available.

### 6. Interface, privacy and platform corrections

- Day mode uses orange-yellow accent controls, night mode uses blue, and the same familiar Orca typography and text scaling are retained.
- Cleaner controls, improved contrast and focus indicators, visible checkmarks and clearer selection states.
- Narrow Prepare sidebar controls fit without resetting the saved width. Duplicate nozzle labels are removed and collapsed Filament Management is remembered.
- Windows accepts otherwise valid settings files that end without a trailing newline.
- Linux Delete works on the first canvas selection, rather than requiring another selection.
- Home startup recovery in cases where the initial web page stalls, plus native branding and packaging corrections.
- The shipped slicer disables Sentry crash reporting and strips the PostHog analytics library from the bundled web page. Private network addresses were removed from bundled vendor profiles. This is not a claim that every feature is offline or that no vendor service ever receives data.

### 7. Additional slicing tools included from upstream

Snorca includes selected improvements from [Snapmaker Orca 2.4.2](https://github.com/Snapmaker/OrcaSlicer/releases/tag/v2.4.2):

- Multiple dovetail cuts and mesh subdivision.
- Improved top-surface paths and overhang speed handling.
- Selected painting and object-selection improvements.
- Added U1 material presets, including Snapmaker PETG/Nylon and Generic PVA, PA and PA-CF.

These are upstream improvements brought into Snorca, not new inventions by Mnemonic3D.

## Patch Installer 19 — printer-side options

Installing the slicer on your computer does not flash your printer. For the RC2 MultiACE printing workflow, the current supported pairing is **PAXX 2.2.0 rolling-1721d0f with standalone MultiACE 2.01 (6f11b089)**. The installer identifies the exact build and has a guided upgrade for certain earlier versions. [Full requirements and release downloads](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc2).

| Printer patch | What it does |
| --- | --- |
| Snorca slicer compatibility (required for the supported workflow) | Enables per-tool Pressure Advance, eligible loaded hand-fed printing without ACE, and job-specific cancellation |
| Faster direct-feed preparation (optional) | Can shorten preparation when every selected material is direct-fed; preserves normal ACE processing |
| Compressed uploads (optional) | Reduces the amount of data sent and supports the resource-checked large-file correction |
| Touchscreen ACE labels (optional) | Adds ACE labels on supported PAXX touchscreen builds |

Already on the correct firmware? Review the patch status; no firmware flash is required. The installer verifies the supported printer files, provides backups and restore options, and instructs you when to restart. Do not install unsupported firmware or patches.

### Published RC2 fixes

The [current Patch Installer 19 update](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-19-large-upload-hotfix) includes:

- **Feeder-only G-code correction:** preserves the processing marker so processed direct-feed G-code can be restored to the original slicer export. Incorporates an upstream [multiACE correction](https://github.com/decay71/multiACE/pull/314).
- **Large G-code uploads:** replaces the previous 110 MiB expanded-file limit with resource-checked uploads up to 256 MiB. Actual capacity depends on printer memory and storage, and unsafe sizes are still refused.
- **Simpler printer sign-in:** previously verified printers reconnect normally. Matching established printer identity can be confirmed without retyping fingerprints and serial numbers; unfamiliar or changed identity still requires verification.

These fixes passed isolated Linux and Windows native installer and processing tests. Physical printing and maximum-size uploads still need beta tester feedback. They do not add MultiACE 2.02 support.

### Published RC2 Hotfix #2-r1 — slicer login

**[Slicer Login Fix](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/rc2-hotfix-2-r1-login-fix):** repairs the Home Login/Register button by matching its web interface to the existing Snapmaker Control service. The revised installer also handles Windows in-place RC2 upgrades that retained older web files, preserving those files in a backup. The separate local hotfix installer is available for Windows and Linux, without a printer connection or firmware change. Native sign-in dialogs opened successfully on both operating systems; real account authentication still needs beta tester verification.

### Published RC2 [Hotfix #3-r1 — Device Canvas and filament sync](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/rc2-hotfix-3-r1-device-canvas-filament-sync)

- **Offline ACE visibility:** Device Canvas shows the actual connected ACEs and stays read-only when a saved ACE is offline, then updates when it reconnects.
- **Prepare filament sync:** corrects inventory retrieval so Prepare can update its filament colors and materials. If inventory fails, it keeps the previous palette and shows the actual error.
- **Installer compatibility:** updates existing RC2, Login Fix and original Hotfix #3 installations, preserving prior backups.

The Linux and Windows native fixture tests and local installer/rollback checks passed. Real printer feedback is still needed. This is slicer-only; no printer firmware update is required.

## Downloads and credits

- [Snorca Multi-Ace 19 RC2 beta](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc2)
- [Current published Patch Installer 19 update](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/patch-installer-19-large-upload-hotfix)
- [Device Canvas and Prepare filament sync fix (RC2 Hotfix #3-r1)](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/rc2-hotfix-3-r1-device-canvas-filament-sync)
- [Stable Snorca release](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/latest)
- [Report a bug](https://github.com/Mnemonic3D/Snorca-MultiAce/issues/new?template=snorca_bug_report.yml)

Snorca is maintained by Mnemonic3D and built on OrcaSlicer, Snapmaker Orca and FOrcaSlicer. Additional work credits go to [Dragg](https://github.com/Dragg30000/munch-3mf), [paxx12 and contributors](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware), [decay71 and multiACE contributors](https://github.com/decay71/multiACE), and [BlackFrogKok's SnapAce](https://github.com/BlackFrogKok/SnapAce).

[Stock baseline release](https://github.com/Snapmaker/OrcaSlicer/releases/tag/v2.4.1) · [Exact RC2 source changes since 18 RC2](https://github.com/Mnemonic3D/Snorca-MultiAce/compare/v2.4.1-snorca.18-rc2...v2.4.1-snorca.19-rc2)
