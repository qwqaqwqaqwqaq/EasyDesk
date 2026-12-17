import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    implicitHeight: 56
    color: "#141923"
    border.color: "#252F42"
    border.width: 1

    signal openLoginRequested()
    signal openHostConfigRequested()
    signal openMobileDialogRequested()
    signal openAdvancedSettingsRequested()

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        // Brand + status dot
        RowLayout {
            spacing: 8

            Rectangle {
                width: 10
                height: 10
                radius: 5
                color: {
                    if (!EasyDesk.loggedIn) return "#64748B"
                    if (EasyDesk.connecting) return "#F59E0B"
                    if (EasyDesk.connected) return "#22C55E"
                    return "#EF4444"
                }
            }

            Label {
                text: "EasyDesk"
                font.pixelSize: 16
                font.bold: true
                color: "#F8FAFC"
            }

            Rectangle {
                radius: 4
                color: "#1E293B"
                border.color: "#334155"
                border.width: 1
                implicitHeight: 24
                implicitWidth: statusLbl.implicitWidth + 16

                Label {
                    id: statusLbl
                    anchors.centerIn: parent
                    font.pixelSize: 12
                    color: EasyDesk.connected ? "#86EFAC" : "#CBD5E1"
                    text: {
                        if (!EasyDesk.loggedIn) return "未登录账号"
                        if (EasyDesk.connected && EasyDesk.localVirtualIp.length > 0)
                            return EasyDesk.username + "  |  本机 " + EasyDesk.localVirtualIp
                        return EasyDesk.statusText
                    }
                }
            }

            Label {
                visible: EasyDesk.loggedIn && EasyDesk.vpsUrl.length > 0
                text: "VPS: " + EasyDesk.vpsUrl
                font.pixelSize: 12
                color: "#94A3B8"
                elide: Text.ElideRight
                Layout.maximumWidth: 240
            }
        }

        Item { Layout.fillWidth: true }

        // Action buttons
        Button {
            text: EasyDesk.loggedIn ? "切换账号" : "账号登录"
            highlighted: !EasyDesk.loggedIn
            onClicked: root.openLoginRequested()
        }

        Button {
            text: "刷新设备"
            enabled: EasyDesk.loggedIn
            onClicked: EasyDesk.refreshDevices()
        }

        Button {
            text: "配置中心"
            onClicked: root.openHostConfigRequested()
        }

        Button {
            text: "安卓 Moonlight V+"
            enabled: EasyDesk.loggedIn
            onClicked: root.openMobileDialogRequested()
        }

        Button {
            visible: EasyDesk.loggedIn
            text: "退出"
            onClicked: EasyDesk.logout()
        }
    }
}
