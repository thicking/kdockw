# DND-ICON-REG-01 — diagnostic run for the owner (2026-12-24)

Purpose: capture a monotonic-timestamped trace of one reorder that shows
the letter placeholder, and of the recovery when a new unpinned application
appears. No product behaviour is changed by this run; tracing is opt-in
(`--task-diagnostics`, diagnostic builds only) and bounded to
state-changing/anomalous events.

Diagnostic candidate: `build/v081-diagnostic-release/bin/kdockw`,
GNU Build ID `ecdc7b226b39af571ba538c451a1fd1dc5d27b1a`
(commit `5f60122`). The launcher installs this binary into `stage/`
when started, so if a previous diagnostic candidate is still running,
restore production first.

## Steps

1. Close the installed production KDockW (or, if a diagnostic candidate is
   running, restore production first):

   ```sh
   tools/kdockw-v081-dev-stop-and-restore
   ```

2. Record the current log position, then start the diagnostic candidate
   with tracing in a fresh isolated profile:

   ```sh
   wc -l diagnostics/v081-dev/logs/kdockw.log 2>/dev/null || true
   tools/kdockw-v081-dev-start --profile v081-trace --task-diagnostics
   ```

   Confirm the output prints
   `Verified KDockW candidate ELF: … (GNU Build ID ecdc7b226b39af571ba538c451a1fd1dc5d27b1a)`.
   If it prints a different Build ID, stop and report it — do not
   continue the run.

3. Reproduce scenario A: drag a running (unpinned) application to a new
   position until a letter placeholder appears (the reported case shows
   `O`). Note which application was dragged, the direction, and roughly
   when the placeholder appeared. **Leave the dock running** — do not
   close it, do not restart it, and do not open popups in between.

4. Snapshot the state: note which dock icons show letters and which show
   correct icons. (A screenshot is welcome but not required.)

5. Reproduce scenario B: launch a new unpinned application (for example
   Konsole from the Application Launcher) and wait until it appears in the
   dock. Note when the damaged icons recover.

6. Stop the candidate and restore production:

   ```sh
   tools/kdockw-v081-dev-stop-and-restore
   ```

7. Collect the trace — extract the log from the line recorded in step 2
   and attach it (or the whole file if it is small):

   ```sh
   grep -n "KDOCKW_ICON_REORDER\|KDOCKW_DOCK_ROW\|KDOCKW_TASK_DATA_TRACE" diagnostics/v081-dev/logs/kdockw.log
   ```

   The analysis needs the `[KDOCKW_ICON_REORDER]` lines around the drag
   and around the new application, including `tasks rowsMoved`,
   `presentation rebuild`, `iconName EMPTY`, `requestImage miss`,
   `iconReady`, `iconCacheVersion`, `dockItem source-changed` and
   `dockItem status-changed` events, in timestamp order.
