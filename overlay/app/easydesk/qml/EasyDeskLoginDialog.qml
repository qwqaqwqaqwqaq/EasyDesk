import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Dialog {
    id: loginDialog
    title: EasyDesk.isLanMode ? "内网模式 · 自动免 PIN 配对账号（可选）" : "EasyDesk 账号登录（自建 VPS P2P 组网）"
    modal: true
    standardButtons: Dialog.NoButton
    width: Math.min(480, parent ? parent.width - 40 : 480)
    anchors.centerIn: parent
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onOpened: {
        vpsField.text = EasyDesk.vpsUrl.length > 0 ? EasyDesk.vpsUrl : ""
        userField.text = EasyDesk.username
        passField.text = EasyDesk.savedPassword
        hostField.text = EasyDesk.machineName
        rememberBox.checked = EasyDesk.rememberPassword
        latencyBox.checked = EasyDesk.latencyFirst
        localError.text = ""
    }

    function submitLogin() {
        if (!EasyDesk.isLanMode && vpsField.text.trim().length === 0) {
            localError.text = "EasyTier 组网模式需要填写你的自建 VPS 服务器 IP 或地址（如 1.2.3.4:11010）"
            return
        }
        if (userField.text.trim().length === 0 || passField.text.length === 0) {
            localError.text = "请输入用户名和密码"
            return
        }
        localError.text = ""
        EasyDesk.login(
            vpsField.text.trim(),
            userField.text.trim(),
            passField.text,
            hostField.text.trim(),
            rememberBox.checked,
            latencyBox.checked
        )
        loginDialog.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            color: "#94A3B8"
            text: EasyDesk.isLanMode
                  ? "内网 / 复用组网模式不强制登录；但若你在多台电脑填写相同的用户名和密码并同步被控服务，仍可享受免输 PIN 码的一键自动静默配对。"
                  : "只需在同一账号下登录，所有 Windows / Linux / 安卓设备将通过自建 VPS 完成独立 EasyTier P2P 打洞组网（端口隔离，不与现有 EasyTier 冲突）。"
        }

        Label {
            visible: !EasyDesk.isLanMode
            text: "VPS 服务器地址（支持 IP、IP:端口 或 tcp://地址:端口）"
            font.pixelSize: 12
            color: "#CBD5E1"
        }
        TextField {
            id: vpsField
            visible: !EasyDesk.isLanMode
            Layout.fillWidth: true
            placeholderText: "例如：1.2.3.4:11010 或 tcp://vps.example.com:11010"
            selectByMouse: true
            onAccepted: submitLogin()
        }

        Label { text: "用户名"; font.pixelSize: 12; color: "#CBD5E1" }
        TextField {
            id: userField
            Layout.fillWidth: true
            placeholderText: "输入你的 EasyDesk 账号名"
            selectByMouse: true
            onAccepted: submitLogin()
        }

        Label { text: "密码"; font.pixelSize: 12; color: "#CBD5E1" }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            TextField {
                id: passField
                Layout.fillWidth: true
                placeholderText: "输入密码（仅在本地派生加密网络密钥，不上传明文）"
                echoMode: showPassBtn.checked ? TextInput.Normal : TextInput.Password
                selectByMouse: true
                onAccepted: submitLogin()
            }
            Button {
                id: showPassBtn
                checkable: true
                text: checked ? "隐藏" : "显示"
            }
        }

        Label { text: "本机显示名称"; font.pixelSize: 12; color: "#CBD5E1" }
        TextField {
            id: hostField
            Layout.fillWidth: true
            placeholderText: "例如：家里主力台式机 / 办公室Linux"
            selectByMouse: true
            onAccepted: submitLogin()
        }

        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                id: rememberBox
                text: "记住密码并启动自动登录"
                checked: true
            }
            Item { Layout.fillWidth: true }
            CheckBox {
                id: latencyBox
                text: "低延迟优先路由"
                checked: true
            }
        }

        Label {
            id: localError
            Layout.fillWidth: true
            visible: text.length > 0
            wrapMode: Text.WordWrap
            color: "#F87171"
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10
            Item { Layout.fillWidth: true }
            Button {
                text: "取消"
                onClicked: loginDialog.close()
            }
            Button {
                text: "登录并组网"
                highlighted: true
                onClicked: submitLogin()
            }
        }
    }
}
