# Goal
Complete Kanabun #210: Omabun Done column is hidden by default, preserving access to completed tasks.

# Decisions and assumptions
Assigned coordinator local-210-1, project omabun. HEAD af70e56fc03e3aa74a04ddc7c9c0586f0d596621. Preexisting uncommitted Main.qml, ja.json and README changes already implement folding Done. Preserve them; baseline.patch records them. One bounded executor gpt-6-luna low (mechanical validation/documentation), approved backup gpt-6.1-sol medium. Catalog confirms both. No need for Astra. Fixed workspace supplied by host MCP; intentional dirty baseline.

# Constraints and guardrails
Only #210. Single executor, max_attempts_per_item=6. No nested agents, AO recursion, commits, pushes, releases, purchases, API fallback, credential or permissions changes. Additional worker write grant only own channel subtree, no authoritative AO root. Preserve preexisting edits. GUI only in omabox and isolated fictional data. Coordinator independently reviews/tests. Human questions through Kanabun need.

# Checklist
- [ ] Verify and complete Done default-hidden behavior with minimal required edits and documentation.

# Validation strategy
Executor inspect Main.qml and build; document whether existing implementation already satisfies task. Coordinator inspect complete HEAD diff and baseline delta, build and independently run existing test suite in omabox, then exercise default hidden, C toggle, hide and reopen against isolated data. Record review through AO MCP.

# Completion criteria
Done task cards absent on startup; available upon request; hiding does not delete or alter data; existing active columns and completion paths retained. Successful build and independent tests. Report artifact locations and any remaining confirmation in Kanabun note/done. No install or publishing requested.
