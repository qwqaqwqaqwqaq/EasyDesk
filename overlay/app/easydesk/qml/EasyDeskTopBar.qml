import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    implicitHeight: 60
    color: "#141923"
    border.color: "#252F42"
    border.width: 1

    signal openLoginRequested()
    signal openHostConfigRequested()
    signal openMobileDialogRequested()
    signal openAddHostRequested()

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 10

        // Brand + Mode Switcher + Status
        RowLayout {
            spacing: 10

            Rectangle {
                width: 10
                height: 10
                radius: 5
                color: {
                    if (EasyDesk.isLanMode) {
                        return EasyDesk.externalEasyTierDetected ? "#22C55E" : "#38BDF8"
                    }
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

            // Instant 2-Mode Switcher Pill
            Rectangle {
                radius: 6
                color: "#0F131B"
                border.color: "#334155"
                border.width: 1
                implicitHeight: 32
                implicitWidth: modeRow.implicitWidth + 6

                RowLayout {
                    id: modeRow
                    anchors.centerIn: parent
                    spacing: 2

                    Rectangle {
                        radius: 4
                        implicitHeight: 26
                        implicitWidth: etModeLbl.implicitWidth + 16
                        color: !EasyDesk.isLanMode ? "#2563EB" : "transparent"

                        Label {
                            id: etModeLbl
                            anchors.centerIn: parent
                            text: "EasyTier 组网"
                            font.pixelSize: 12
                            font.bold: !EasyDesk.isLanMode
                            color: !EasyDesk.isLanMode ? "#FFFFFF" : "#94A3B8"
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: EasyDesk.setNetworkMode("easytier")
                        }
                    }

                    Rectangle {
                        radius: 4
                        implicitHeight: 26
                        implicitWidth: lanModeLbl.implicitWidth + 16
                        color: EasyDesk.isLanMode ? "#0284C7" : "transparent"

                        Label {
                            id: lanModeLbl
                            anchors.centerIn: parent
                            text: "内网 / 复用组网"
                            font.pixelSize: 12
                            font.bold: EasyDesk.isLanMode
                            color: EasyDesk.isLanMode ? "#FFFFFF" : "#94A3B8"
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: EasyDesk.setNetworkMode("lan")
                        }
                    }
                }
            }

            // Live status pill
            Rectangle {
                radius: 4
                color: "#1E293B"
                border.color: "#334155"
                border.width: 1
                implicitHeight: 26
                implicitWidth: Math.min(statusLbl.implicitWidth + 16, 280)

                Label {
                    id: statusLbl
                    anchors.centerIn: parent
                    width: parent.width - 12
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: EasyDesk.isLanMode
                           ? (EasyDesk.externalEasyTierDetected ? "#86EFAC" : "#7DD3FC")
                           : (EasyDesk.connected ? "#86EFAC" : "#CBD5E1")
                    text: {
                        if (EasyDesk.isLanMode) return EasyDesk.statusText
                        if (!EasyDesk.loggedIn) return "未登录账号"
                        if (EasyDesk.connected && EasyDesk.localVirtualIp.length > 0)
                            return EasyDesk.username + "  |  " + EasyDesk.localVirtualIp
                        return EasyDesk.statusText
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Action buttons
        Button {
            visible: EasyDesk.isLanMode
            text: "+ 添加主机 IP"
            highlighted: true
            onClicked: root.openAddHostRequested()
        }

        Button {
            text: EasyDesk.isLanMode
                  ? (EasyDesk.hasAccountCredentials ? "配对账号" : "设置自动配对账号")
                  : (EasyDesk.loggedIn ? "切换账号" : "账号登录")
            highlighted: !EasyDesk.isLanMode && !EasyDesk.loggedIn
            onClicked: root.openLoginRequested()
        }

        Button {
            text: "刷新"
            enabled: EasyDesk.isLanMode || EasyDesk.loggedIn
            onClicked: EasyDesk.refreshDevices()
        }

        Button {
            text: "配置中心"
            onClicked: root.openHostConfigRequested()
        }

        Button {
            visible: !EasyDesk.isLanMode
            text: "安卓 Moonlight V+"
            enabled: EasyDesk.loggedIn
            onClicked: root.openMobileDialogRequested()
        }

        Button {
            visible: !EasyDesk.isLanMode && EasyDesk.loggedIn
            text: "退出"
            onClicked: EasyDesk.logout()
        }
    }
}
