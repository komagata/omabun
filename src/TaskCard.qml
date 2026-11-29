import QtQuick

// One task on the board. It only shows the task and reports the pointer;
// selection, dragging and the menus belong to the window.
Rectangle {
    id: card

    property var task
    property bool selected: false
    property string accent: "#FFD60A"
    property int cornerRadius: 0

    signal picked()
    signal edited()
    signal menuRequested()
    signal dragMoved(point position)
    signal dragEnded(point position)

    readonly property bool waiting: task.status === "needs_human"
    // The assignee and the model it runs on, whichever of the two is known.
    readonly property string who: [task.assignee, task.model || ""].filter(function(part) { return part !== "" }).join(" · ")

    height: body.implicitHeight + 20
    radius: cornerRadius
    color: mouse.containsMouse || selected ? "#232329" : "#1a1a1f"
    border.width: selected ? 2 : 1
    border.color: selected ? accent : "#2c2c33"
    opacity: task.status === "done" ? 0.6 : 1

    Column {
        id: body
        x: 12
        y: 10
        width: parent.width - 24
        spacing: 4

        Text {
            width: parent.width
            textFormat: Text.PlainText
            text: "#" + card.task.id + "  " + card.task.project
            color: "#8a8a93"
            font.pixelSize: 13
            elide: Text.ElideRight
        }

        Text {
            width: parent.width
            textFormat: Text.PlainText
            text: card.task.title
            color: "#f2f2f4"
            font.pixelSize: 16
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }

        Text {
            visible: card.waiting && card.task.question !== ""
            width: parent.width
            textFormat: Text.PlainText
            text: card.task.question
            color: card.accent
            font.pixelSize: 13
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        Text {
            visible: card.who !== "" || card.task.stalled
            width: parent.width
            textFormat: Text.PlainText
            text: card.task.stalled ? qsTr("%1 · stalled").arg(card.who) : card.who
            color: card.task.stalled ? "#e5484d" : "#6d6d76"
            font.pixelSize: 12
            elide: Text.ElideRight
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // Without this the list takes the drag after a few pixels.
        preventStealing: true

        property point pressedAt
        property bool dragging: false

        onPressed: function(event) {
            card.picked()
            if (event.button === Qt.RightButton) {
                card.menuRequested()
                return
            }
            pressedAt = Qt.point(event.x, event.y)
            dragging = false
        }
        onPositionChanged: function(event) {
            if (!(event.buttons & Qt.LeftButton))
                return
            if (!dragging && Math.abs(event.x - pressedAt.x) + Math.abs(event.y - pressedAt.y) > 12)
                dragging = true
            if (dragging)
                card.dragMoved(mapToItem(null, event.x, event.y))
        }
        onReleased: function(event) {
            if (!dragging)
                return
            dragging = false
            card.dragEnded(mapToItem(null, event.x, event.y))
        }
        onCanceled: {
            if (dragging)
                card.dragEnded(Qt.point(-1, -1))
            dragging = false
        }
        onDoubleClicked: function(event) {
            if (event.button === Qt.LeftButton)
                card.edited()
        }
    }
}
