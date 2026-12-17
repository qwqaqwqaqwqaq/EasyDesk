import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: root

    signal openLoginRequested()
    signal openHostConfigRequested()
    signal openMobileDialogRequested()
    signal switchToClassicPcViewRequested()
    signal connectDeviceRequested(string ipv4, bool openAppListOnly)

    Rectangle {
        anchors.fill: parent
        color: "#0F131B"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        EasyDeskTopBar {
            Layout.fillWidth: true
            onOpenLoginRequested: root.openLoginRequested()
            onOpenHostConfigRequested: root.openHostConfigRequested()
            onOpenMobileDialogRequested: root.openMobileDialogRequested()
        }

        // Error / Status Banner
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 10
            visible: EasyDesk.errorMessage.length > 0 || EasyDesk.activityMessage.length > 0
            radius: 6
            color: EasyDesk.errorMessage.length > 0 ? "#3B1820" : "#17253B"
            border.color: EasyDesk.errorMessage.length > 0 ? "#EF4444" : "#3B82F6"
            implicitHeight: bannerRow.implicitHeight + 16

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 10

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    color: EasyDesk.errorMessage.length > 0 ? "#FCA5A5" : "#93C5FD"
                    text: EasyDesk.errorMessage.length > 0 ? EasyDesk.errorMessage : EasyDesk.activityMessage
                }

                Button {
                    visible: EasyDesk.errorMessage.indexOf("权限") >= 0 || EasyDesk.errorMessage.indexOf("服务") >= 0
                    text: "一键配置后台服务"
                    highlighted: true
                    onClicked: root.openHostConfigRequested()
                }

                Button {
                    visible: EasyDesk.errorMessage.length > 0
                    text: "关闭"
                    onClicked: EasyDesk.clearError()
                }
            }
        }

        // Main Area: Not Logged In Hero OR Device Grid
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16

            // State 1: Not Logged In
            Rectangle {
                visible: !EasyDesk.loggedIn
                anchors.centerIn: parent
                width: Math.min(460, parent.width - 24)
                implicitHeight: heroCol.implicitHeight + 48
                radius: 12
                color: "#161C28"
                border.color: "#273145"
                border.width: 1

                ColumnLayout {
                    id: heroCol
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 14

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: "EasyDesk P2P 远程桌面"
                        font.pixelSize: 22
                        font.bold: true
                        color: "#F8FAFC"
                    }

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#94A3B8"
                        text: "使用你的自建 VPS 与账号密码登录，自动发现账号下的所有 Windows / Linux 电脑并 P2P 直连，无需设备码、无需动态密码。"
                    }

                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 6
                        implicitWidth: 220
                        implicitHeight: 40
                        text: "登录账号并连接设备"
                        highlighted: true
                        onClicked: root.openLoginRequested()
                    }

                    Button {
                        Layout.alignment: Qt.AlignHCenter
                        flat: true
                        text: "暂不登录，进入原版 Moonlight 局域网视图"
                        onClicked: root.switchToClassicPcViewRequested()
                    }
                }
            }

            // State 2: Logged In — Waiting for first peer or Empty list
            Rectangle {
                visible: EasyDesk.loggedIn && EasyDesk.deviceModel.count === 0
                anchors.centerIn: parent
                width: Math.min(500, parent.width - 24)
                implicitHeight: emptyCol.implicitHeight + 40
                radius: 12
                color: "#161C28"
                border.color: "#273145"

                ColumnLayout {
                    id: emptyCol
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 10

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        font.pixelSize: 16
                        font.bold: true
                        color: "#F8FAFC"
                        text: EasyDesk.connected ? "当前账号下暂无其他在线设备" : "正在连接自建 VPS 并接入虚拟网..."
                    }

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#94A3B8"
                        text: EasyDesk.connected
                              ? ("本机已分配虚拟 IP：" + (EasyDesk.localVirtualIp || "分配中") + "\n请在其他 Windows / Linux 电脑上使用相同 VPS 与账号密码登录（或运行被控端脚本），设备将自动出现在这里。")
                              : EasyDesk.statusText
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10
                        Button {
                            text: "刷新设备列表"
                            onClicked: EasyDesk.refreshDevices()
                        }
                        Button {
                            text: "配置本机被控服务"
                            highlighted: true
                            onClicked: root.openHostConfigRequested()
                        }
                    }
                }
            }

            // State 3: Logged In — Device Card Grid
            ColumnLayout {
                visible: EasyDesk.loggedIn && EasyDesk.deviceModel.count > 0
                anchors.fill: parent
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: "我的设备（在线 " + EasyDesk.deviceModel.onlineCount + " / 共 " + EasyDesk.deviceModel.count + " 台）"
                        font.pixelSize: 15
                        font.bold: true
                        color: "#E2E8F0"
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        flat: true
                        text: "切换到原版 Moonlight 主机视图"
                        onClicked: root.switchToClassicPcViewRequested()
                    }
                }

                GridView {
                    id: deviceGrid
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: EasyDesk.deviceModel

                    property int minCardWidth: 290
                    property int cols: Math.max(1, Math.floor(width / minCardWidth))
                    cellWidth: Math.floor(width / cols)
                    cellHeight: 166

                    ScrollBar.vertical: ScrollBar {}

                    delegate: Item {
                        width: deviceGrid.cellWidth
                        height: deviceGrid.cellHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 6
                            radius: 10
                            color: model.online ? "#171E2C" : "#131720"
                            border.color: cardMouse.containsMouse && model.online ? "#3B82F6" : "#263147"
                            border.width: 1

                            MouseArea {
                                id: cardMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton
                                onDoubleClicked: {
                                    if (model.online && !model.pairingBusy) {
                                        root.connectDeviceRequested(model.ipv4, false)
                                    }
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 8

                                // Header: dot + hostname + route pill
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        width: 10
                                        height: 10
                                        radius: 5
                                        color: model.online ? "#22C55E" : "#475569"
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: model.hostname
                                        font.pixelSize: 16
                                        font.bold: true
                                        color: model.online ? "#F8FAFC" : "#94A3B8"
                                        elide: Text.ElideRight
                                    }

                                    Rectangle {
                                        radius: 4
                                        implicitHeight: 22
                                        implicitWidth: routeBadgeLbl.implicitWidth + 12
                                        color: !model.online ? "#1E293B" : (model.isP2p ? "#143524" : "#3B2A12")
                                        border.color: !model.online ? "#334155" : (model.isP2p ? "#22C55E" : "#F59E0B")

                                        Label {
                                            id: routeBadgeLbl
                                            anchors.centerIn: parent
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: !model.online ? "#94A3B8" : (model.isP2p ? "#86EFAC" : "#FCD34D")
                                            text: !model.online ? "离线" : (model.isP2p ? "P2P 直连" : "VPS 中继")
                                        }
                                    }
                                }

                                // Meta line: IP + latency + protocol
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    Label {
                                        text: model.ipv4
                                        font.pixelSize: 12
                                        color: "#94A3B8"
                                    }

                                    Label {
                                        visible: model.online
                                        text: "延迟 " + model.latencyText + (model.tunnelProto.length > 0 ? (" · " + model.tunnelProto) : "")
                                        font.pixelSize: 12
                                        color: "#CBD5E1"
                                    }

                                    Label {
                                        visible: !model.online
                                        text: model.lastSeenText
                                        font.pixelSize: 12
                                        color: "#64748B"
                                    }

                                    Item { Layout.fillWidth: true }
                                }

                                // Pairing state hint
                                Label {
                                    font.pixelSize: 11
                                    color: model.pairingBusy ? "#60A5FA" : (model.paired ? "#38BDF8" : "#64748B")
                                    text: {
                                        if (model.pairingBusy) return "正在自动静默配对，请稍候..."
                                        if (!model.online) return "设备当前不在线（开机连网后自动上线）"
                                        return model.paired ? "已完成密钥信任 · 点击即刻直连" : "首次连接将自动完成免 PIN 配对"
                                    }
                                }

                                Item { Layout.fillHeight: true }

                                // Bottom action buttons
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Button {
                                        Layout.fillWidth: true
                                        highlighted: model.online
                                        enabled: model.online && !model.pairingBusy
                                        text: model.pairingBusy ? "配对中..." : (model.online ? "一键连接桌面" : "设备离线")
                                        onClicked: root.connectDeviceRequested(model.ipv4, false)
                                    }

                                    Button {
                                        visible: model.online
                                        enabled: !model.pairingBusy
                                        text: "应用列表"
                                        onClicked: root.connectDeviceRequested(model.ipv4, true)
                                    }

                                    Button {
                                        visible: !model.online
                                        text: "移除"
                                        onClicked: EasyDesk.removeOfflineDevice(model.ipv4)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
