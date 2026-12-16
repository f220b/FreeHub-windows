import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    width: 1100
    height: 700
    minimumWidth: 860    // FreeHub-macOS FreeHubStreamApp.swift:26
    minimumHeight: 540
    visible: true
    title: "FreeHub"

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Browse, My List and Add-ons are the selection; Settings, pinned at the bottom, is an action (M4).
        ColumnLayout {
            Layout.preferredWidth: 180   // macOS sidebar: min 160, ideal 180, max 240
            Layout.fillHeight: true
            spacing: 0

            ListView {
                id: sidebar
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: ["Browse", "My List", "Add-ons"]
                delegate: ItemDelegate {
                    required property string modelData
                    required property int index
                    width: ListView.view.width
                    text: modelData
                    highlighted: ListView.isCurrentItem
                    onClicked: sidebar.currentIndex = index
                }
            }
            ItemDelegate {
                Layout.fillWidth: true
                text: "Settings"
            }
        }

        Label {   // placeholder page until M2
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: sidebar.model[sidebar.currentIndex]
            font.pixelSize: 28
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
}
