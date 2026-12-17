#!/usr/bin/env python3
"""Deterministically applies the EasyDesk C++/QML overlay onto a Moonlight-Qt checkout.

Idempotent: safe to re-run repeatedly during iterative development and CI builds.
"""

from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path


def copy_overlay(overlay_dir: Path, moonlight_dir: Path) -> None:
    src = overlay_dir / "app" / "easydesk"
    dst = moonlight_dir / "app" / "easydesk"
    if not src.is_dir():
        raise FileNotFoundError(f"Missing overlay directory: {src}")
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(src, dst)
    print(f"[overlay] Copied {src} -> {dst}")


def patch_app_pro(moonlight_dir: Path) -> None:
    pro_path = moonlight_dir / "app" / "app.pro"
    text = pro_path.read_text(encoding="utf-8")

    marker = "# --- EASYDESK_OVERLAY_BEGIN ---"
    if marker in text:
        print("[overlay] app/app.pro already patched")
        return

    snippet = """
# --- EASYDESK_OVERLAY_BEGIN ---
win32-msvc: QMAKE_CXXFLAGS += /utf-8
INCLUDEPATH += $$PWD/easydesk
SOURCES += \\
    easydesk/authderivation.cpp \\
    easydesk/easytierpeerparser.cpp \\
    easydesk/easytiermanager.cpp \\
    easydesk/easytierdevicemodel.cpp \\
    easydesk/autopairmanager.cpp \\
    easydesk/hostconfigmanager.cpp \\
    easydesk/easydeskcontroller.cpp

HEADERS += \\
    easydesk/authderivation.h \\
    easydesk/easytierdevice.h \\
    easydesk/easytierpeerparser.h \\
    easydesk/easytiermanager.h \\
    easydesk/easytierdevicemodel.h \\
    easydesk/autopairmanager.h \\
    easydesk/hostconfigmanager.h \\
    easydesk/easydeskcontroller.h
# --- EASYDESK_OVERLAY_END ---
"""
    pro_path.write_text(text + snippet, encoding="utf-8")
    print("[overlay] Patched app/app.pro")


def patch_qml_qrc(moonlight_dir: Path) -> None:
    qrc_path = moonlight_dir / "app" / "qml.qrc"
    text = qrc_path.read_text(encoding="utf-8")
    if "easydesk/qml/EasyDeskHomeView.qml" in text:
        print("[overlay] app/qml.qrc already patched")
        return

    entries = """        <file>easydesk/qml/EasyDeskHomeView.qml</file>
        <file>easydesk/qml/EasyDeskDeviceView.qml</file>
        <file>easydesk/qml/EasyDeskTopBar.qml</file>
        <file>easydesk/qml/EasyDeskLoginDialog.qml</file>
        <file>easydesk/qml/EasyDeskHostConfigDialog.qml</file>
        <file>easydesk/qml/EasyDeskMobileDialog.qml</file>
    </qresource>"""

    if "</qresource>" not in text:
        raise RuntimeError("Could not locate </qresource> in app/qml.qrc")

    text = text.replace("    </qresource>", entries, 1)
    qrc_path.write_text(text, encoding="utf-8")
    print("[overlay] Patched app/qml.qrc")


def patch_main_cpp(moonlight_dir: Path) -> None:
    main_path = moonlight_dir / "app" / "main.cpp"
    text = main_path.read_text(encoding="utf-8")

    # 1. Include EasyDeskController header
    inc_line = '#include "easydesk/easydeskcontroller.h"'
    if inc_line not in text:
        anchor = '#include "backend/computermanager.h"'
        if anchor not in text:
            raise RuntimeError(f"Anchor not found in app/main.cpp: {anchor}")
        text = text.replace(anchor, anchor + "\n" + inc_line, 1)

    # 2. Switch NormalStartRequested initialView to EasyDeskHomeView.qml
    old_view = 'initialView = "qrc:/gui/PcView.qml";'
    new_view = 'initialView = "qrc:/easydesk/qml/EasyDeskHomeView.qml";'
    if new_view not in text:
        if old_view not in text:
            raise RuntimeError(f"Initial view line not found in app/main.cpp: {old_view}")
        text = text.replace(old_view, new_view, 1)

    # 3. Expose EasyDeskController and helper QObject types to QML
    ctx_marker = 'engine.rootContext()->setContextProperty("EasyDesk"'
    if ctx_marker not in text:
        anchor = 'engine.rootContext()->setContextProperty("initialView", initialView);'
        if anchor not in text:
            raise RuntimeError(f"Context property anchor not found in app/main.cpp: {anchor}")
        inject = (
            'qmlRegisterUncreatableType<EasyDesk::EasyTierDeviceModel>("EasyDesk", 1, 0, "EasyTierDeviceModel", "Managed by EasyDesk");\n'
            '        qmlRegisterUncreatableType<EasyDesk::HostConfigManager>("EasyDesk", 1, 0, "HostConfigManager", "Managed by EasyDesk");\n'
            '        auto* easyDeskController = new EasyDesk::EasyDeskController(&app);\n'
            '        engine.rootContext()->setContextProperty("EasyDesk", easyDeskController);\n'
            '        ' + anchor
        )
        text = text.replace(anchor, inject, 1)

    main_path.write_text(text, encoding="utf-8")
    print("[overlay] Patched app/main.cpp")


def patch_win_build_script(moonlight_dir: Path) -> None:
    bat_path = moonlight_dir / "scripts" / "build-arch.bat"
    if not bat_path.is_file():
        return
    text = bat_path.read_text(encoding="utf-8")
    extra_qmldir = r"--qmldir %SOURCE_ROOT%\app\easydesk\qml"
    if extra_qmldir in text:
        print("[overlay] scripts/build-arch.bat already patched")
        return
    anchor = r"--qmldir %SOURCE_ROOT%\app\gui"
    if anchor in text:
        text = text.replace(anchor, f"{anchor} {extra_qmldir}", 1)
        bat_path.write_text(text, encoding="utf-8")
        print("[overlay] Patched scripts/build-arch.bat (added EasyDesk qmldir)")


def main() -> int:
    parser = argparse.ArgumentParser(description="Apply EasyDesk overlay onto Moonlight-Qt.")
    parser.add_argument("--moonlight-dir", required=True, type=Path)
    parser.add_argument("--overlay-dir", required=True, type=Path)
    args = parser.parse_args()

    copy_overlay(args.overlay_dir.resolve(), args.moonlight_dir.resolve())
    patch_app_pro(args.moonlight_dir.resolve())
    patch_qml_qrc(args.moonlight_dir.resolve())
    patch_main_cpp(args.moonlight_dir.resolve())
    patch_win_build_script(args.moonlight_dir.resolve())
    print("[overlay] EasyDesk overlay applied successfully.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
