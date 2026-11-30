# Omabun

![The Omabun board](docs/screenshot.png)

An app for Omarchy that shows the [kanabun](https://github.com/komagata/kanabun) board as kanban columns. You can add, change, answer and delete tasks from it.

- The columns are To do / Doing / Needs you / Done
- In every column the newest task is on top (highest number first)
- A card in "Needs you" also shows the question
- The Done column is folded away, and holds the latest 50 when opened
- kanabun is read again every 3 seconds

Click a card to open the task's details: the question, body, result and notes in one place. Press one of the question's choices to answer with it at once.

![A task's details](docs/details.png)

Every task in the screenshots is made up.

## Using it

| Key | What it does |
|---|---|
| `N` / `Space` | New task |
| `E` / `Enter` | Edit the selected task (title and project) |
| `I` | Show the selected task's details |
| `A` | Reply to the selected task |
| `D` / `Delete` | Delete the selected task (asks first; it cannot be undone) |
| `←` `↓` `↑` `→` / `H` `J` `K` `L` | Select a task |
| `Shift` + `←` `→` | Move the task to the next column |
| `C` | Show or hide the Done column |
| `R` | Reload |
| `?` | The list of shortcuts |
| `Q` | Quit |

With the mouse, drag a card to another column to change its status. Click a card to open its details, or right-click it for a menu. The buttons under the details edit, delete or reply to the task (or answer it, when it has a question); the menu offers the same. Opening the details reads the task afresh, and long content scrolls inside the dialog. Click outside the dialog or press `Esc` to close it.

"Reply" in the menu, or `A`, opens the reply dialog, which shows the task's number and title and the latest question in full. Pressing one of the offered choices sends that answer at once; so do the choice buttons in the details. To answer in your own words, write the text and press "Send".

When a task in "Needs you" has a question, what you send is recorded as the answer to it. Otherwise it is an ordinary note. Neither changes the task's status or assignee. If the question changed in the meantime, or sending fails, your text is kept: press "Reload question", check it, and send again. After a timeout the reply may or may not have been recorded, so look at the task's notes before sending it again.

The interface follows the language picked in Omarchy (Setup > Language); English and Japanese are included. Dates follow that language's formats, or the system locale when no language is picked.

## Installing

The `kanabun` command must be on your PATH or in `~/.local/bin`.

```
bin/install
```

This builds a package and installs it. Omabun then appears in the app launcher (`Super + Space`).

## Development

```
bin/build             # build build/omabun
bin/dev-install       # build and install into ~/.local/bin (no sudo; it takes precedence over the package)
bin/test              # the backend tests, then the GUI tests inside omabox
bin/test --core-only  # only the backend tests, which need no desktop
```

kanabun owns the data. Omabun reads it with `kanabun ls --all --json` and changes it with `kanabun add`, `update` and `rm`. A reply first reads the task again with `kanabun show` to check that the question is still the same, then records an answer with `kanabun answer` or an ordinary note with `kanabun note`. To try it against another database, run `KANABUN_DB=/path/to/test.sqlite3 build/omabun`.

MIT License
