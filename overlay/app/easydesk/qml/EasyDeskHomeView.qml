import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

import ComputerManager 1.0

Item {
    id: homeRoot
    objectName: "EasyDesk"
    focus: true

    StackView.onActivated: {
        Qt.callLater(function() {
            if (typeof toolBar !== "undefined" && toolBar) {
                toolBar.visible = false
            }
        })
    }

    StackView.onDeactivating: {
        if (typeof toolBar !== "undefined" && toolBar) {
            toolBar.visible = true
        }
    }

    Component.onCompleted: {
        EasyDesk.attachComputerManager(ComputerManager)
        if (!EasyDesk.isLanMode && !EasyDesk.loggedIn && !EasyDesk.connecting && EasyDesk.vpsUrl.length === 0) {
            loginDialog.open()
        }
    }

    Connections {
        target: EasyDesk

        function onLaunchPendingStream(appName, isResume) {
            var sess = EasyDesk.takePendingSession()
            if (!sess) return
            var component = Qt.createComponent("qrc:/gui/StreamSegue.qml")
            if (component.status === Component.Ready) {
                var segue = component.createObject(stackView, {
                    "appName": appName,
                    "session": sess,
                    "isResume": isResume
                })
                stackView.push(segue)
            } else {
                console.error("Failed to load StreamSegue.qml:", component.errorString())
            }
        }

        function onOpenAppViewRequested(computerIndex, computerName) {
            var component = Qt.createComponent("qrc:/gui/AppView.qml")
            if (component.status === Component.Ready) {
                var appView = component.createObject(stackView, {
                    "computerIndex": computerIndex,
                    "objectName": computerName
                })
                stackView.push(appView)
            } else {
                console.error("Failed to load AppView.qml:", component.errorString())
            }
        }

        function onManualPinFallbackRequired(hostIp, pin, reason) {
            manualPinDialog.hostIp = hostIp
            manualPinDialog.pin = pin
            manualPinDialog.reason = reason
            manualPinDialog.open()
        }
    }

    EasyDeskDeviceView {
        anchors.fill: parent

        onOpenLoginRequested: loginDialog.open()
        onOpenHostConfigRequested: hostConfigDialog.open()
        onOpenMobileDialogRequested: mobileDialog.open()
        onOpenAddHostRequested: addHostDialog.open()
        onSwitchToClassicPcViewRequested: {
            stackView.push("qrc:/gui/PcView.qml")
        }
        onConnectDeviceRequested: function(ipv4, openAppListOnly) {
            EasyDesk.connectToDevice(ipv4, openAppListOnly)
        }
    }

    EasyDeskLoginDialog {
        id: loginDialog
    }

    EasyDeskHostConfigDialog {
        id: hostConfigDialog
        onOpenFullMoonlightSettings: {
            stackView.push("qrc:/gui/SettingsView.qml")
        }
    }

    EasyDeskMobileDialog {
        id: mobileDialog
    }

    Dialog {
        id: addHostDialog
        title: "添加内网 / 现有虚拟网主机 IP"
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: Math.min(440, parent.width - 40)
        anchors.centerIn: parent

        onOpened: {
            addHostField.text = ""
            addHostField.forceActiveFocus()
        }

        onAccepted: {
            if (addHostField.text.trim().length > 0) {
                EasyDesk.addManualHost(addHostField.text.trim())
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: "#94A3B8"
                text: "支持直接输入局域网 IP（如 192.168.1.100）或电脑已有 EasyTier / ZeroTier / Tailscale 分配的虚拟 IP（如 10.126.126.2）。"
            }

            TextField {
                id: addHostField
                Layout.fillWidth: true
                placeholderText: "例如：192.168.1.100 或 10.126.126.2"
                selectByMouse: true
                onAccepted: addHostDialog.accept()
            }
        }
    }

    Dialog {
        id: manualPinDialog
        title: "请输入 4 位配对 PIN 码"
        modal: true
        standardButtons: Dialog.Ok
        width: Math.min(440, parent.width - 40)
        anchors.centerIn: parent

        property string hostIp: ""
        property string pin: ""
        property string reason: ""

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#FCD34D"
                text: manualPinDialog.reason
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "请在目标电脑（" + manualPinDialog.hostIp + "）的 Sunshine / Apollo 网页后台输入以下 4 位 PIN 码："
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: manualPinDialog.pin
                font.pixelSize: 32
                font.bold: true
                color: "#38BDF8"
            }
        }
    }
}
