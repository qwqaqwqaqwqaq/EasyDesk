import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

import StreamingPreferences 1.0

Dialog {
    id: cfgDialog
    title: "EasyDesk 配置中心（主控串流 + 本机被控服务）"
    modal: true
    standardButtons: Dialog.Close
    width: Math.min(640, parent ? parent.width - 40 : 640)
    height: Math.min(580, parent ? parent.height - 40 : 580)
    anchors.centerIn: parent

    signal openFullMoonlightSettings()

    property string feedbackMsg: ""
    property bool feedbackOk: true

    onOpened: {
        feedbackMsg = ""
        loadClientPrefs()
        if (EasyDesk.loggedIn) {
            EasyDesk.hostConfigManager.fetchConfig()
        }
    }

    function loadClientPrefs() {
        var resKey = StreamingPreferences.width + "x" + StreamingPreferences.height
        var resList = ["1280x720", "1920x1080", "2560x1440", "3840x2160"]
        var idx = resList.indexOf(resKey)
        resCombo.currentIndex = idx >= 0 ? idx : 1

        var fpsList = [30, 60, 90, 120, 144]
        var fIdx = fpsList.indexOf(StreamingPreferences.fps)
        fpsCombo.currentIndex = fIdx >= 0 ? fIdx : 1

        bitrateSlider.value = Math.max(2, Math.min(100, Math.round(StreamingPreferences.bitrateKbps / 1000)))
        winModeCombo.currentIndex = StreamingPreferences.windowMode === StreamingPreferences.WM_FULLSCREEN ? 0 :
                                    (StreamingPreferences.windowMode === StreamingPreferences.WM_FULLSCREEN_DESKTOP ? 1 : 2)
        var vcc = StreamingPreferences.videoCodecConfig
        codecCombo.currentIndex = (vcc === StreamingPreferences.VCC_FORCE_H264) ? 1 :
                                  (vcc === StreamingPreferences.VCC_FORCE_HEVC ? 2 :
                                  (vcc === StreamingPreferences.VCC_FORCE_AV1 ? 3 : 0))
        vdsCheck.checked = StreamingPreferences.enableVsync
        captureKeysCheck.checked = StreamingPreferences.captureSysKeysMode !== StreamingPreferences.CSK_OFF
    }

    function applyClientPrefs() {
        var parts = resCombo.currentText.split("x")
        if (parts.length === 2) {
            StreamingPreferences.width = parseInt(parts[0])
            StreamingPreferences.height = parseInt(parts[1])
        }
        StreamingPreferences.fps = parseInt(fpsCombo.currentText)
        StreamingPreferences.bitrateKbps = Math.round(bitrateSlider.value) * 1000
        if (winModeCombo.currentIndex === 0) {
            StreamingPreferences.windowMode = StreamingPreferences.WM_FULLSCREEN
        } else if (winModeCombo.currentIndex === 1) {
            StreamingPreferences.windowMode = StreamingPreferences.WM_FULLSCREEN_DESKTOP
        } else {
            StreamingPreferences.windowMode = StreamingPreferences.WM_WINDOWED
        }
        if (codecCombo.currentIndex === 1) {
            StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_FORCE_H264
        } else if (codecCombo.currentIndex === 2) {
            StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_FORCE_HEVC
        } else if (codecCombo.currentIndex === 3) {
            StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_FORCE_AV1
        } else {
            StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_AUTO
        }
        StreamingPreferences.enableVsync = vdsCheck.checked
        StreamingPreferences.captureSysKeysMode = captureKeysCheck.checked
                                                  ? StreamingPreferences.CSK_FULLSCREEN
                                                  : StreamingPreferences.CSK_OFF
        StreamingPreferences.save()
        feedbackOk = true
        feedbackMsg = "主控串流配置已保存（下次连接立即生效）"
    }

    Connections {
        target: EasyDesk.hostConfigManager
        function onHostConfigChanged() {
            var hc = EasyDesk.hostConfigManager.hostConfig
            hostNameField.text = hc["sunshine_name"] || EasyDesk.machineName
            var enc = hc["encoder"] || ""
            var encVals = ["", "nvenc", "quicksync", "amdvce", "vaapi", "software"]
            var eIdx = encVals.indexOf(enc)
            encoderCombo.currentIndex = eIdx >= 0 ? eIdx : 0

            var hevc = String(hc["hevc_mode"] !== undefined ? hc["hevc_mode"] : "0")
            hevcCombo.currentIndex = hevc === "1" ? 1 : (hevc === "2" ? 2 : 0)

            var av1 = String(hc["av1_mode"] !== undefined ? hc["av1_mode"] : "0")
            av1Combo.currentIndex = av1 === "1" ? 1 : (av1 === "2" ? 2 : 0)

            headlessCheck.checked = String(hc["headless_mode"] || "") === "enabled" || hc["headless_mode"] === true
        }
        function onConfigSaved(success, message) {
            cfgDialog.feedbackOk = success
            cfgDialog.feedbackMsg = message
        }
        function onHostHelperFinished(success, message) {
            cfgDialog.feedbackOk = success
            cfgDialog.feedbackMsg = message
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        TabBar {
            id: tabBar
            Layout.fillWidth: true
            TabButton { text: "主控串流配置" }
            TabButton { text: "本机被控服务 (Apollo/Sunshine)" }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabBar.currentIndex

            // Tab 0: Client Streaming Common Config
            ScrollView {
                clip: true
                ColumnLayout {
                    width: cfgDialog.availableWidth - 16
                    spacing: 12

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 14
                        rowSpacing: 10

                        Label { text: "串流分辨率:" }
                        ComboBox {
                            id: resCombo
                            Layout.fillWidth: true
                            model: ["1280x720", "1920x1080", "2560x1440", "3840x2160"]
                        }

                        Label { text: "目标帧率 (FPS):" }
                        ComboBox {
                            id: fpsCombo
                            Layout.fillWidth: true
                            model: ["30", "60", "90", "120", "144"]
                        }

                        Label { text: "视频码率: " + Math.round(bitrateSlider.value) + " Mbps" }
                        Slider {
                            id: bitrateSlider
                            Layout.fillWidth: true
                            from: 2
                            to: 100
                            stepSize: 2
                            value: 20
                        }

                        Label { text: "显示模式:" }
                        ComboBox {
                            id: winModeCombo
                            Layout.fillWidth: true
                            model: ["独占全屏", "无边框全屏窗口", "普通窗口"]
                        }

                        Label { text: "视频编码格式:" }
                        ComboBox {
                            id: codecCombo
                            Layout.fillWidth: true
                            model: ["自动推荐", "H.264", "HEVC (H.265)", "AV1"]
                        }
                    }

                    CheckBox {
                        id: vdsCheck
                        text: "开启垂直同步 (V-Sync，减少画面撕裂)"
                    }

                    CheckBox {
                        id: captureKeysCheck
                        text: "全屏时透传系统快捷键 (Alt+Tab / Win 键)"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        spacing: 10

                        Button {
                            text: "打开 Moonlight 全部高级设置..."
                            onClicked: {
                                cfgDialog.close()
                                cfgDialog.openFullMoonlightSettings()
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            text: "保存主控配置"
                            highlighted: true
                            onClicked: applyClientPrefs()
                        }
                    }
                }
            }

            // Tab 1: Local Host Service & Config
            ScrollView {
                clip: true
                ColumnLayout {
                    width: cfgDialog.availableWidth - 16
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        radius: 6
                        color: "#1E293B"
                        border.color: EasyDesk.hostConfigManager.hostReachable ? "#22C55E" : "#475569"
                        implicitHeight: statusCol.implicitHeight + 20

                        ColumnLayout {
                            id: statusCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6

                            Label {
                                font.bold: true
                                color: EasyDesk.hostConfigManager.hostReachable ? "#86EFAC" : "#FCD34D"
                                text: EasyDesk.hostConfigManager.statusMessage
                            }

                            RowLayout {
                                spacing: 8
                                Button {
                                    text: "一键配置 / 同步开机被控服务"
                                    highlighted: true
                                    enabled: EasyDesk.loggedIn && !EasyDesk.hostConfigManager.busy
                                    onClicked: EasyDesk.installOrSyncHostService()
                                }
                                Button {
                                    text: "重新检测"
                                    enabled: EasyDesk.loggedIn && !EasyDesk.hostConfigManager.busy
                                    onClicked: EasyDesk.hostConfigManager.fetchConfig()
                                }
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 14
                        rowSpacing: 10
                        enabled: EasyDesk.hostConfigManager.hostReachable && !EasyDesk.hostConfigManager.busy

                        Label { text: "本机显示名称:" }
                        TextField {
                            id: hostNameField
                            Layout.fillWidth: true
                            selectByMouse: true
                        }

                        Label { text: "硬件编码器:" }
                        ComboBox {
                            id: encoderCombo
                            Layout.fillWidth: true
                            model: ["自动检测", "NVIDIA NVENC", "Intel QuickSync", "AMD AMF", "Linux VAAPI", "CPU 软件编码"]
                        }

                        Label { text: "HEVC (H.265):" }
                        ComboBox {
                            id: hevcCombo
                            Layout.fillWidth: true
                            model: ["自动 (0)", "禁用 (1)", "强制支持 (2)"]
                        }

                        Label { text: "AV1 编码:" }
                        ComboBox {
                            id: av1Combo
                            Layout.fillWidth: true
                            model: ["自动 (0)", "禁用 (1)", "强制支持 (2)"]
                        }
                    }

                    CheckBox {
                        id: headlessCheck
                        enabled: EasyDesk.hostConfigManager.hostReachable && !EasyDesk.hostConfigManager.busy
                        text: "启用无头 / 虚拟显示器模式（Apollo 熄屏与无显示器串流推荐）"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        Button {
                            text: "保存被控端配置"
                            highlighted: true
                            enabled: EasyDesk.hostConfigManager.hostReachable && !EasyDesk.hostConfigManager.busy
                            onClicked: {
                                var encVals = ["", "nvenc", "quicksync", "amdvce", "vaapi", "software"]
                                EasyDesk.hostConfigManager.saveConfig({
                                    "sunshine_name": hostNameField.text.trim(),
                                    "encoder": encVals[encoderCombo.currentIndex],
                                    "hevc_mode": String(hevcCombo.currentIndex),
                                    "av1_mode": String(av1Combo.currentIndex),
                                    "headless_mode": headlessCheck.checked ? "enabled" : "disabled"
                                })
                            }
                        }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: cfgDialog.feedbackMsg.length > 0
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            color: cfgDialog.feedbackOk ? "#4ADE80" : "#F87171"
            text: cfgDialog.feedbackMsg
        }
    }
}
