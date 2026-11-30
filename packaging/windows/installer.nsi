!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "0.1.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "..\..\dist\win64-stage"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "..\..\dist\LunarEditor-${VERSION}-Windows-x64-Setup.exe"
!endif

Name "LunarEditor ${VERSION}"
OutFile "${OUT_FILE}"
Unicode True
InstallDir "$PROGRAMFILES64\LunarEditor"
InstallDirRegKey HKLM "Software\LunarProjectz\LunarEditor" "Install_Dir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!define MUI_ICON "AppIcon.ico"
!define MUI_UNICON "AppIcon.ico"
!define MUI_ABORTWARNING

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\LunarEditor.exe"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "LunarEditor (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File /r "${STAGE_DIR}\*.*"

  WriteRegStr HKLM "Software\LunarProjectz\LunarEditor" "Install_Dir" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "DisplayName" "LunarEditor ${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "Publisher" "LunarProjectz"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "DisplayIcon" "$INSTDIR\LunarEditor.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor" "NoRepair" 1
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\LunarEditor"
  CreateShortcut "$SMPROGRAMS\LunarEditor\LunarEditor.lnk" "$INSTDIR\LunarEditor.exe" "" "$INSTDIR\LunarEditor.exe" 0
  CreateShortcut "$SMPROGRAMS\LunarEditor\Uninstall LunarEditor.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\LunarEditor.lnk" "$INSTDIR\LunarEditor.exe" "" "$INSTDIR\LunarEditor.exe" 0
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP\LunarEditor.lnk"
  Delete "$SMPROGRAMS\LunarEditor\LunarEditor.lnk"
  Delete "$SMPROGRAMS\LunarEditor\Uninstall LunarEditor.lnk"
  RMDir "$SMPROGRAMS\LunarEditor"

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LunarEditor"
  DeleteRegKey HKLM "Software\LunarProjectz\LunarEditor"

  RMDir /r "$INSTDIR"
SectionEnd
