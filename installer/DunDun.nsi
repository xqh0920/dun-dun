Unicode true
!include "MUI2.nsh"

!define APPNAME "DunDun"
!define APPVER "0.1"
!define PUBLISHER "DunDun"
!define DIST "..\skeleton-widgets\dist"

Name "囤囤鼠 DunDun"
OutFile "..\release\DunDun-Setup-0.1.exe"
InstallDir "$LOCALAPPDATA\Programs\DunDun"
InstallDirRegKey HKCU "Software\DunDun" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show

VIProductVersion "0.1.0.0"
VIAddVersionKey "ProductName" "DunDun"
VIAddVersionKey "CompanyName" "DunDun"
VIAddVersionKey "FileDescription" "DunDun 桌宠 + 文件扫描/搜索"
VIAddVersionKey "FileVersion" "0.1.0"
VIAddVersionKey "ProductVersion" "0.1.0"
VIAddVersionKey "LegalCopyright" "Qt LGPL / Comi MIT / 3dassets CC0 (test only)"

!define MUI_ABORTWARNING
!define MUI_ICON "..\skeleton-widgets\app.ico"
!define MUI_UNICON "..\skeleton-widgets\app.ico"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

Section "DunDun" SecMain
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File /r "${DIST}\*.*"

  CreateDirectory "$SMPROGRAMS\DunDun"
  CreateShortCut "$SMPROGRAMS\DunDun\DunDun.lnk" "$INSTDIR\DunDun.exe"
  CreateShortCut "$SMPROGRAMS\DunDun\卸载 DunDun.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortCut "$DESKTOP\DunDun.lnk" "$INSTDIR\DunDun.exe"

  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\DunDun" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "DisplayName" "囤囤鼠 DunDun"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "DisplayVersion" "${APPVER}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "Publisher" "${PUBLISHER}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "DisplayIcon" "$INSTDIR\DunDun.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$DESKTOP\DunDun.lnk"
  Delete "$SMPROGRAMS\DunDun\DunDun.lnk"
  Delete "$SMPROGRAMS\DunDun\卸载 DunDun.lnk"
  RMDir "$SMPROGRAMS\DunDun"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\DunDun"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun"
SectionEnd
