# Snorca Multi-Ace 18 RC2 features

By Mnemonic3D for the Snapmaker U1.

The **Snorca Multi-Ace slicer compatibility** patch must be active on the printer before printing from Snorca Multi-Ace. If it is already active, no reinstall is needed. Touchscreen ACE labels are optional.

[Step-by-step installation guide](installation-18.md) · [Download Snorca Multi-Ace 18 RC2](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.18-rc2) · [Full UI screenshots](#full-ui-screenshots)

## Stock Snapmaker Orca 2.4.1 comparison

### Three native views in Device

[![Three native views in Device. Three views for the selected printer. Fluidd and MultiACE automatically follow the selected synced printer. The slicer remembers the view chosen for each printer.](images/snorca-18-rc2-features/slides/01-device-views.png)](images/snorca-18-rc2-features/slides/01-device-views.png)

### Saved printers, reconnect and sync

[![Saved printers, reconnect and sync. Automatic reconnect in Prepare. Selecting a saved printer reconnects to its stored LAN address over Wi-Fi or Ethernet. This build uses LAN for printer communication. Profile migration. Eligible saved stock profiles and addresses carry over on upgrade. Current selection and edits survive; a name conflict preserves the destination profile. Printer-specific filament palettes. Manual Sync and optional Auto refresh follow the selected printer. Switching printers keeps their lists separate. Failed refreshes preserve the last palette.](images/snorca-18-rc2-features/slides/02-saved-printers.png)](images/snorca-18-rc2-features/slides/02-saved-printers.png)

### Print options and per-toolhead Pressure Advance

[![Print options and per-toolhead Pressure Advance. Individual toolhead Pressure Advance. Requires the Patch Installer 18 Companion compatibility patch. Each eligible toolhead used by the plate has its own calibration choice. Three bed-calibration modes. Print-area probing, full-bed probing or reuse of the stored bed map. Chamber, cover and filter options. Detected hardware adds heat timing, temperature and supported filter or exhaust options. Timing is inactive with heat off.](images/snorca-18-rc2-features/slides/03-print-preflight.png)](images/snorca-18-rc2-features/slides/03-print-preflight.png)

### Filament selection and review

[![Filament selection and review. Filament Selection. Project material and color appear beside the selected physical feed. Assignments distinguish ACE units and slots, even for same-color spools. Project colors are retained. Review Print before start. Review shows the selected feed for each project filament. Back retains the choices for editing. A validated match also supports direct Start Print. ACE, direct and hand-fed tools. The slicer shows empty ACE slots and mixed feeds. Printing with a loaded hand-fed head and no ACE requires the Patch Installer 18 Companion compatibility patch.](images/snorca-18-rc2-features/slides/04-physical-feeds.png)](images/snorca-18-rc2-features/slides/04-physical-feeds.png)

### Sending, confirmation and cancellation

[![Sending, confirmation and cancellation. Print submission. Start Print submits the validated job. Back and Cancel remain available in the review window before submission. Timed preparation and start confirmation. Preflight checks the spools and tools again. A separate window shows preparation and elapsed time; the slicer confirms the matching printer job started. Job-specific Cancel Print. Requires the Patch Installer 18 Companion compatibility patch. After start, Cancel Print checks the job ID before stopping a supported running or paused print.](images/snorca-18-rc2-features/slides/05-print-workflow.png)](images/snorca-18-rc2-features/slides/05-print-workflow.png)

### Upload and direct-feed preparation

[![Upload and direct-feed preparation. Requires Patch Installer 18 Companion. Negotiated compressed upload. Requires the Compressed uploads patch installed on the printer. The slicer then negotiates compression for supported file transfers. Direct-feed preparation. Requires the Faster direct-feed preparation patch installed on the printer. It can shorten preparation when every selected material is direct-fed.](images/snorca-18-rc2-features/slides/06-upload-preparation.png)](images/snorca-18-rc2-features/slides/06-upload-preparation.png)

### Offline 3MF conversion and color

[![Offline 3MF conversion and color. Built-in Munch-3MF converter. Windows and Linux include an in-slicer workflow for converting unsliced 3MF projects for a supported printer. Custom targets and material review. My Custom Printers appears first in the manufacturer list. The converter supports custom targets and review of plates and material assignments. Part and face color preservation. Supported 3MF colors become filament assignments in the converted project and survive slicing into G-code.](images/snorca-18-rc2-features/slides/07-munch-3mf.png)](images/snorca-18-rc2-features/slides/07-munch-3mf.png)

### Prepare sidebar and printer messages

[![Prepare sidebar and printer messages. Prepare sidebar fit. Narrow controls fit without losing the saved panel width. A duplicate nozzle label was removed. Filament Management remembers its collapsed state on restart. Complete printer messages. The inline Details link opens the full status or retry message in its own scrollable, copyable window.](images/snorca-18-rc2-features/slides/08-slicer-ui.png)](images/snorca-18-rc2-features/slides/08-slicer-ui.png)

### Windows and Linux corrections

[![Windows and Linux corrections. Windows settings files. Valid settings files are accepted even when the final line has no trailing newline. Linux canvas Delete. Delete works on the first canvas selection. The selected object no longer needs to be selected a second time.](images/snorca-18-rc2-features/slides/09-platform-fixes.png)](images/snorca-18-rc2-features/slides/09-platform-fixes.png)

### Upstream improvements included

[![Upstream improvements included. Cutting and mesh tools. Multiple dovetail cuts and mesh subdivision from Snapmaker Orca 2.4.2 are included in this build. Slicing, painting and selection. The backports include updated top-surface paths and overhang speed handling, plus selected painting and object-selection improvements. Additional U1 presets. The added profiles include Snapmaker PETG and Nylon, plus Generic PVA, PA and PA-CF.](images/snorca-18-rc2-features/slides/10-upstream-backports.png)](images/snorca-18-rc2-features/slides/10-upstream-backports.png)

## Full UI screenshots

The RC2 screenshots show the released Linux and Windows slicers. The Windows Device views use an isolated test-printer fixture. The print dialogs are from Snorca Multi-Ace 18. Printer and file identifiers are covered.

### Prepare

[![RC2’s Prepare workspace shows the selected printer, nozzle configuration and filament-management controls.](images/snorca-18-rc2-features/screens/prepare.png)](images/snorca-18-rc2-features/screens/prepare.png)

RC2’s Prepare workspace shows the selected printer, nozzle configuration and filament-management controls.

### Device views

#### Snapmaker

[![The RC2 Device tab has separate Snapmaker, Fluidd and MultiACE buttons for the selected printer. The screenshot shows the Snapmaker view.](images/snorca-18-rc2-features/screens/device.png)](images/snorca-18-rc2-features/screens/device.png)

The RC2 Device tab has separate Snapmaker, Fluidd and MultiACE buttons for the selected printer. The screenshot shows the Snapmaker view.

#### Fluidd

[![Fluidd view inside Snorca Device.](images/snorca-18-rc2-features/screens/device-fluidd.png)](images/snorca-18-rc2-features/screens/device-fluidd.png)

Fluidd view inside Snorca Device.

#### MultiACE

[![MultiACE view inside Snorca Device.](images/snorca-18-rc2-features/screens/device-multiace.png)](images/snorca-18-rc2-features/screens/device-multiace.png)

MultiACE view inside Snorca Device.

### Print Options

[![The Snorca Multi-Ace 18 print dialog shows bed-calibration modes, per-toolhead Pressure Advance and chamber settings. Per-toolhead Pressure Advance requires the Patch Installer 18 Companion compatibility patch.](images/snorca-18-rc2-features/screens/print-options.png)](images/snorca-18-rc2-features/screens/print-options.png)

The Snorca Multi-Ace 18 print dialog shows bed-calibration modes, per-toolhead Pressure Advance and chamber settings. Per-toolhead Pressure Advance requires the Patch Installer 18 Companion compatibility patch.

### Filament Selection

[![The Snorca Multi-Ace 18 Filament Selection dialog pairs a project material and swatch with a physical feed. This example shows Head 1 feeder.](images/snorca-18-rc2-features/screens/filament-selection.png)](images/snorca-18-rc2-features/screens/filament-selection.png)

The Snorca Multi-Ace 18 Filament Selection dialog pairs a project material and swatch with a physical feed. This example shows Head 1 feeder.

### Munch-3MF

[![RC2’s Munch-3MF tab shows the source project, target printer profile and converted project fields.](images/snorca-18-rc2-features/screens/munch-3mf.png)](images/snorca-18-rc2-features/screens/munch-3mf.png)

RC2’s Munch-3MF tab shows the source project, target printer profile and converted project fields.
