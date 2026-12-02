import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: root

    width: 220
    height: 220
    visible: true
    title: "DunDun"
    color: "transparent"
    flags: Qt.FramelessWindowHint
         | Qt.WindowStaysOnTopHint
         | Qt.Tool
         | Qt.NoDropShadowWindowHint

    // 默认停在右下角；多屏时可按 Screen 调整。
    x: Screen.desktopAvailableWidth - width - 40
    y: Screen.desktopAvailableHeight - height - 80

    Item {
        id: pet
        anchors.fill: parent

        Text {
            id: face
            text: "🐹"
            font.pixelSize: 120
            anchors.centerIn: parent

            SequentialAnimation on scale {
                loops: Animation.Infinite
                NumberAnimation {
                    to: 1.04
                    duration: 900
                    easing.type: Easing.InOutQuad
                }
                NumberAnimation {
                    to: 1.00
                    duration: 900
                    easing.type: Easing.InOutQuad
                }
            }
        }

        Rectangle {
            id: bubble
            visible: false
            width: Math.min(190, label.implicitWidth + 24)
            height: label.implicitHeight + 18
            radius: 12
            color: "#FFF7E6"
            border.color: "#E8D5B7"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: face.top
            anchors.bottomMargin: 8

            Text {
                id: label
                anchors.centerIn: parent
                text: "点我：搜索 / 整理"
                color: "#3A2E22"
                font.pixelSize: 13
            }
        }

        TapHandler {
            acceptedButtons: Qt.LeftButton
            onTapped: bubble.visible = !bubble.visible
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: menu.popup()
        }

        // 按住拖动：移动窗口。
        // 正式版会在这里接管“拖到微信/QQ 窗口 → 搜索此聊天文件”。
        DragHandler {
            target: null
            onActiveChanged: {
                if (active) {
                    root.startSystemMove()
                }
            }
        }

        Menu {
            id: menu

            MenuItem {
                text: "搜索文件"
                onTriggered: bubble.visible = true
            }
            MenuItem {
                text: "整理重复"
                onTriggered: bubble.visible = true
            }
            MenuItem {
                text: "退出"
                onTriggered: Qt.quit()
            }
        }
    }
}
