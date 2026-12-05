# Snorca U1 Add-on Installer

Install or restore per-toolhead Pressure Advance support for Snorca MultiAce, or manage the ACE label on the Snapmaker U1 touchscreen. This installer runs on Windows x64 or Linux x64 with X11. The slicer and multiACE firmware are installed separately.

## Install Pressure Advance

1. Start with an idle U1, a compatible multiACE installation, SSH enabled and the printer's root password. For multiACE 1.97, persistent system changes must already be enabled. If the printer has an ACE mode switch, select ACE mode and reboot before using the installer.
2. Open the installer, enter the printer address and select **Install or restore per-tool Pressure Advance instead**. Sign in and review the compatibility check.
3. Select **Install update**. On 1.27b the installer restarts the web service. On 1.97, reboot the idle printer after the installer reports that the files are staged. Open the installer and sign in again to check that the web service and Klipper loaded the update.
4. In Snorca MultiAce Test 14, use **Preview → Print** to select the toolheads. To undo the add-on, select **Restore original**, follow the reboot instructions if prompted and verify the result.

The installer checks exact file hashes. The 1.97 update covers the multiACE backend and compatible PAXX Klipper files. On ACE-mode printers it updates both the active extruder and ACE mode-switch template and preserves the normal-mode backup. Unknown or modified firmware files fail the compatibility check.

## ACE touchscreen label

Choose the screen-label option in the installer. It checks the touchscreen binary for the supported PAXX extended firmware 2.0.0 build 24, verifies the label library and startup hook by checksum, and offers to install or remove them. If it offers to enable persistent changes, read the on-screen reboot and Wi-Fi instructions before proceeding. To disable the label temporarily, create `config/extended/ace-label.disabled` in Fluidd or Mainsail.

## Building and tests

The Go 1.22 desktop program uses FLTK 1.4.5. The scripts in `build/` fetch dependencies, prepare FLTK for Linux and Windows and build both desktop programs in Podman. The final `build/build.sh` step runs with network access disabled. Embedded printer payloads are in `src/payload/`.

The Python transaction tests in `tests/test_pressure_installer.py` take a fixture-directory argument. Use original firmware files with the SHA-256 fingerprints in `src/payload/pressure-advance.py`. Fixture paths are `1.27b/main.py`, `1.97/{main.py,preflight_core.py,extruder.py,print_task_config.py}` and `paxx-live/extruder.py`. The last file is the unchanged `multiace/klipper/kinematics/extruder_ace.py` from the [multiACE v1.97 release](https://github.com/decay71/multiACE/releases/tag/v1.97). The packaged GUI smoke test uses a private Xvfb display and a loopback simulated printer.
