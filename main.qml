import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Dialogs 1.3
import MujocoApp 1.0

Window {
    id: mainWindow
    width: 1000
    height: 600
    visible: true
    title: qsTr("MuJoCo-QT")
    // 主窗口背景改为浅灰色，避免纯白刺眼
    color: theme.panelLight

    // 定义亮色主题颜色
    QtObject {
        id: theme
        property color panel: "white"                // 主面板底色
        property color panelLight: "#F5F5F5"         // 浅面板色（列表项/按钮）
        property color border: "#E0E0E0"             // 边框色
        property color text: "#212121"               // 主文本色
        property color textSecondary: "#616161"      // 次要文本色
        property color accent: "#007ACC"             // 强调色
        property color success: "#4CAF50"            // 成功色（Actuator）
        property color warning: "#FF9800"            // 警告色（Joint）
        property color buttonBg: "#EEEEEE"           // 按钮背景色
        property color buttonPressed: "#E0E0E0"      // 按钮按下色
        property color pauseText: "#D32F2F"          // 暂停文本色
        property color runText: "#388E3C"            // 运行文本色
    }

    // --- 两个独立的数据模型 ---
    ListModel { id: actuatorModel }
    ListModel { id: jointModel }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 1. 左侧工具栏
        Rectangle {
            Layout.preferredWidth: 200
            Layout.fillHeight: true
            color: theme.panel
            border.color: theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 15
                spacing: 15

                Label {
                    text: "SIMULATION"
                    color: theme.textSecondary
                    font.bold: true
                }

                Button {
                    text: mjViewport.running ? "⏸ PAUSE" : "▶ RUN"
                    Layout.fillWidth: true
                    onClicked: mjViewport.running = !mjViewport.running

                    contentItem: Text {
                        text: parent.text
                        color: mjViewport.running ? theme.pauseText : theme.runText
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: parent.down ? theme.buttonPressed : theme.buttonBg
                        radius: 4
                    }
                }

                Button {
                    text: "Load Model"
                    Layout.fillWidth: true
                    onClicked: { mjViewport.running = false; fileDialog.open() }
                    background: Rectangle {
                        color: parent.down ? theme.buttonPressed : theme.buttonBg
                        radius: 4
                    }
                }

                Button {
                    text: "Reset"
                    Layout.fillWidth: true
                    onClicked: mjViewport.resetSimulation()
                    background: Rectangle {
                        color: parent.down ? theme.buttonPressed : theme.buttonBg
                        radius: 4
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }

        // 2. 中间 3D 视口
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            MujocoViewport {
                id: mjViewport
                anchors.fill: parent
                xmlPath: "" // 默认留空
                running: true

                // --- 初始化 Actuators ---
                onInitActuators: {
                    actuatorModel.clear()
                    for(var i=0; i<names.length; i++) {
                        actuatorModel.append({
                            "index": i,
                            "name": names[i],
                            "min": ranges[2*i],
                            "max": ranges[2*i+1],
                            "val": 0.0
                        })
                    }
                }

                // --- 初始化 Joints ---
                onInitJoints: {
                    jointModel.clear()
                    for(var i=0; i<names.length; i++) {
                        jointModel.append({
                            "qposIndex": qposIndices[i], // 保存绝对索引
                            "name": names[i],
                            "min": ranges[2*i],
                            "max": ranges[2*i+1],
                            "val": 0.0
                        })
                    }
                }

                // --- 数据更新 ---
                onUpdateData: {
                    // 1. 刷新 Joint 位置 (Visual Feedback)
                    for(var j=0; j<jointModel.count; j++) {
                        var qidx = jointModel.get(j).qposIndex
                        if (qidx < qpos.length) {
                            var realVal = qpos[qidx]
                            // 运行时：更新 Model.val 让界面跟随机器人动
                            // 暂停时：不更新，因为 Model.val 是用户拖动的输入
                            if (mjViewport.running) {
                                jointModel.setProperty(j, "val", realVal)
                            }
                        }
                    }
                }
            }
        }

        // 3. 右侧分栏 (上: Control, 下: Joints)
        Rectangle {
            Layout.preferredWidth: 220
            Layout.fillHeight: true
            color: theme.panel
            border.color: theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // --- 上半部分：Actuators (Controls) ---
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "transparent"

                    ColumnLayout {
                        anchors.fill: parent
                        Label {
                            text: " 🎮 ACTUATORS (Force/Signal)"
                            color: theme.success
                            font.bold: true
                            padding: 10
                            background: Rectangle { color: theme.panelLight; width: parent.width; height: parent.height }
                            Layout.fillWidth: true
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: actuatorModel
                            spacing: 5

                            delegate: Rectangle {
                                width: parent.width
                                height: 60
                                color: theme.panelLight
                                radius: 4
                                border.color: theme.border
                                border.width: 1

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label { text: name; color: theme.text; font.pixelSize: 12; Layout.fillWidth: true }
                                        Label { text: val.toFixed(2); color: theme.success; font.family: "Consolas" }
                                    }

                                    Slider {
                                        Layout.fillWidth: true
                                        from: min
                                        to: max
                                        value: val
                                        // 始终可以拖动
                                        onMoved: {
                                            model.val = value
                                            mjViewport.setActuatorControl(index, value)
                                        }

                                        // 自定义滑块样式
                                        handle: Rectangle {
                                            x: parent.leftPadding + parent.visualPosition * (parent.availableWidth - width)
                                            y: parent.topPadding + parent.availableHeight / 2 - height / 2
                                            width: 12
                                            height: 12
                                            radius: 6
                                            color: theme.success
                                        }
                                    }
                                }
                            }
                            ScrollBar.vertical: ScrollBar { active: true }
                        }
                    }
                }

                // 分割线
                Rectangle { Layout.fillWidth: true; height: 2; color: theme.accent }

                // --- 下半部分：Joints (Pose) ---
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "transparent"

                    ColumnLayout {
                        anchors.fill: parent
                        Label {
                            // 动态标题
                            text: mjViewport.running ? " 👁 JOINTS (Monitor)" : " 🖐 JOINTS (Pose Editor)"
                            color: mjViewport.running ? theme.textSecondary : theme.warning
                            font.bold: true
                            padding: 10
                            background: Rectangle { color: theme.panelLight; width: parent.width; height: parent.height }
                            Layout.fillWidth: true
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: jointModel
                            spacing: 5

                            delegate: Rectangle {
                                width: parent.width
                                height: 60
                                color: theme.panelLight
                                radius: 4
                                border.color: mjViewport.running ? theme.border : theme.warning
                                border.width: 1

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label { text: name; color: theme.text; font.pixelSize: 12; Layout.fillWidth: true }
                                        Label { text: val.toFixed(3); color: theme.warning; font.family: "Consolas" }
                                    }

                                    Slider {
                                        Layout.fillWidth: true
                                        from: min
                                        to: max
                                        value: val

                                        // 关键交互：运行时禁止拖动，只作为显示
                                        enabled: !mjViewport.running

                                        // 自定义滑块颜色
                                        handle: Rectangle {
                                            x: parent.leftPadding + parent.visualPosition * (parent.availableWidth - width)
                                            y: parent.topPadding + parent.availableHeight / 2 - height / 2
                                            width: 12
                                            height: 12
                                            radius: 6
                                            color: parent.enabled ? theme.warning : theme.textSecondary
                                        }

                                        onMoved: {
                                            if (!mjViewport.running) {
                                                model.val = value
                                                mjViewport.setJointPosition(qposIndex, value)
                                            }
                                        }
                                    }
                                }
                            }
                            ScrollBar.vertical: ScrollBar { active: true }
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: fileDialog
        nameFilters: ["MuJoCo XML (*.xml)"]
        onAccepted: {
            mjViewport.xmlPath = fileUrl
            mjViewport.running = true
        }
    }
}
