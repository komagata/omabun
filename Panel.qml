import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// The kanabun board as a popup: one line to add a task, then every open
// task, newest first. Click a status to move it on, a title to rename it,
// and the cross (twice) to delete it.
Panel {
  id: root
  moduleName: "io.github.komagata.omabun"
  manageIpc: false

  property var anchorItem: null
  property var hostWidget: null
  readonly property var barIdentity: hostWidget || root

  property var tasks: []
  property string tasksRaw: ""
  readonly property int waiting: Model.countWaiting(tasks)
  property string error: ""
  property int editingId: 0
  property int confirmingId: 0
  property var afterAction: null

  readonly property color fg: bar ? bar.foreground : Color.foreground
  readonly property color dim: Qt.darker(fg, 1.6)
  readonly property string fontFamily: bar ? bar.fontFamily : Style.font.family

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  function open() {
    refresh()
    root.controller.show()
  }

  function close() {
    root.editingId = 0
    root.confirmingId = 0
    root.controller.hide()
  }

  function toggle() {
    if (root.opened) root.close()
    else root.open()
  }

  function switchPanel(direction) {
    if (root.bar && typeof root.bar.switchPanelFrom === "function")
      return root.bar.switchPanelFrom(root.barIdentity, direction)
    return false
  }

  function refresh() {
    if (!listProc.running) listProc.running = true
  }

  function applyList(raw) {
    // Replacing the rows would throw away a rename in progress.
    if (root.editingId !== 0 || raw === root.tasksRaw) return
    var rows = Model.parseTasks(raw)
    if (rows === null) return
    root.tasksRaw = raw
    root.tasks = rows
  }

  // One change at a time: a second one while kanabun is still running is
  // dropped rather than queued, and the caller keeps its input.
  function run(command, done) {
    if (actionProc.running) return false
    root.error = ""
    root.afterAction = done || null
    actionProc.command = command
    actionProc.running = true
    return true
  }

  function add(title, project) {
    title = title.trim()
    project = project.trim()
    if (title === "") return
    if (project === "") { projectField.forceActiveFocus(); return }
    run(Model.addCommand(title, project), function() { titleField.text = "" })
  }

  function rename(id, title) {
    title = title.trim()
    root.editingId = 0
    titleField.forceActiveFocus()
    if (title !== "") run(Model.titleCommand(id, title))
  }

  function remove(id) {
    if (root.confirmingId !== id) {
      root.confirmingId = id
      confirmTimer.restart()
      return
    }
    root.confirmingId = 0
    run(Model.removeCommand(id))
  }

  Process {
    id: listProc
    command: Model.listCommand()
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: root.applyList(String(text || ""))
    }
    stderr: StdioCollector {
      waitForEnd: true
      onStreamFinished: {
        var message = Model.text(text)
        if (message !== "") root.error = message
      }
    }
  }

  Process {
    id: actionProc
    stderr: StdioCollector {
      waitForEnd: true
      onStreamFinished: {
        var message = Model.text(text)
        if (message !== "") root.error = message
      }
    }
    onExited: function(exitCode) {
      var done = root.afterAction
      root.afterAction = null
      if (exitCode === 0 && done) done()
      root.refresh()
    }
  }

  Timer {
    interval: root.opened ? 3000 : 30000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }

  Timer {
    id: confirmTimer
    interval: 3000
    onTriggered: root.confirmingId = 0
  }

  KeyboardPanel {
    id: panel
    anchorItem: root.anchorItem
    owner: root.barIdentity
    bar: root.bar
    open: root.opened
    focusTarget: titleField
    contentWidth: panel.fittedContentWidth(Style.space(520))
    contentHeight: panel.fittedContentHeight(column.implicitHeight)

    Column {
      id: column
      width: parent ? parent.width : 0
      spacing: Style.spacing.rowGap

      Row {
        width: parent.width
        spacing: Style.spacing.controlGap

        TextField {
          id: projectField
          width: Style.space(120)
          placeholderText: strings.t("project")
          foreground: root.fg
          font.family: root.fontFamily
          Keys.onEscapePressed: root.close()
          onAccepted: root.add(titleField.text, projectField.text)
        }

        TextField {
          id: titleField
          width: parent.width - projectField.width - parent.spacing
          placeholderText: strings.t("add")
          foreground: root.fg
          font.family: root.fontFamily
          Keys.onEscapePressed: root.close()
          onAccepted: root.add(titleField.text, projectField.text)
        }
      }

      Text {
        visible: root.error !== ""
        width: parent.width
        textFormat: Text.PlainText
        text: root.error
        color: Color.urgent
        font.family: root.fontFamily
        font.pixelSize: Style.font.bodySmall
        elide: Text.ElideRight
      }

      Text {
        visible: root.tasks.length === 0 && root.error === ""
        textFormat: Text.PlainText
        text: strings.t("empty")
        color: root.dim
        font.family: root.fontFamily
        font.pixelSize: Style.font.body
      }

      ListView {
        id: list
        width: parent.width
        height: Math.min(contentHeight, Style.space(480))
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.tasks

        delegate: Item {
          id: row
          required property var modelData
          readonly property bool editing: root.editingId === modelData.id
          readonly property bool confirming: root.confirmingId === modelData.id

          width: list.width
          height: Style.spacing.popupRowHeight + Style.space(4)

          HoverHandler { id: hover }

          Button {
            id: statusButton
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(84)
            text: strings.t("status." + row.modelData.status)
            foreground: row.modelData.status === "needs_human" ? Color.urgent : root.fg
            fontFamily: root.fontFamily
            fontSize: Style.font.bodySmall
            bordered: true
            onClicked: root.run(Model.statusCommand(row.modelData.id, Model.nextStatus(row.modelData.status)))
          }

          Text {
            id: meta
            anchors.left: statusButton.right
            anchors.leftMargin: Style.spacing.controlGap
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(120)
            textFormat: Text.PlainText
            text: "#" + row.modelData.id + " " + row.modelData.project
            color: root.dim
            font.family: root.fontFamily
            font.pixelSize: Style.font.bodySmall
            elide: Text.ElideRight
          }

          Text {
            visible: !row.editing
            anchors.left: meta.right
            anchors.leftMargin: Style.spacing.controlGap
            anchors.right: removeButton.left
            anchors.rightMargin: Style.spacing.controlGap
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: row.modelData.title
            color: root.fg
            font.family: root.fontFamily
            font.pixelSize: Style.font.body
            elide: Text.ElideRight

            MouseArea {
              anchors.fill: parent
              cursorShape: Qt.IBeamCursor
              onClicked: {
                root.editingId = row.modelData.id
                editLoader.item.text = row.modelData.title
                editLoader.item.forceActiveFocus()
                editLoader.item.selectAll()
              }
            }
          }

          Loader {
            id: editLoader
            visible: row.editing
            anchors.left: meta.right
            anchors.leftMargin: Style.spacing.controlGap
            anchors.right: removeButton.left
            anchors.rightMargin: Style.spacing.controlGap
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: TextField {
              foreground: root.fg
              font.family: root.fontFamily
              verticalPadding: Style.space(3)
              Keys.onEscapePressed: { root.editingId = 0; titleField.forceActiveFocus() }
              onAccepted: root.rename(row.modelData.id, text)
            }
          }

          Button {
            id: removeButton
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            opacity: hover.hovered || row.confirming ? 1 : 0
            text: row.confirming ? strings.t("confirm") : "×"
            foreground: row.confirming ? Color.urgent : root.dim
            fontFamily: root.fontFamily
            fontSize: Style.font.bodySmall
            onClicked: root.remove(row.modelData.id)
          }
        }
      }
    }
  }
}
