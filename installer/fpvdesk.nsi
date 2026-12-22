; fpvDESK for Windows: the installer (NSIS 3). After Play RX's installer/app.nsi (github.com/scerstt/PlayRX, GPL-2.0).
; scripts/build-installer.sh stages the files and passes:
;   VERSION  x.y.z      STAGE  the staged files (fpvDESK.exe, README.txt, LICENSE.txt, licenses\, driver\)
;   OUTFILE  the setup .exe to write
; With driver\ staged (wdi-simple.exe from libwdi + setup-adapters.cmd) it also sets the WinUSB driver on the
; adapters plugged in, so nobody needs Zadig. Installs for all users into Program Files, with Start menu and
; desktop shortcuts and an uninstaller. fpvDESK keeps its settings in %APPDATA%\B2FPV\fpvDESK; uninstalling leaves them.

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!ifndef VERSION | STAGE | OUTFILE
  !error "run through scripts/build-installer.sh"
!endif
!define PRODUCT "fpvDESK"
!define EXE "fpvDESK.exe"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\B2FPV-fpvDESK"

Name "${PRODUCT}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\B2FPV\${PRODUCT}"
InstallDirRegKey HKLM "Software\B2FPV\${PRODUCT}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "${PRODUCT} ${VERSION} by B2FPV"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "CompanyName" "B2FPV (Beginner to FPV)"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${PRODUCT} setup"
VIAddVersionKey "LegalCopyright" "GPL-2.0"
!define MUI_ICON "${STAGE}\fpvdesk.ico"
!define MUI_UNICON "${STAGE}\fpvdesk.ico"

!define MUI_ABORTWARNING
!ifdef DRIVER
  !define DRIVER_TEXT "Plug your adapter in now: setup will give it the WinUSB driver it needs (no Zadig). Got another adapter later? Start menu > ${PRODUCT} - Set up adapters."
!else
  !define DRIVER_TEXT "The adapter needs the WinUSB driver, set once with Zadig (zadig.akeo.ie): see README.txt."
!endif
!define MUI_WELCOMEPAGE_TITLE "fpvDESK ${VERSION} by B2FPV"
!define MUI_WELCOMEPAGE_TEXT "Watch your FPV video on this PC with an RTL8812BU USB Wi-Fi adapter (TP-Link Archer T4U v3, Cudy AC1300 and others).$\r$\n$\r$\n${DRIVER_TEXT}$\r$\n$\r$\nClose fpvDESK if it is running, then click Next."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start fpvDESK"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "fpvDESK" SecApp
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "${STAGE}\${EXE}"
  File "${STAGE}\README.txt"
  File "${STAGE}\LICENSE.txt"
  File "${STAGE}\fpvdesk.ico"
  SetOutPath "$INSTDIR\licenses"
  File "${STAGE}\licenses\*.*"
  !ifdef DRIVER
    SetOutPath "$INSTDIR\driver"
    File "${STAGE}\driver\*.*"
  !endif
  SetOutPath "$INSTDIR"

  WriteUninstaller "$INSTDIR\Uninstall fpvDESK.exe"
  CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\${EXE}"
  CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$INSTDIR\${EXE}"
  !ifdef DRIVER
    CreateShortcut "$SMPROGRAMS\${PRODUCT} - Set up adapters.lnk" "$INSTDIR\driver\setup-adapters.cmd" "" "$INSTDIR\fpvdesk.ico"
  !endif

  WriteRegStr HKLM "Software\B2FPV\${PRODUCT}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNKEY}" "Publisher" "B2FPV (Beginner to FPV)"
  WriteRegStr HKLM "${UNKEY}" "URLInfoAbout" "https://b2fpv.com/pages/fpvdesk"
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKLM "${UNKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall fpvDESK.exe"'
  WriteRegDWORD HKLM "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNKEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNKEY}" "EstimatedSize" 8000
SectionEnd

!ifdef DRIVER
Section "Set up the USB adapter now (WinUSB driver)" SecDriver
  ; libwdi's wdi-simple: WinUSB for every RTL8812BU adapter plugged in now (needs admin: setup has it)
  DetailPrint "Installing the WinUSB driver for the adapters plugged in..."
  nsExec::ExecToLog '"$SYSDIR\cmd.exe" /c ""$INSTDIR\driver\setup-adapters.cmd" /quiet"'
  Pop $0
  ${If} $0 != 0
    MessageBox MB_ICONINFORMATION "No adapter was set up (none plugged in?). Plug it in and run Start menu > fpvDESK - Set up adapters." /SD IDOK
  ${EndIf}
SectionEnd
!endif

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "fpvDESK needs 64-bit Windows 10 or 11." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
  !ifdef DRIVER
    ; an update: the adapter already has its driver, so the driver step starts unticked
    ReadRegStr $0 HKLM "Software\B2FPV\${PRODUCT}" "InstallDir"
    ${If} $0 != ""
      SectionSetFlags ${SecDriver} 0
    ${EndIf}
  !endif
FunctionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\fpvdesk.ico"
  RMDir /r "$INSTDIR\licenses"
  RMDir /r "$INSTDIR\driver"
  Delete "$INSTDIR\Uninstall fpvDESK.exe"
  RMDir "$INSTDIR"
  RMDir "$PROGRAMFILES64\B2FPV"
  Delete "$SMPROGRAMS\${PRODUCT}.lnk"
  Delete "$SMPROGRAMS\${PRODUCT} - Set up adapters.lnk"
  Delete "$DESKTOP\${PRODUCT}.lnk"
  DeleteRegKey HKLM "${UNKEY}"
  DeleteRegKey HKLM "Software\B2FPV\${PRODUCT}"
SectionEnd
