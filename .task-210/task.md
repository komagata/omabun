# Objective
Complete #210: Done column hidden by default in Omabun. Existing uncommitted implementation may already meet requirement; verify it and avoid redundant changes.

# Why
User: 「Doneの列はデフォルト非表示で。」 Completed work should not occupy a full column on startup.

# Scope
Main.qml, src/i18n/ja.json and README.md only if needed. Current checkout has preexisting changes in those files; preserve them and do not claim authorship. Baseline .task-210/baseline.patch. No other task. Host MCP fixes workspace; intentional dirty baseline.

# Files to inspect
/home/komagata/.codex/AGENTS.md; README.md; src/Main.qml (showDone, columns, shift, statusAt, doneStrip, C shortcut, contextMenu); src/TaskCard.qml; src/backend.cpp and backend.h (all statuses remain); src/i18n/ja.json; tests/omabun_tests.cpp; bin/build; bin/test; .task-210/baseline.patch.

# Implementation guidance
1. Inspect existing diff. Main.qml currently initializes showDone false, filters Done, offers C shortcut, collapsed strip and Hide action. shift and menu use all backend statuses. Preserve this working baseline.
2. Check default-hidden requirement against code. If already fulfilled, do not rewrite code; a no-code result is valid. README currently lists all columns and Done latest 50; minimally clarify that Done starts hidden and C or strip reveals it if absent from docs.
3. Build with bin/build (host compilation only). Do not run a GUI or bin/test on host. Coordinator will independently execute tests and UI in omabox. Report actual evidence and any defects requiring repair.
4. If a functional defect is discovered, report it via own channel before touching code; coordinator will issue bounded repair instructions. No speculative redesign or new tests mirroring implementation.

# Constraints
You are assigned implementation executor, not intake/coordinator. Do not create Kanabun tasks, change #210, invoke AO, or spawn subagents. Only additional writable location is your own channel subtree, never AO job/state root. No commits/push/releases/install/production/credential/config changes, API billing fallback, purchases, bypass flags, or permission expansion. Do not reset user changes. Read relevant skill instructions before code changes. No live Kanabun mutations from test app. Never launch GUI outside omabox. No need to run omabox yourself for this packet.

# Acceptance criteria
Default showDone=false and visible columns exclude Done. Done can be revealed/hidden. Task completion still possible while hidden. No data deletion. README correctly describes initial visibility. Existing code remains unchanged when sufficient.

# Validation
bin/build; git diff --check; inspect existing Done-related paths. Report commands and results honestly. Coordinator owns independent existing tests and GUI checks. No automated tests needed for documentation-only edit.

# Final report
State changed files, baseline behavior retained, commands and outcomes, any failures/assumptions/remaining risks. Do not declare Kanabun done. No nested delegation.
