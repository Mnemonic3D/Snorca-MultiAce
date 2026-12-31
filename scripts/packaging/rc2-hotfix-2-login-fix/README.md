# Snorca Multi-Ace 19 RC2 Hotfix #2-r1 — Login Fix

A dedicated local-computer installer for the existing Snorca 19 RC2 slicer. This is independent of the regular Patch Installer 19 and earlier printer-side hotfixes. It never connects to a printer or changes firmware, account data, printer presets or installed printer patches.

The released RC2 Flutter Home interface sends an obsolete native login command. This hotfix matches the frontend to the Snapmaker Control v1.11.4 service that already exists in RC2. The official matching [Snapmaker Control v1.11.4 web bundle](https://github.com/Snapmaker/snapmaker_control/releases/tag/v1.11.4) retains Snorca branding and Home startup-recovery; the optional PostHog analytics library/tag is removed. Account authentication is still provided by the existing official service.

## Use

Close Snorca and run the dedicated Hotfix #2-r1 installer for your operating system. On Windows select the existing RC2 program folder (auto-detected when registered); on Linux select the original RC2 AppImage. Click Install Login Fix and confirm. Windows requests administrator permission only if the selected program folder is protected. Original RC2 files are preserved under the verified backup name. Start Snorca normally.

Windows: the launcher and connection service must match publicly released RC2, and the native core must match RC2 or the complete released Windows Hotfix #3 Device Canvas set. All required web files must match a complete official RC2 or Login Fix manifest. Additional regular files left by in-place upgrades are preserved, together with all original web files, in resources/web/flutter_web.rc2-login-backup (or a numbered backup if one already exists). Only the verified replacement web directory becomes active. Required files that are missing or changed are still refused. Linux: the original RC2 AppImage must match the exact published SHA-256; the 2.45 MB BSDIFF40 delta reconstructs the reviewed fixed file, verifies its SHA-256 and preserves the original beside the selected path with suffix .rc2-login-backup. Existing fixed files are recognized. Other versions, modified required files, links and an active slicer are refused. Linux additionally refuses unexpected backups.

## Corresponding source

The standalone native installer is built from Go 1.26.12 and pinned FLTK 1.4.5 libraries using the existing build recipe. Use the build scripts to stage the pinned FLTK dependencies, Go module cache, and the Linux and Windows toolchains; set COMPANION_GO_ROOT to the exact Go installation, then run build/build.sh. The Windows and Linux embedded input files are version-specific. No firmware patches are included.

The Windows web payload is sourced from the official v1.11.4 bundle, via the existing RC2 source's scripts/packaging/stage_connect_bundle.py without --gateway-only. The manifests record the exact original public Windows RC2 program web files and 253 matched replacement files. The exact embedded ZIP is included here for byte-identical builds.

The Linux delta is made with bsdiff4 1.4.4 (BSD license) from the exact published [RC2 AppImage](https://github.com/Mnemonic3D/Snorca-MultiAce/releases/tag/v2.4.1-snorca.19-rc2) and the reviewed updated AppImage. The reviewed updated image retains the exact original 944632-byte runtime prefix and all non-web files, with only the matched web directory replaced in a zstd SquashFS with 131072-byte blocks. The source includes the exact verified delta; build/generate-login-delta.py independently verifies inputs and generates it. Runtime patch application uses the Go standard-library bzip2 decoder, not an external patch tool.

Original AppImage SHA-256: 1ed511c6f917a67fb3e7c3ab400b491c9016730c2770d027e2a985939b353ba4
Updated AppImage SHA-256: e71e9a5b1f7ea832a2be6f190a2374ba3b4fa0b79c137fcca662187a67a14bc9
Embedded delta SHA-256: eacad8d3513ef78c142adb1e1bf95eddfac436e49ea4b635315676fe65bdc403

The retained Snapmaker web material carries its original notices. This local patch installer is covered by the Snorca repository license. The regular Patch Installer 19 and all earlier hotfix downloads are unchanged.

Windows upgrade compatibility revision: the old exact-folder manifest incorrectly rejected 27 obsolete web assets left when RC2 overlaid stable 18. The verified full-tree transaction accepts additional regular files while retaining every previous byte in a separate backup. Linux patch payload and application behavior are unchanged; the installer is relabeled #2-r1.
