import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Dialog {
    id: mobileDialog
    title: "安卓 Moonlight V+ 无缝接入 & 远程 PIN 授权"
    modal: true
    standardButtons: Dialog.Close
    width: Math.min(560, parent ? parent.width - 40 : 560)
    anchors.centerIn: parent

    property string approveStatus: ""
    property bool approveOk: false

    Connections {
        target: EasyDesk
        function onMobilePinResult(hostIp, success, message) {
            mobileDialog.approveOk = success
            mobileDialog.approveStatus = hostIp + "：" + message
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            color: "#CBD5E1"
            text: "安卓端安装开源 Moonlight V+（内置 EasyTier）后，在组网设置填入以下完全标准的 EasyTier 参数，即可直连同账号下所有 Windows 与 Linux 电脑："
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 8
            rowSpacing: 8

            Label { text: "VPS 节点:"; color: "#94A3B8" }
            TextField {
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                text: EasyDesk.vpsUrl
            }
            Button {
                text: "复制"
                onClicked: EasyDesk.copyToClipboard(EasyDesk.vpsUrl)
            }

            Label { text: "网络名称:"; color: "#94A3B8" }
            TextField {
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                text: EasyDesk.derivedNetworkName
            }
            Button {
                text: "复制"
                onClicked: EasyDesk.copyToClipboard(EasyDesk.derivedNetworkName)
            }

            Label { text: "网络密钥:"; color: "#94A3B8" }
            TextField {
                id: secretField
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                echoMode: revealBtn.checked ? TextInput.Normal : TextInput.Password
                text: EasyDesk.derivedNetworkSecret
            }
            RowLayout {
                spacing: 4
                Button {
                    id: revealBtn
                    checkable: true
                    text: checked ? "隐藏" : "显示"
                }
                Button {
                    text: "复制"
                    onClicked: EasyDesk.copyToClipboard(EasyDesk.derivedNetworkSecret)
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#334155"
        }

        Label {
            text: "远程代输安卓配对 PIN 码（首次用手机连电脑时）"
            font.bold: true
            font.pixelSize: 14
            color: "#F8FAFC"
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            color: "#94A3B8"
            text: "在手机 Moonlight V+ 点击某台电脑弹出 4 位 PIN 码后，直接在这里选择目标电脑虚拟 IP 并输入 PIN 码即可远程完成授权，无需到电脑前操作。"
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            TextField {
                id: targetIpField
                Layout.fillWidth: true
                placeholderText: "目标电脑虚拟 IP（如 10.126.126.2）"
                selectByMouse: true
            }

            TextField {
                id: pinField
                Layout.preferredWidth: 110
                placeholderText: "4位 PIN"
                maximumLength: 4
                selectByMouse: true
            }

            Button {
                text: "远程授权"
                highlighted: true
                enabled: targetIpField.text.trim().length > 0 && pinField.text.trim().length === 4
                onClicked: {
                    mobileDialog.approveStatus = "正在提交 PIN 码..."
                    EasyDesk.approveMobilePin(targetIpField.text.trim(), pinField.text.trim(), "Android-Moonlight")
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: mobileDialog.approveStatus.length > 0
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            color: mobileDialog.approveOk ? "#4ADE80" : "#F87171"
            text: mobileDialog.approveStatus
        }
    }
}
