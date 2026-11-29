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

    // Finished work is out of the way until it is asked for.
    property bool showDone: false
    readonly property var columns: showDone ? backend.columns : backend.columns.filter(function(column) { return column.status !== "done" })
    readonly property int doneTotal: {
        for (var c = 0; c < backend.columns.length; c++)
            if (backend.columns[c].status === "done") return backend.columns[c].total
        return 0
    }
    property int selectedId: 0
    property int dragId: 0
    property point dragAt
    // Letters are shortcuts on the board and text in a dialog.
    readonly property bool boardKeys: !taskDialog.visible && !deleteDialog.visible && !helpDialog.visible && !replyDialog.visible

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
        // Every status, so a task can be finished while Done is hidden.
        var all = backend.columns
        for (var c = 0; c < all.length; c++) {
            if (all[c].status !== at.task.status) continue
            if (c + dx >= 0 && c + dx < all.length) backend.setStatus(at.task.id, all[c + dx].status)
            return
        }
    }

    // The status of the column under a window x, or "" between columns.
    function statusAt(x) {
        for (var c = 0; c < lists.count; c++) {
            var item = lists.itemAt(c)
            if (item && x >= board.x + item.x - 6 && x < board.x + item.x + item.width + 6)
                return columns[c].status
        }
        if (doneStrip.visible && x >= board.x + doneStrip.x - 6 && x < board.x + doneStrip.x + doneStrip.width + 6)
            return "done"
        return ""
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

    function openReply(id) {
        if (replyDialog.visible || backend.replyBusy || id <= 0) return
        replyDialog.taskId = id
        replyField.text = ""
        replyDialog.open()
        backend.openReply(id)
    }

    function askDelete() {
        if (locate(selectedId)) deleteDialog.open()
    }

    Shortcut { sequences: ["?", "F1"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: helpDialog.open() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: Qt.quit() }
    Shortcut { sequences: ["N", "Space"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openNew() }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openEdit() }
    Shortcut { sequences: ["D", "Delete"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.askDelete() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openReply(win.selectedId) }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: backend.refresh() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.showDone = !win.showDone }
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
                    readonly property bool dropTarget: win.dragId !== 0 && win.statusAt(win.dragAt.x) === modelData.status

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

                    Text {
                        visible: column.modelData.status === "done"
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: heading.verticalCenter
                        textFormat: Text.PlainText
                        text: qsTr("Hide")
                        color: hideArea.containsMouse ? "#f2f2f4" : "#6d6d76"
                        font.pixelSize: 13

                        MouseArea {
                            id: hideArea
                            anchors.fill: parent
                            anchors.margins: -8
                            hoverEnabled: true
                            onClicked: win.showDone = false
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
                            onMenuRequested: { cardMenu.taskId = modelData.id; cardMenu.popup() }
                            onDragMoved: function(position) {
                                win.dragId = modelData.id
                                win.dragAt = position
                            }
                            onDragEnded: function(position) {
                                var id = win.dragId
                                win.dragId = 0
                                var target = position.x < 0 ? "" : win.statusAt(position.x)
                                if (id !== 0 && target !== "" && target !== modelData.status)
                                    backend.setStatus(id, target)
                            }
                        }
                    }
                }
            }

            // Done, folded away: click to open it, or drop a task on it.
            Rectangle {
                id: doneStrip
                visible: !win.showDone
                Layout.fillHeight: true
                Layout.preferredWidth: 44
                radius: theme.radius
                color: stripArea.containsMouse ? "#1a1a1f" : "#141417"
                border.width: win.dragId !== 0 && win.statusAt(win.dragAt.x) === "done" ? 2 : 0
                border.color: win.accentText

                Row {
                    anchors.centerIn: parent
                    rotation: 90
                    spacing: 8

                    Text {
                        textFormat: Text.PlainText
                        text: win.statusName("done")
                        color: "#8a8a93"
                        font.pixelSize: 14
                        font.bold: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: win.doneTotal
                        color: "#6d6d76"
                        font.pixelSize: 13
                    }
                }

                MouseArea {
                    id: stripArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: win.showDone = true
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
        property int taskId: 0
        MenuItem { text: qsTr("Reply"); onTriggered: win.openReply(cardMenu.taskId) }
        MenuItem { text: qsTr("Edit"); onTriggered: win.openEdit() }
        MenuItem { text: qsTr("Delete"); onTriggered: win.askDelete() }
        MenuSeparator {}
        Repeater {
            model: backend.columns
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
        id: replyDialog
        objectName: "replyDialog"
        property int taskId: 0
        anchors.centerIn: parent
        width: Math.min(600, win.width - 48)
        height: Math.min(640, win.height - 48)
        modal: true
        closePolicy: backend.replyBusy ? Popup.NoAutoClose : Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: "#c0000000" }
        Material.background: "#1a1a1f"
        Material.roundedScale: theme.radius
        title: qsTr("Reply to task #%1").arg(taskId)
        onClosed: backend.closeReply()

        Connections {
            target: backend
            function onReplySent(id) {
                if (replyDialog.visible && replyDialog.taskId === id) {
                    replyField.text = ""
                    replyDialog.close()
                }
            }
        }

        contentItem: ColumnLayout {
            spacing: 12
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: backend.replyTarget.title || ""
            }
            Label {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: backend.replyTarget.answering ? qsTr("Answer the question") : qsTr("Add an ordinary memo")
            }
            ScrollView {
                id: questionScroll
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(160, questionLabel.implicitHeight)
                visible: questionLabel.text !== ""
                clip: true
                Label {
                    id: questionLabel
                    width: questionScroll.availableWidth
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: backend.replyTarget.question || ""
                }
            }
            // Only the supplied choices; picking one edits the draft, never sends.
            ScrollView {
                id: choiceScroll
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(140, choiceFlow.implicitHeight)
                visible: backend.replyReady && backend.replyTarget.answering
                         && (backend.replyTarget.choices || []).length > 0
                clip: true
                Flow {
                    id: choiceFlow
                    width: choiceScroll.availableWidth
                    spacing: 8
                    Repeater {
                        model: backend.replyTarget.answering ? (backend.replyTarget.choices || []) : []
                        Button {
                            required property string modelData
                            objectName: "replyChoice:" + modelData
                            Material.roundedScale: theme.radius
                            text: modelData
                            width: Math.min(implicitWidth, choiceFlow.width)
                            enabled: backend.replyReady && !backend.replyBusy
                            contentItem: Label {
                                text: parent.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: replyField.text = modelData
                        }
                    }
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 80
                TextArea {
                    id: replyField
                    objectName: "replyField"
                    placeholderText: qsTr("Write a reply")
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    enabled: !backend.replyBusy
                }
            }
            Label {
                Layout.fillWidth: true
                visible: backend.replyBusy
                text: qsTr("Waiting for kanabun…")
            }
            Label {
                Layout.fillWidth: true
                visible: backend.replyError !== ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#e5484d"
                text: backend.replyError
            }
        }
        footer: DialogButtonBox {
            Button {
                objectName: "replyReload"
                Material.roundedScale: theme.radius
                text: qsTr("Reload question")
                enabled: !backend.replyBusy
                onClicked: backend.openReply(replyDialog.taskId)
            }
            Button {
                text: qsTr("Cancel")
                Material.roundedScale: theme.radius
                enabled: !backend.replyBusy
                onClicked: replyDialog.close()
            }
            Button {
                objectName: "replySend"
                Material.roundedScale: theme.radius
                text: qsTr("Send")
                enabled: backend.replyReady && !backend.replyBusy && replyField.text.trim() !== ""
                // No accept role/default: only an explicit click sends.
                onClicked: backend.sendReply(replyField.text)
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
                    ["A", qsTr("Reply to the selected task")],
                    ["← ↓ ↑ → / H J K L", qsTr("Select a task")],
                    ["Shift + ← →", qsTr("Move the task to the next column")],
                    ["C", qsTr("Show or hide Done")],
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
                model: [qsTr("New task"), qsTr("Edit the selected task"), qsTr("Delete the selected task"), qsTr("Reply to the selected task"),
                        qsTr("Select a task"), qsTr("Move the task to the next column"), qsTr("Show or hide Done"),
                        qsTr("Reload"), qsTr("Shortcuts"), qsTr("Quit")]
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
