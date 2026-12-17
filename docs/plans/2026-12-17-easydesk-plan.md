# EasyDesk Implementation Plan

> **Goal:** Build EasyDesk — a native Qt6 fork of `moonlight-qt` integrating EasyTier P2P networking, account-based automatic device discovery, silent auto-PIN pairing with Apollo/Sunshine, common client+host configuration, Android Moonlight V+ compatibility, Linux AppImage packaging, Windows NSIS one-click installer, and GitHub Actions CI.

**Architecture:** Maintain all custom C++/Qt6 & QML sources cleanly in `overlay/app/easydesk/`, applied idempotently onto upstream `moonlight-qt` via `scripts/apply-easydesk-overlay.py`. Keep EasyTier protocol unmodified for 100% Android `Moonlight V+` compatibility, and keep privileged host daemons (`easytier-core`, `Apollo`/`Sunshine`) cleanly isolated as OS services (`SYSTEM` task / `systemd`) communicating with the native Qt6 GUI over local RPC and EasyTier-protected HTTPS APIs.

**Tech Stack:** C++17, Qt6 (Core, Quick, Network, Test, Svg), OpenSSL PBKDF2-HMAC-SHA256, Moonlight-Qt, EasyTier v2.6.4, Apollo/Sunshine, NSIS (Windows), linuxdeploy/appimagetool (Linux AppImage), GitHub Actions.

---

## Task Breakdown

### Task 1: Environment Provisioning & Upstream Source Inspection
- Provision Ubuntu 24.04 build server (`10.2.3.177`) with Qt6, FFmpeg, SDL2, OpenSSL dev libraries, `linuxdeploy`, `appimagetool`, `EasyTier v2.6.4`, and `moonlight-qt` clone.
- Inspect upstream `app/app.pro`, `app/main.cpp`, `app/qml.qrc`, `app/backend/computermanager.h`, `app/gui/main.qml`, `app/gui/PcView.qml`, and `.github/workflows/*.yml`.

### Task 2: EasyDesk Core C++ Modules & QtTest Unit Tests
- `overlay/app/easydesk/authderivation.{h,cpp}` — PBKDF2-HMAC-SHA256 deterministic credential derivation matching `scripts/derive_credentials.py`, VPS URI normalization, private IPv4 safety guard.
- `overlay/app/easydesk/easytierdevice.h` & `easytierpeerparser.{h,cpp}` — EasyTier JSON peer parser & TOML config generator.
- `overlay/app/easydesk/easytiermanager.{h,cpp}` — EasyTier service probe / child process lifecycle & non-blocking `easytier-cli` peer polling.
- `overlay/app/easydesk/easytierdevicemodel.{h,cpp}` — Sorted QML list model merging online P2P/Relay peers with persistent offline device history.
- `overlay/app/easydesk/autopairmanager.{h,cpp}` — Silent HTTPS `POST /api/pin` with retry loop + Android Moonlight V+ remote PIN approval.
- `overlay/app/easydesk/hostconfigmanager.{h,cpp}` — Local Apollo/Sunshine `/api/config` reader/writer + OS-native elevated host service setup launcher.
- `tests/test_easydesk.cpp` + `tests/tests.pro` — Compile and execute QtTest suite on Ubuntu build server; assert 100% pass.

### Task 3: Moonlight-Qt Integration (`EasyDeskController` + QML UI + Overlay Script)
- `overlay/app/easydesk/easydeskcontroller.{h,cpp}` — Bridge between `EasyTierManager`, `AutoPairManager`, `HostConfigManager`, and Moonlight's `ComputerManager` + `Session` launcher.
- `overlay/app/easydesk/qml/` — `EasyDeskTopBar.qml`, `EasyDeskLoginDialog.qml`, `EasyDeskDeviceView.qml`, `EasyDeskHostConfigDialog.qml`, `EasyDeskMobileDialog.qml`.
- `scripts/apply-easydesk-overlay.py` — Deterministic, idempotent overlay & source patcher targeting `moonlight-qt`.

### Task 4: Linux Compile, Verification & AppImage Packaging (`10.2.3.177`)
- Run `scripts/apply-easydesk-overlay.py` on `/root/easydesk/moonlight-qt`.
- Compile with `qmake6` + `make -j$(nproc)` on 36 cores and verify zero build errors.
- Package `EasyDesk-x86_64.AppImage` via `scripts/build-linux-appimage.sh` (bundling `easytier-core`, `easytier-cli`, `deploy/linux-host-install.sh`) and copy artifact to local `dist/`.

### Task 5: Windows NSIS Packaging, Deployment Scripts & GitHub Actions CI
- Finalize `deploy/vps-install.sh`, `deploy/linux-host-install.sh`, `packaging/windows/easydesk-host-config.ps1`, `packaging/windows/easydesk.nsi`.
- Finalize `.github/workflows/build-easydesk.yml` matching upstream `moonlight-qt` Windows MSVC + Qt6 build steps to automatically produce `EasyDesk-Setup-x64.exe` and `EasyDesk-x86_64.AppImage`.
- Verify all scripts (`bash -n`, PowerShell syntax check, Python script tests, QtTest suite, AppImage smoke check) and commit clean repository.
