; EasyDesk Unified Windows NSIS Installer
; Bundles:
;   - Native Qt6 EasyDesk Client (Moonlight-Qt fork with EasyTier & Auto-Pair)
;   - EasyTier (easytier-core.exe, easytier-cli.exe, wintun.dll)
;   - Optional Host Service Installer (Apollo with Virtual Display Driver)

!include "MUI2.nsh"
!include "x64.nsh"

!ifndef APP_VERSION
  !define APP_VERSION "1.0.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "staging"
!endif
!ifndef OUTPUT_FILE
  !define OUTPUT_FILE "EasyDesk-Setup-x64.exe"
!endif

Name "EasyDesk ${APP_VERSION}"
OutFile "${OUTPUT_FILE}"
InstallDir "$PROGRAMFILES64\EasyDesk"
InstallDirRegKey HKLM "Software\EasyDesk" "InstallDir"
RequestExecutionLevel admin
Unicode True
SetCompressor /SOLID lzma

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\EasyDesk.exe"
!define MUI_FINISHPAGE_RUN_TEXT "立即启动 EasyDesk"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

Section "EasyDesk 客户端 + EasyTier P2P 组网 (必选)" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"

  ; Stop only EasyDesk's own processes before overwriting files (never touch system easytier-core.exe)
  nsExec::ExecToLog 'taskkill /F /IM EasyDesk.exe /T'
  nsExec::ExecToLog 'taskkill /F /IM easydesk-et-core.exe /T'

  ; Copy staged EasyDesk Qt6 app, DLLs, plugins, EasyTier binaries, and PowerShell helper
  File /r "${STAGE_DIR}\app\*.*"

  ; Create shortcuts
  CreateDirectory "$SMPROGRAMS\EasyDesk"
  CreateShortcut "$SMPROGRAMS\EasyDesk\EasyDesk.lnk" "$INSTDIR\EasyDesk.exe"
  CreateShortcut "$SMPROGRAMS\EasyDesk\卸载 EasyDesk.lnk" "$INSTDIR\Uninstall.exe"
  CreateShortcut "$DESKTOP\EasyDesk.lnk" "$INSTDIR\EasyDesk.exe"

  ; Registry & Add/Remove Programs metadata
  WriteRegStr HKLM "Software\EasyDesk" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\EasyDesk" "DisplayName" "EasyDesk ${APP_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\EasyDesk" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\EasyDesk" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\EasyDesk" "Publisher" "EasyDesk Open Source"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
SectionEnd

Section "安装本机被控端服务 (Apollo + 虚拟显示器，开机随时可连)" SecHost
  SetOutPath "$TEMP\EasyDeskInstall"
  !ifdef APOLLO_INSTALLER
    DetailPrint "正在静默安装 Apollo 被控端服务与虚拟显示器驱动..."
    File "/oname=apollo-setup.exe" "${APOLLO_INSTALLER}"
    ExecWait '"$TEMP\EasyDeskInstall\apollo-setup.exe" /S' $0
    DetailPrint "Apollo 安装程序返回码: $0"
    Delete "$TEMP\EasyDeskInstall\apollo-setup.exe"
  !else
    DetailPrint "未内置 Apollo 安装包，将跳过自动安装（可随时在系统安装 Apollo/Sunshine）。"
  !endif
  SetOutPath "$INSTDIR"
  RMDir "$TEMP\EasyDeskInstall"
SectionEnd

LangString DESC_SecCore ${LANG_SIMPCHINESE} "安装原生 Qt6 EasyDesk 主程序与内置 EasyTier P2P 虚拟组网组件。"
LangString DESC_SecHost ${LANG_SIMPCHINESE} "安装 Apollo 串流被控端服务（支持无显示器/熄屏虚拟屏、锁屏与 UAC 远程控制）。"
LangString DESC_SecCore ${LANG_ENGLISH} "Install native Qt6 EasyDesk client and bundled EasyTier P2P networking."
LangString DESC_SecHost ${LANG_ENGLISH} "Install Apollo streaming host service with virtual display support for unattended access."

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} $(DESC_SecCore)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecHost} $(DESC_SecHost)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  nsExec::ExecToLog 'taskkill /F /IM EasyDesk.exe /T'
  nsExec::ExecToLog 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$INSTDIR\easydesk-host-config.ps1" -Action uninstall'

  Delete "$DESKTOP\EasyDesk.lnk"
  RMDir /r "$SMPROGRAMS\EasyDesk"
  RMDir /r "$INSTDIR"

  DeleteRegKey HKLM "Software\EasyDesk"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\EasyDesk"
SectionEnd
