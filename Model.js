.pragma library

// Pure helpers for the kanabun board. kanabun's output is treated as
// untrusted: it is bounded and coerced here before anything is displayed.

var MAX_TASKS = 300
var MAX_TEXT = 300
var STATUSES = ["todo", "doing", "needs_human", "done"]

function text(value) {
  if (value === null || value === undefined) return ""
  return String(value).replace(/\s+/g, " ").trim().slice(0, MAX_TEXT)
}

// `kanabun ls --json` -> rows, newest first (a higher id is a later task).
function parseTasks(raw) {
  var list
  try { list = JSON.parse(raw) } catch (e) { return null }
  if (!Array.isArray(list)) return null

  var rows = []
  for (var i = 0; i < list.length && rows.length < MAX_TASKS; i++) {
    var task = list[i]
    if (!task) continue
    var id = Number(task.id)
    if (!(id > 0) || Math.floor(id) !== id) continue
    rows.push({
      id: id,
      title: text(task.title),
      project: text(task.project),
      status: STATUSES.indexOf(task.status) >= 0 ? task.status : "todo"
    })
  }
  rows.sort(function(a, b) { return b.id - a.id })
  return rows
}

// What a click on a task's status sets next.
function nextStatus(status) {
  if (status === "todo") return "doing"
  if (status === "doing") return "done"
  if (status === "needs_human") return "doing"
  return "todo"
}

function countWaiting(rows) {
  var count = 0
  for (var i = 0; i < rows.length; i++) if (rows[i].status === "needs_human") count++
  return count
}

// kanabun is run through sh only to find it in ~/.local/bin; the arguments
// travel as positional parameters and are never interpolated into the script.
function command(args) {
  return ["sh", "-c", "PATH=\"$HOME/.local/bin:$PATH\"; exec kanabun \"$@\"", "kanabun"].concat(args)
}

function listCommand() { return command(["ls", "--json"]) }
function addCommand(title, project) { return command(["add", "--project", project, "--", title]) }
function titleCommand(id, title) { return command(["update", String(id), "--title", title]) }
function statusCommand(id, status) { return command(["update", String(id), "--status", status]) }
function removeCommand(id) { return command(["rm", String(id)]) }
