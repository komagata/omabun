import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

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
    readonly property bool boardKeys: !taskDialog.visible && !deleteDialog.visible && !helpDialog.visible && !replyDialog.visible && !detailsDialog.visible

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

    // Answer a waiting question with one of its choices: the reply dialog
    // loads the question afresh and sends the choice as soon as it is ready,
    // and stays open with the reason if that cannot be done.
    function answerWith(id, choice) {
        if (replyDialog.visible || backend.replyBusy || id <= 0) return
        openReply(id)
        replyDialog.pendingChoice = choice
    }

    function openDetails(id) {
        if (detailsDialog.visible || id <= 0) return
        detailsDialog.taskId = id
        detailsDialog.open()
        backend.openDetails(id)
    }

    function askDelete() {
        if (locate(selectedId)) deleteDialog.open()
    }

    Shortcut { sequences: ["?", "F1"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: helpDialog.open() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: Qt.quit() }
    Shortcut { sequences: ["N", "Space"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openNew() }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openEdit() }
    Shortcut { sequence: "I"; context: Qt.ApplicationShortcut; enabled: win.boardKeys; onActivated: win.openDetails(win.selectedId) }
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
                            onOpened: win.openDetails(modelData.id)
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
        MenuItem { text: qsTr("Details"); onTriggered: win.openDetails(cardMenu.taskId) }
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
        // A choice picked in the details, waiting for the question to load.
        property string pendingChoice: ""
        onClosed: { pendingChoice = ""; backend.closeReply() }

        Connections {
            target: backend
            function onReplyChanged() {
                if (replyDialog.pendingChoice === "" || backend.replyBusy) return
                var choice = replyDialog.pendingChoice
                replyDialog.pendingChoice = ""
                // Only if it is still one of the answers on offer.
                if (backend.replyReady && backend.replyTarget.answering
                        && (backend.replyTarget.choices || []).indexOf(choice) >= 0) {
                    replyField.text = choice
                    backend.sendReply(choice)
                }
            }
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
            // Only the supplied choices; picking one sends it as the answer at once.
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
                            onClicked: {
                                replyField.text = modelData
                                backend.sendReply(modelData)
                            }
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
                // No accept role/default: typed text is sent only by an explicit click.
                onClicked: backend.sendReply(replyField.text)
            }
        }
    }

    // A titled block of the details: the body, the question, the result.
    component DetailSection: Rectangle {
        id: section
        property string heading
        property string body
        property bool emphasised: false
        default property alias extras: sectionColumn.data

        Layout.fillWidth: true
        visible: body !== ""
        implicitHeight: sectionColumn.implicitHeight + 28
        radius: theme.radius
        color: "#141417"
        border.width: 1
        border.color: emphasised ? win.accentText : "#2c2c33"

        Column {
            id: sectionColumn
            x: 16
            y: 14
            width: parent.width - 32
            spacing: 8

            Label {
                textFormat: Text.PlainText
                text: section.heading
                color: section.emphasised ? win.accentText : "#8a8a93"
                font.pixelSize: 12
                font.bold: true
                font.letterSpacing: 0.6
            }
            Label {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: section.body
                color: "#f2f2f4"
                font.pixelSize: 14
                lineHeight: 1.3
            }
        }
    }

    // One fact about the task: a small label over its value.
    component DetailFact: Column {
        property string label
        property string value
        property color valueColor: "#f2f2f4"
        visible: value !== ""
        spacing: 3
        Label { textFormat: Text.PlainText; text: parent.label; color: "#6d6d76"; font.pixelSize: 11 }
        Label { textFormat: Text.PlainText; text: parent.value; color: parent.valueColor; font.pixelSize: 13 }
    }

    component Pill: Rectangle {
        property string label
        property color tone: "#8a8a93"
        implicitWidth: pillLabel.implicitWidth + 20
        implicitHeight: pillLabel.implicitHeight + 8
        radius: Math.min(theme.radius, height / 2)
        color: Qt.rgba(tone.r, tone.g, tone.b, 0.16)
        border.width: 1
        border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.5)
        Label {
            id: pillLabel
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: parent.label
            color: parent.tone
            font.pixelSize: 12
            font.bold: true
        }
    }

    // A button that is only a line icon (24x24 SVG path); its name is the tooltip.
    component IconButton: ToolButton {
        id: iconButton
        property string path
        property string label
        property color tone: "#c8c8d0"
        implicitWidth: 44
        implicitHeight: 44
        Material.roundedScale: theme.radius
        Accessible.name: label
        ToolTip.text: label
        ToolTip.visible: hovered
        ToolTip.delay: 500
        contentItem: Item {
            Shape {
                anchors.centerIn: parent
                width: 24
                height: 24
                opacity: iconButton.enabled ? 1 : 0.4
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: iconButton.tone
                    strokeWidth: 1.8
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: iconButton.path }
                }
            }
        }
    }

    function statusTone(status) {
        if (status === "doing") return "#e5a50a"
        if (status === "needs_human") return win.accentText
        if (status === "done") return "#3fb950"
        return "#8a8a93"
    }

    Dialog {
        id: detailsDialog
        objectName: "detailsDialog"
        property int taskId: 0
        readonly property var task: backend.detailTask
        readonly property bool loaded: task.id !== undefined
        readonly property bool asking: task.status === "needs_human" && (task.question || "") !== ""
        anchors.centerIn: parent
        width: Math.min(760, win.width - 32)
        height: Math.min(820, win.height - 32)
        padding: 0
        modal: true
        Overlay.modal: Rectangle { color: "#c0000000" }
        Material.background: "#1a1a1f"
        Material.roundedScale: theme.radius
        onClosed: backend.closeDetails()

        header: Item {
            implicitHeight: 60
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                spacing: 10
                Label {
                    textFormat: Text.PlainText
                    text: "#" + detailsDialog.taskId
                    color: "#f2f2f4"
                    font.pixelSize: 18
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    text: detailsDialog.task.project || ""
                    color: "#8a8a93"
                    font.pixelSize: 14
                }
                Pill {
                    visible: detailsDialog.task.stalled === true
                    label: qsTr("Stalled")
                    tone: "#e5484d"
                }
                Pill {
                    visible: detailsDialog.loaded
                    label: detailsDialog.loaded ? win.statusName(detailsDialog.task.status) : ""
                    tone: win.statusTone(detailsDialog.task.status)
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#2c2c33" }
        }

        contentItem: ColumnLayout {
            spacing: 0
            Label {
                Layout.fillWidth: true
                Layout.margins: 24
                visible: backend.detailBusy
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#8a8a93"
                text: qsTr("Loading task details…")
            }
            Label {
                Layout.fillWidth: true
                Layout.margins: 24
                visible: backend.detailError !== ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: "#e5484d"
                text: backend.detailError
            }
            ScrollView {
                id: detailsScroll
                objectName: "detailsScroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 80
                Layout.preferredHeight: 0
                visible: detailsDialog.loaded
                contentWidth: availableWidth
                contentHeight: detailsContent.implicitHeight + 40
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ColumnLayout {
                    id: detailsContent
                    x: 24
                    y: 20
                    width: detailsScroll.availableWidth - 48
                    height: implicitHeight
                    spacing: 16

                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: "#f2f2f4"
                        font.pixelSize: 22
                        font.bold: true
                        lineHeight: 1.2
                        text: detailsDialog.task.title || ""
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 28
                        DetailFact {
                            label: qsTr("Assignee")
                            value: detailsDialog.task.assignee || ""
                        }
                        DetailFact {
                            label: qsTr("Model")
                            value: detailsDialog.task.model || ""
                        }
                        DetailFact {
                            label: qsTr("Created")
                            value: detailsDialog.task.created_at ? backend.formatTime(detailsDialog.task.created_at) : ""
                        }
                        DetailFact {
                            label: qsTr("Updated")
                            value: detailsDialog.task.updated_at ? backend.formatTime(detailsDialog.task.updated_at) : ""
                        }
                    }

                    // What is being asked comes first: it is what needs you.
                    DetailSection {
                        id: questionSection
                        heading: qsTr("Question")
                        body: detailsDialog.task.question || ""
                        emphasised: detailsDialog.asking

                        Flow {
                            width: parent.width
                            spacing: 8
                            visible: (detailsDialog.task.choices || []).length > 0
                            // While the question waits for you, a choice is a
                            // button that answers with it at once.
                            Repeater {
                                model: detailsDialog.asking ? [] : (detailsDialog.task.choices || [])
                                Pill {
                                    required property string modelData
                                    label: modelData
                                    tone: "#c8c8d0"
                                }
                            }
                            Repeater {
                                model: detailsDialog.asking ? (detailsDialog.task.choices || []) : []
                                Button {
                                    id: choiceButton
                                    required property string modelData
                                    objectName: "detailsChoice:" + modelData
                                    Material.roundedScale: theme.radius
                                    text: modelData
                                    width: Math.min(implicitWidth, parent.width)
                                    enabled: !backend.replyBusy
                                    contentItem: Label {
                                        text: choiceButton.text
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        var id = detailsDialog.taskId
                                        detailsDialog.close()
                                        win.answerWith(id, modelData)
                                    }
                                }
                            }
                        }
                        Column {
                            width: parent.width
                            spacing: 4
                            visible: detailsDialog.asking && !!detailsDialog.task.answer
                            Rectangle { width: parent.width; height: 1; color: "#2c2c33" }
                            Item { width: 1; height: 4 }
                            Label {
                                textFormat: Text.PlainText
                                text: qsTr("Your answer")
                                color: "#3fb950"
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Label {
                                width: parent.width
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: "#f2f2f4"
                                font.pixelSize: 14
                                text: detailsDialog.task.answer ? (detailsDialog.task.answer.body || "") : ""
                            }
                        }
                    }
                    DetailSection {
                        heading: qsTr("Result")
                        body: detailsDialog.task.result || ""
                    }
                    DetailSection {
                        heading: qsTr("Body")
                        body: detailsDialog.task.body || ""
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        spacing: 8
                        Label {
                            textFormat: Text.PlainText
                            text: qsTr("Notes")
                            color: "#f2f2f4"
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: (detailsDialog.task.notes || []).length
                            color: "#6d6d76"
                            font.pixelSize: 13
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (detailsDialog.task.notes || []).length === 0
                        textFormat: Text.PlainText
                        text: qsTr("No notes")
                        color: "#6d6d76"
                    }
                    Repeater {
                        model: detailsDialog.task.notes || []
                        Rectangle {
                            id: note
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: noteColumn.implicitHeight + 24
                            radius: theme.radius
                            color: "#141417"
                            border.width: 1
                            border.color: "#2c2c33"

                            Column {
                                id: noteColumn
                                x: 16
                                y: 12
                                width: parent.width - 32
                                spacing: 6
                                RowLayout {
                                    width: parent.width
                                    spacing: 8
                                    Label {
                                        textFormat: Text.PlainText
                                        text: note.modelData.author || qsTr("Unknown author")
                                        color: note.modelData.author ? "#c8c8d0" : "#6d6d76"
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Pill {
                                        visible: note.modelData.answer === true
                                        label: qsTr("Answer")
                                        tone: "#3fb950"
                                    }
                                    Item { Layout.fillWidth: true }
                                    Label {
                                        textFormat: Text.PlainText
                                        text: note.modelData.created_at ? backend.formatTime(note.modelData.created_at) : qsTr("Unknown date")
                                        color: "#6d6d76"
                                        font.pixelSize: 12
                                    }
                                }
                                Label {
                                    width: parent.width
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                    color: "#f2f2f4"
                                    font.pixelSize: 14
                                    lineHeight: 1.3
                                    text: note.modelData.body || ""
                                }
                            }
                        }
                    }
                }
            }
        }

        footer: Item {
            implicitHeight: 64
            Rectangle { width: parent.width; height: 1; color: "#2c2c33" }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8
                IconButton {
                    objectName: "detailsDelete"
                    label: qsTr("Delete")
                    tone: "#e5484d"
                    path: "M4 7h16 M9 7V4h6v3 M6 7l1 12a2 2 0 0 0 2 2h6a2 2 0 0 0 2-2l1-12 M10 11v6 M14 11v6"
                    onClicked: {
                        win.selectedId = detailsDialog.taskId
                        detailsDialog.close()
                        win.askDelete()
                    }
                }
                IconButton {
                    objectName: "detailsReload"
                    label: qsTr("Reload")
                    path: "M20 12a8 8 0 1 1-2.34-5.66 M18.5 2.5v4.5h-4.5"
                    enabled: !backend.detailBusy
                    onClicked: backend.reloadDetails()
                }
                Item { Layout.fillWidth: true }
                Button {
                    objectName: "detailsEdit"
                    flat: true
                    Material.roundedScale: theme.radius
                    text: qsTr("Edit")
                    onClicked: {
                        win.selectedId = detailsDialog.taskId
                        detailsDialog.close()
                        win.openEdit()
                    }
                }
                Button {
                    objectName: "detailsReply"
                    Material.roundedScale: theme.radius
                    // A waiting question is answered; anything else gets a memo.
                    highlighted: detailsDialog.asking
                    text: detailsDialog.asking ? qsTr("Answer") : qsTr("Reply")
                    onClicked: {
                        var id = detailsDialog.taskId
                        detailsDialog.close()
                        win.openReply(id)
                    }
                }
            }
        }
    }

    Dialog {
        id: deleteDialog
        objectName: "deleteDialog"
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
                    ["I", qsTr("Show details of the selected task")],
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
                model: [qsTr("New task"), qsTr("Edit the selected task"), qsTr("Show details of the selected task"), qsTr("Delete the selected task"), qsTr("Reply to the selected task"),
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
