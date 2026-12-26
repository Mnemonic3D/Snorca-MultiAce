; [1] PACK_SOURCE_DIR = compile-time only (e.g. .\build\FOrcaSlicer). [2] INSTALL_DIR_RUNTIME = runtime install dir (default .\ = $EXEDIR).
Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

!define PRODUCT_NAME "Snorca Multi-Ace"
!define PRODUCT_INSTALL_ID "Snorca MultiAce"
!ifndef APP_EXECUTABLE
    !define APP_EXECUTABLE "SnorcaMultiAce.exe"
!endif
!define LEGACY_EXECUTABLE "FOrcaSlicer.exe"
!define PRODUCT_PUBLISHER "Mnemonic3D"
!define PRODUCT_WEB_SITE "https://github.com/Mnemonic3D/Snorca-MultiAce"
!define PRODUCT_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT_INSTALL_ID}"
!define PRODUCT_UNINST_ROOT_KEY "HKLM"
!define PRODUCT_INSTALL_KEY "Software\${PRODUCT_PUBLISHER}\${PRODUCT_INSTALL_ID}"

!ifndef VERSION
    !searchparse /noerrors /file "version.inc" `set(Snapmaker_VERSION "` VERSION `")`
    !ifndef VERSION
        !error "VERSION is not set. Pass /DVERSION=x.y.z or keep Snapmaker_VERSION in version.inc."
    !endif
!endif
!searchparse /file "src/common_func/SnorcaBrand.hpp" `#define SNORCA_RELEASE_NUMBER "` DISPLAY_RELEASE `"`
!define PRODUCT_DISPLAY_NAME "${PRODUCT_NAME} ${DISPLAY_RELEASE}"

!ifndef SOURCE_DIR
    !define SOURCE_DIR ".\build\FOrcaSlicer"
!endif
!define PACK_SOURCE_DIR "${SOURCE_DIR}"

; 64-bit app: use PROGRAMFILES64 so default path is C:\Program Files\FOrcaSlicer, not (x86)
!define INSTALL_DIR_RUNTIME "$PROGRAMFILES64\Snorca MultiAce"
InstallDir "${INSTALL_DIR_RUNTIME}"
InstallDirRegKey HKLM "${PRODUCT_INSTALL_KEY}" "InstallPath"

!ifndef OUTPUT_FILE
    !define OUTPUT_FILE "Snorca_MultiAce_Windows_Installer_V${VERSION}.exe"
!endif

; License page: show LICENSE.txt from repo root (same dir as this .nsi)
!ifndef LICENSE_FILE
    !define LICENSE_FILE ".\LICENSE.txt"
!endif

RequestExecutionLevel admin

; No /SOLID to avoid "Internal compiler error #12345: error mmapping datablock"
SetCompressor lzma

;SNORCA merge v2.4.1: numeric file version follows version.inc (Snapmaker_VERSION), like the app; build part via /DVERSION_BUILD=n
;SNORCA: VERSION may be a release name such as 2.4.1-fos.8.6.8-snorca.1 (build_installer.ps1 passes it),
;which VIProductVersion rejects (it needs four numbers), so the numeric part is always read from version.inc.
!searchparse /noerrors /file "version.inc" `set(Snapmaker_VERSION "` VERSION_NUMERIC `")`
!ifndef VERSION_NUMERIC
    !error "Snapmaker_VERSION (x.y.z) not found in version.inc."
!endif
!ifndef VERSION_BUILD
    !define VERSION_BUILD "0"
!endif
VIProductVersion "${VERSION_NUMERIC}.${VERSION_BUILD}"
VIAddVersionKey "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey "Comments" "Snorca Multi-Ace is an open source slicer for the Snapmaker U1 with multiACE, based on FOrcaSlicer"
VIAddVersionKey "CompanyName" "${PRODUCT_PUBLISHER}"
VIAddVersionKey "LegalCopyright" "Copyright (C) ${PRODUCT_PUBLISHER}"
VIAddVersionKey "FileDescription" "${PRODUCT_DISPLAY_NAME} Installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "InternalName" "${PRODUCT_INSTALL_ID}"
VIAddVersionKey "LegalTrademarks" ""
VIAddVersionKey "OriginalFilename" "${OUTPUT_FILE}"

; Installer and uninstaller icon: set by build_and_pack.bat via /DICON_FILE=path (e.g. FOrcaSlicer.ico or snapmaker.ico)
!ifdef ICON_FILE
    !define MUI_ICON "${ICON_FILE}"
    !define MUI_UNICON "${ICON_FILE}"
!else
    !define MUI_ICON ".\resources\images\SnorcaMultiAceInstaller.ico"
    !define MUI_UNICON ".\resources\images\SnorcaMultiAceInstaller.ico"
!endif

!define MUI_WELCOMEPAGE_TITLE "Welcome to ${PRODUCT_DISPLAY_NAME} Setup"
!define MUI_WELCOMEPAGE_TEXT "This wizard will guide you through the installation of ${PRODUCT_DISPLAY_NAME}.$\r$\n$\r$\nClick Next to continue."
!insertmacro MUI_PAGE_WELCOME

!ifdef LICENSE_FILE
    !define MUI_LICENSEPAGE_CHECKBOX
    !insertmacro MUI_PAGE_LICENSE "${LICENSE_FILE}"
!endif

!insertmacro MUI_PAGE_COMPONENTS

!define MUI_DIRECTORYPAGE_TEXT_TOP "Choose the folder in which to install ${PRODUCT_DISPLAY_NAME}."
!insertmacro MUI_PAGE_DIRECTORY

!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Run ${PRODUCT_NAME}"
!define MUI_FINISHPAGE_RUN_FUNCTION "LaunchApp"
!define MUI_FINISHPAGE_LINK "Visit ${PRODUCT_NAME} website"
!define MUI_FINISHPAGE_LINK_LOCATION "${PRODUCT_WEB_SITE}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_INSTFILES

!define MUI_LANGDLL_ALLLANGUAGES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"

LangString UNINSTALL_CONFIRM_TEXT ${LANG_SIMPCHINESE} "确定要彻底卸载 ${PRODUCT_DISPLAY_NAME} 及其全部组件吗？"
LangString UNINSTALL_CONFIRM_TEXT ${LANG_ENGLISH} "Are you sure you want to completely uninstall ${PRODUCT_DISPLAY_NAME} and all of its components?"

Name "${PRODUCT_DISPLAY_NAME}"
OutFile "${OUTPUT_FILE}"

Section "Main program" SecMain
    SectionIn RO

    Call EnsureSnapmakerNotRunning

    SetOutPath "$INSTDIR"
    
    DetailPrint "Installing ${PRODUCT_NAME}..."
    DetailPrint "Target dir: $INSTDIR"
    
    DetailPrint "Copying files..."
    SetOverwrite on
    ClearErrors

    ; PACK_SOURCE_DIR = compile time only. At runtime this File extracts from embedded payload to $INSTDIR.
    File /r /x ".claude" /x ".claude.*" /x ".claude-*" /x ".claude_*" /x "claude" /x "claude.*" /x "claude-*" /x "claude_*" /x "*.pdb" /x "*.ilk" /x "*.exp" /x "*.lib" /x "*.obj" /x "*.idb" /x "*.tlog" /x "*.h" /x "*.hpp" /x "*.c" /x "*.cpp" /x "*.cxx" /x "*.cc" /x "*.vcxproj" /x "*.vcxproj.filters" /x "*.sln" /x "*.cmake" /x "*.py" /x "*.md" /x "*.vcxproj.user" /x "CMakeFiles" /x "RelWithDebInfo" /x "Debug" /x "MinSizeRel" /x ".vs" /x "vcpkg_installed" /x "*.dir" /x "include\*" /x "lib\*" "${PACK_SOURCE_DIR}\*.*"

    IfErrors extract_error
    IfFileExists "$INSTDIR\${APP_EXECUTABLE}" 0 extract_error

    ; Remove only known obsolete application files. Portable data_dir and
    ; files placed alongside the app may belong to the user.
    Call RemoveObsoleteFiles
    !if "${APP_EXECUTABLE}" != "${LEGACY_EXECUTABLE}"
        ; Only a previously registered Snorca directory can contain our old launcher.
        ReadRegStr $0 HKLM "${PRODUCT_INSTALL_KEY}" "InstallPath"
        StrCmp $0 "$INSTDIR" 0 legacy_exe_done
        Delete "$INSTDIR\${LEGACY_EXECUTABLE}"
        legacy_exe_done:
    !endif
    
    DetailPrint "Creating uninstaller..."
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    
    DetailPrint "Writing registry..."
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayName" "${PRODUCT_NAME}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "UninstallString" "$INSTDIR\Uninstall.exe"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXECUTABLE}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "Publisher" "${PRODUCT_PUBLISHER}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "URLInfoAbout" "${PRODUCT_WEB_SITE}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "HelpLink" "${PRODUCT_WEB_SITE}"
    WriteRegDWORD ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "NoModify" 1
    WriteRegDWORD ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "NoRepair" 1

    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_INSTALL_KEY}" "Version" "${VERSION}"
    WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_INSTALL_KEY}" "InstallPath" "$INSTDIR"

    ; URL protocols (same as macOS CFBundleURLSchemes): FOrcaSlicer:// and FOrcaSlicer://
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): DetailPrint "Registering URL protocols (FOrcaSlicer, FOrcaSlicer)..."
    SetRegView 64
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer" "" "URL:Snapmaker Orca"
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer" "URL Protocol" ""
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer\shell\open\command" "" '"$INSTDIR\${APP_EXECUTABLE}" "%1"'
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer" "" "URL:Snapmaker Orca"
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer" "URL Protocol" ""
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): WriteRegStr HKLM "Software\Classes\FOrcaSlicer\shell\open\command" "" '"$INSTDIR\${APP_EXECUTABLE}" "%1"'
    SetRegView 32

    DetailPrint "Installation complete!"
    Goto end_section
    
    extract_error:
        SetErrorLevel 8
        MessageBox MB_OK|MB_ICONSTOP "Some application files could not be updated. Close the slicer and retry setup." /SD IDOK
        Abort
    
    end_section:
SectionEnd

Section "Desktop shortcut" SecDesktop
    DetailPrint "Creating desktop shortcut..."
    SetShellVarContext current
    CreateShortcut "$DESKTOP\${PRODUCT_INSTALL_ID}.lnk" "$INSTDIR\${APP_EXECUTABLE}" "" "$INSTDIR\${APP_EXECUTABLE}" 0
    SetShellVarContext all
SectionEnd

Section "Start menu shortcut" SecStartMenu
    DetailPrint "Creating start menu shortcut..."
    CreateDirectory "$SMPROGRAMS\${PRODUCT_INSTALL_ID}"
    CreateShortcut "$SMPROGRAMS\${PRODUCT_INSTALL_ID}\${PRODUCT_INSTALL_ID}.lnk" "$INSTDIR\${APP_EXECUTABLE}" "" "$INSTDIR\${APP_EXECUTABLE}" 0
    CreateShortcut "$SMPROGRAMS\${PRODUCT_INSTALL_ID}\Uninstall.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\Uninstall.exe" 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
    !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "Install ${PRODUCT_DISPLAY_NAME} and all required files."
    !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Create a desktop shortcut for ${PRODUCT_DISPLAY_NAME}."
    !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "Create a start menu shortcut for ${PRODUCT_DISPLAY_NAME}."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
    IfSilent un_confirm_done
    MessageBox MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2 "$(UNINSTALL_CONFIRM_TEXT)" IDYES un_confirm_done
    Abort
    un_confirm_done:

    DetailPrint "Uninstalling ${PRODUCT_NAME}..."
    
    DetailPrint "Removing desktop shortcut..."
    SetShellVarContext current
    Delete "$DESKTOP\${PRODUCT_INSTALL_ID}.lnk"
    SetShellVarContext all
    
    DetailPrint "Removing start menu shortcut..."
    RMDir /r "$SMPROGRAMS\${PRODUCT_INSTALL_ID}"
    
    DetailPrint "Removing install directory..."
    RMDir /r /REBOOTOK "$INSTDIR"
    
    RMDir "$INSTDIR"
    
    DetailPrint "Removing registry entries..."
    SetRegView 64
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): DeleteRegKey HKLM "Software\Classes\FOrcaSlicer"
    ; Snorca: not registered (would clash with an upstream FOrcaSlicer install): DeleteRegKey HKLM "Software\Classes\FOrcaSlicer"
    SetRegView 32
    DeleteRegKey ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}"
    DeleteRegKey ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_INSTALL_KEY}"
    DeleteRegKey HKCU "${PRODUCT_INSTALL_KEY}"
    
    DetailPrint "Uninstall complete!"
SectionEnd

Function LaunchApp
    ExecShell "open" "$INSTDIR\${APP_EXECUTABLE}"
FunctionEnd

Function EnsureSnapmakerNotRunning
    !if "${APP_EXECUTABLE}" != "${LEGACY_EXECUTABLE}"
        IfFileExists "$INSTDIR\${LEGACY_EXECUTABLE}" 0 snapmaker_check_loop
        ReadRegStr $0 HKLM "${PRODUCT_INSTALL_KEY}" "InstallPath"
        StrCmp $0 "$INSTDIR" snapmaker_check_loop
        SetErrorLevel 9
        MessageBox MB_OK|MB_ICONSTOP "Choose a separate folder for Snorca Multi-Ace. This folder contains another FOrcaSlicer installation." /SD IDOK
        Abort
    !endif
    snapmaker_check_loop:
        ; Detect a loaded executable in the selected directory without affecting other slicers.
        IfFileExists "$INSTDIR\${APP_EXECUTABLE}" 0 snapmaker_check_legacy
        System::Call 'kernel32::CreateFileW(w "$INSTDIR\${APP_EXECUTABLE}", i 0x40000000, i 7, p 0, i 3, i 0x80, p 0) p.r0'
        StrCmp $0 "-1" snapmaker_in_use
        System::Call 'kernel32::CloseHandle(p r0)'
    snapmaker_check_legacy:
        !if "${APP_EXECUTABLE}" != "${LEGACY_EXECUTABLE}"
            IfFileExists "$INSTDIR\${LEGACY_EXECUTABLE}" 0 snapmaker_idle
            System::Call 'kernel32::CreateFileW(w "$INSTDIR\${LEGACY_EXECUTABLE}", i 0x40000000, i 7, p 0, i 3, i 0x80, p 0) p.r0'
            StrCmp $0 "-1" snapmaker_in_use
            System::Call 'kernel32::CloseHandle(p r0)'
        !endif
        Goto snapmaker_idle
    snapmaker_in_use:
        IfSilent snapmaker_silent snapmaker_prompt
    snapmaker_silent:
        SetErrorLevel 7
        Quit
    snapmaker_prompt:
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Close Snorca Multi-Ace in the selected folder and click Retry." IDRETRY snapmaker_check_loop
        Abort
    snapmaker_idle:
FunctionEnd

Function RemoveObsoleteFiles
    ; Leave linked asset directories alone during cleanup.
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR") i.r0'
    IntOp $0 $0 & 0x400
    StrCmp $0 0 0 done
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR\resources") i.r0'
    IntOp $0 $0 & 0x400
    StrCmp $0 0 0 done
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR\resources\web") i.r0'
    IntOp $0 $0 & 0x400
    StrCmp $0 0 0 done
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR\resources\web\flutter_web") i.r0'
    IntOp $0 $0 & 0x400
    StrCmp $0 0 0 done
    Delete "$INSTDIR\resources\web\flutter_web\posthog-array.0930d984aecf936d75a80e534e55d1eb.js"
    done:
FunctionEnd

Function .onInit
    !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd
