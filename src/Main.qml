import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1280
    height: 800
    minimumWidth: 720
    minimumHeight: 420
    visible: true
    title: "Omabun"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: win.accentText
    Material.roundedScale: theme.radius

    // A dark accent is unreadable as text on this dark window, so text and
    // outlines use a lightened one.
    readonly property color accentText: theme.accentForeground === "white" ? Qt.lighter(theme.accent, 1.9) : theme.accent

    readonly property var columns: backend.columns
    property int selectedId: 0
    property int dragId: 0
    property point dragAt
    // Letters are shortcuts on the board and text in a dialog.
    readonly property bool boardKeys: !taskDialog.visible && !deleteDialog.visible && !helpDialog.visible

    function statusName(status) {
        if (status === "todo") return qsTr("To do")
        if (status === "doing") return qsTr("Doing")
        if (status === "needs_human") return qsTr("Needs you")
        return qsTr("Done")
    }

    // Where the selected task sits: its column, its row, and the task.
    function locate(id) {
        for (var c = 0; c < columns.length; c++) {
            var tasks = columns[c].tasks
            for (var r = 0; r < tasks.length; r++)
                if (tasks[r].id === id) return { column: c, row: r, task: tasks[r] }
        }
        return null
    }

    function select(column, row) {
        if (column < 0 || column >= columns.length) return
        var tasks = columns[column].tasks
        if (tasks.length === 0) return
        var task = tasks[Math.max(0, Math.min(row, tasks.length - 1))]
        selectedId = task.id
        var view = lists.itemAt(column)
        if (view) view.list.positionViewAtIndex(Math.max(0, Math.min(row, tasks.length - 1)), ListView.Contain)
    }

    function move(dx, dy) {
        var at = locate(selectedId)
        if (!at) {
            for (var c = 0; c < columns.length; c++)
                if (columns[c].tasks.length > 0) { select(c, 0); return }
            return
        }
        if (dy !== 0) { select(at.column, at.row + dy); return }
        // Skip columns with nothing in them.
        for (var next = at.column + dx; next >= 0 && next < columns.length; next += dx)
            if (columns[next].tasks.length > 0) { select(next, at.row); return }
    }

    function shift(dx) {
        var at = locate(selectedId)
        if (!at) return
        var next = at.column + dx
        if (next >= 0 && next < columns.length) backend.setStatus(at.task.id, columns[next].status)
    }

    function columnAt(x) {
        if (columns.length === 0) return -1
        return Math.max(0, Math.min(columns.length - 1, Math.floor((x - board.x) / (board.width / columns.length))))
    }

    function openNew() {
        var at = locate(selectedId)
        taskDialog.taskId = 0
        titleField.text = ""
        projectBox.editText = at ? at.task.project : ""
        taskDialog.open()
    }

    function openEdit() {
        var at = locate(selectedId)
        if (!at) return
        taskDialog.taskId = at.task.id
        titleField.text = at.task.title
        projectBox.editText = at.task.project
        taskDialog.open()
    }

    function askDelete() {
        if (locate(selectedId)) deleteDialog.open()
    }

    Shortcut { sequences: ["?", "F1"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: helpDialog.open() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: Qt.quit() }
    Shortcut { sequences: ["N", "Space"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openNew() }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openEdit() }
    Shortcut { sequences: ["D", "Delete"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.askDelete() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: backend.refresh() }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.move(-1, 0) }
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.move(1, 0) }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.move(0, -1) }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.move(0, 1) }
    Shortcut { sequences: ["Shift+Left", "Shift+H"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.shift(-1) }
    Shortcut { sequences: ["Shift+Right", "Shift+L"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.shift(1) }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Text {
            id: errorLine
            visible: backend.error !== ""
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            textFormat: Text.PlainText
            text: backend.error
            color: "#e5484d"
            font.pixelSize: 14
            elide: Text.ElideRight
        }

        RowLayout {
            id: board
            anchors.fill: parent
            anchors.margins: 16
            anchors.topMargin: errorLine.visible ? 48 : 16
            spacing: 12

            Repeater {
                id: lists
                model: win.columns

                Rectangle {
                    id: column
                    required property var modelData
                    required property int index
                    property alias list: list
                    readonly property bool dropTarget: win.dragId !== 0 && win.columnAt(win.dragAt.x) === index

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    radius: theme.radius
                    color: "#141417"
                    border.width: dropTarget ? 2 : 0
                    border.color: win.accentText

                    Row {
                        id: heading
                        x: 14
                        y: 12
                        spacing: 8

                        Text {
                            textFormat: Text.PlainText
                            text: win.statusName(column.modelData.status)
                            color: column.modelData.status === "needs_human" && column.modelData.total > 0 ? win.accentText : "#f2f2f4"
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Text {
                            anchors.baseline: parent.children[0].baseline
                            textFormat: Text.PlainText
                            text: column.modelData.total
                            color: "#6d6d76"
                            font.pixelSize: 13
                        }
                    }

                    ListView {
                        id: list
                        anchors.fill: parent
                        anchors.topMargin: 44
                        anchors.margins: 8
                        clip: true
                        spacing: 8
                        boundsBehavior: Flickable.StopAtBounds
                        model: column.modelData.tasks

                        delegate: TaskCard {
                            required property var modelData
                            width: list.width
                            task: modelData
                            selected: win.selectedId === modelData.id
                            accent: win.accentText
                            cornerRadius: theme.radius
                            onPicked: win.selectedId = modelData.id
                            onEdited: win.openEdit()
                            onMenuRequested: cardMenu.popup()
                            onDragMoved: function(position) {
                                win.dragId = modelData.id
                                win.dragAt = position
                            }
                            onDragEnded: function(position) {
                                var id = win.dragId
                                win.dragId = 0
                                var target = position.x < 0 ? -1 : win.columnAt(position.x)
                                if (id !== 0 && target >= 0 && win.columns[target].status !== modelData.status)
                                    backend.setStatus(id, win.columns[target].status)
                            }
                        }
                    }
                }
            }
        }

        // What is being dragged, under the pointer.
        Rectangle {
            visible: win.dragId !== 0
            x: win.dragAt.x + 12
            y: win.dragAt.y + 12
            width: Math.min(260, dragLabel.implicitWidth + 24)
            height: dragLabel.implicitHeight + 16
            radius: theme.radius
            color: theme.accent

            Text {
                id: dragLabel
                x: 12
                y: 8
                width: 236
                textFormat: Text.PlainText
                text: {
                    var at = win.dragId !== 0 ? win.locate(win.dragId) : null
                    return at ? "#" + at.task.id + "  " + at.task.title : ""
                }
                color: theme.accentForeground
                font.pixelSize: 13
                elide: Text.ElideRight
            }
        }
    }

    Menu {
        id: cardMenu
        MenuItem { text: qsTr("Edit"); onTriggered: win.openEdit() }
        MenuItem { text: qsTr("Delete"); onTriggered: win.askDelete() }
        MenuSeparator {}
        Repeater {
            model: win.columns
            MenuItem {
                required property var modelData
                text: qsTr("Move to %1").arg(win.statusName(modelData.status))
                onTriggered: backend.setStatus(win.selectedId, modelData.status)
            }
        }
    }

    Dialog {
        id: taskDialog
        property int taskId: 0
        readonly property bool complete: titleField.text.trim() !== "" && projectBox.editText.trim() !== ""

        anchors.centerIn: parent
        width: Math.min(560, win.width - 48)
        modal: true
        Overlay.modal: Rectangle { color: "#c0000000" }
        Material.background: "#1a1a1f"
        title: taskId === 0 ? qsTr("New task") : qsTr("Edit task #%1").arg(taskId)
        standardButtons: Dialog.Ok | Dialog.Cancel
        Material.roundedScale: theme.radius

        function submit() {
            if (!complete) return
            if (taskId === 0) backend.add(titleField.text, projectBox.editText)
            else backend.update(taskId, titleField.text, projectBox.editText)
            close()
        }

        onOpened: {
            standardButton(Dialog.Ok).enabled = Qt.binding(function() { return taskDialog.complete })
            titleField.forceActiveFocus()
            titleField.selectAll()
        }
        onAccepted: submit()

        ColumnLayout {
            anchors.fill: parent
            spacing: 16

            TextField {
                id: titleField
                Layout.fillWidth: true
                placeholderText: qsTr("Title")
                Material.roundedScale: theme.radius
                onAccepted: taskDialog.submit()
            }

            ComboBox {
                id: projectBox
                Layout.fillWidth: true
                editable: true
                model: backend.projects
                // Typing replaces the project rather than adding to it.
                onActiveFocusChanged: if (activeFocus) contentItem.selectAll()
                Material.roundedScale: theme.radius
                onAccepted: taskDialog.submit()
            }

            Label {
                text: qsTr("Project")
                color: "#8a8a93"
                font.pixelSize: 12
                Layout.topMargin: -12
            }
        }
    }

    Dialog {
        id: deleteDialog
        anchors.centerIn: parent
        width: Math.min(480, win.width - 48)
        modal: true
        Overlay.modal: Rectangle { color: "#c0000000" }
        Material.background: "#1a1a1f"
        title: qsTr("Delete task #%1?").arg(win.selectedId)
        standardButtons: Dialog.Ok | Dialog.Cancel
        Material.roundedScale: theme.radius
        onOpened: standardButton(Dialog.Cancel).forceActiveFocus()
        onAccepted: backend.remove(win.selectedId)

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: {
                var at = win.locate(win.selectedId)
                return (at ? at.task.title + "\n\n" : "") + qsTr("This cannot be undone.")
            }
        }
    }

    Dialog {
        id: helpDialog
        anchors.centerIn: parent
        modal: true
        Overlay.modal: Rectangle { color: "#c0000000" }
        Material.background: "#1a1a1f"
        title: qsTr("Shortcuts")
        standardButtons: Dialog.Close
        Material.roundedScale: theme.radius

        GridLayout {
            columns: 2
            columnSpacing: 24
            rowSpacing: 8

            Repeater {
                model: [
                    ["N / Space", qsTr("New task")],
                    ["E / Enter", qsTr("Edit the selected task")],
                    ["D / Delete", qsTr("Delete the selected task")],
                    ["← ↓ ↑ → / H J K L", qsTr("Select a task")],
                    ["Shift + ← →", qsTr("Move the task to the next column")],
                    ["R", qsTr("Reload")],
                    ["?", qsTr("Shortcuts")],
                    ["Q", qsTr("Quit")]
                ]
                Label {
                    required property var modelData
                    required property int index
                    text: modelData[0]
                    color: win.accentText
                    Layout.row: index
                    Layout.column: 0
                }
            }
            Repeater {
                model: [qsTr("New task"), qsTr("Edit the selected task"), qsTr("Delete the selected task"),
                        qsTr("Select a task"), qsTr("Move the task to the next column"), qsTr("Reload"),
                        qsTr("Shortcuts"), qsTr("Quit")]
                Label {
                    required property var modelData
                    required property int index
                    text: modelData
                    Layout.row: index
                    Layout.column: 1
                }
            }
        }
    }
}
