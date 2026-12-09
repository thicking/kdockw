# KDockW Agent Guidelines

Rules that apply to every agent working on this repository, regardless of harness. Situational rules (Wayland surfaces, QML UI, KDE APIs, performance, docs/SEO, E2E scenarios) live in `.agents/rules/`; read the matching rule before working in its area.

## Project Scope

- KDockW is a dock for KDE Plasma 6 on Wayland only. Do not design for other desktop environments.
- When both a Qt API and a KDE API exist, use the KDE API. Follow the KDE HIG; prefer Kirigami / Kirigami Addons over plain QQC2.
- Never guess KDE APIs. Verify them against `docs/kde/` and the installed headers before implementing (see `.agents/rules/kde-api-verification.md`).
- KDockW is a dock: visual smoothness and responsiveness are non-negotiable (see `.agents/rules/performance.md`).

## Agent Workspace

- All agents follow the owner's Permanent Agent Workspace Policy: working
  materials that are needed to continue a task belong in
  `.agent-work/`, never in `/tmp`, `/var/tmp`, `/dev/shm`,
  `/run/user/$UID`, or another automatically cleaned directory. See
  `.agents/rules/agent-workspace.md`.
- `.agent-work/` is gitignored. Keep builds in `build/`, diagnostic profiles
  and logs in `diagnostics/`, and permanent documentation in `docs/` or
  Obsidian.
- For project scripts that support `TMPDIR`, use
  `$repo_root/.agent-work/tmp`; do not change the OS `TMPDIR` globally or
  reassign the host session's `XDG_RUNTIME_DIR`. Isolated disposable unit tests
  may keep their short system temporary paths.
- Long tasks maintain `.agent-work/sessions/<task>/STATE.md` so work can resume
  after a reboot, a new session, or a tool failure.
- Never start test `plasmashell` instances or full Plasma sessions with the
  UID of the primary desktop session. Use a separate VM or verify full
  process, user, IPC, and runtime-directory isolation before launch. A
  host-based test must use a distinct host-visible UID, be unable to see or
  signal primary-session processes, and have no access to the primary
  Wayland socket, user D-Bus, user systemd socket, or host system bus.
  `dbus-run-session`, a separate Wayland socket, and an isolated XDG profile
  are insufficient, even together. Keep cleanup inside the isolation
  boundary and target only verified resources owned by the experiment.
- After an unexpected user-session exit, reboot, or suspend, stop the
  experiment, preserve evidence, and investigate before resuming. Never
  automatically rerun the last experiment or a variant.

## Workspace storage hygiene

These rules apply to every task in addition to the temporary-resource
Definition of Done below.

- Measure the project size before resource-heavy builds or test matrices.
  Create scratch data under `.agent-work/sessions/<task>/` or
  `$CODEX_BUILD_TMP`, and clean it with `trap`/`finally` on success, failure
  and interruption.
- After a task, remove reproducible build outputs, ccache and package caches,
  downloaded test artifacts, copied browser/app profiles, raw logs and
  fixtures that no longer support an active acceptance or open investigation.
- Keep compact evidence: current release assets and `SHA256SUMS`, the release
  context, QA reports, JUnit summaries and only the screenshots/logs needed to
  verify an open issue. Do not retain a raw test environment when a report and
  a reproduction script are sufficient.
- Do not keep an unbounded chain of release candidates. Retain the published
  release assets, current production/development builds and the minimum
  rollback profile; remove superseded candidate packages and archives.
- Compress large logs that still have evidence value, verify the archive with
  `tar -tzf`, then delete the originals.
- Eliminate duplication across the source tree, Git history, worktrees,
  release bundles, staging directories and `.agent-work`. Git history, tags
  and published releases are the backup of committed source; do not keep
  multi-gigabyte bundle copies of commits already reachable from them.
- Never delete another agent's working material or a registered worktree
  without checking its Git status, active processes and owner approval.
- Record the before/after size, deleted and retained resources and remaining
  limitations in the final report.

## Development and manual acceptance environment

- TUXEDO OS is the normal development and manual-acceptance environment. The
  diagnostic launch path is `tools/kdockw-v080-dev-start` with an isolated
  profile under `diagnostics/v080-dev/profiles/`; restore with
  `tools/kdockw-v080-dev-stop-and-restore`. These launchers preserve the
  installed user configuration and must not be used to overwrite it.
- An acceptance profile must start from a current copy of the installed user's
  `kdockwrc`, including `DockEntries`, `PinnedLaunchers`, widgets, folders, icon
  order and placement, sizes, animations and appearance. New or empty profiles
  are seeded automatically; refresh an existing profile explicitly with
  `tools/kdockw-v080-dev-start --profile NAME --refresh-config`. Never
  handcraft a reduced profile and never copy a VM, fixture or another review
  profile. The production file is read-only; the previous profile config is
  archived under `diagnostics/v080-dev/backups/profile-config/`.
- The Debian 14 VM is no longer a mandatory development or acceptance
  environment. It is retained only for Issue #5 compositor research when its
  isolation is useful.
- Do not run nested KWin, restart Plasma, replace the installed dock, or run
  dangerous compositor experiments on the host session. Those experiments
  still require a separate isolated VM. Normal UI inspection through the
  diagnostic profile on TUXEDO OS is allowed and does not require a VM.
- After an unexpected user-session exit, reboot, or suspend, stop the
  experiment, preserve evidence, and investigate before resuming. Never
  automatically rerun the last experiment or a variant.

## Code Rules

- C++23, Qt 6, KDE Frameworks 6.
- Code is formatted with clang-format (enforced by the pre-commit hook).
- Commit messages are English and follow Conventional Commits (`feat:`, `fix:`, `docs:`, `refactor:`, …).
- Documentation, manifests, and PR communication are in English.
- When adding or removing a dependency (`find_package()` / `target_link_libraries()` in CMake), update the supported package metadata in the OBS packaging (`packaging/obs/kdockw.spec`, `packaging/obs/debian.control`) in the same change.

## Testing Strategy & Efficiency

- Match test scope to the changed code and regression risk. Prefer targeted checks;
  do not run the full CTest suite after every small edit.
- For small QML, UI, or settings changes, build affected targets when needed, then
  run the directly related QML/unit tests and relevant regression tests. UI
  changes still require visual acceptance by the owner in a real Plasma/Wayland
  session; automated tests do not replace it.
- For C++ or KDE/KWin integration changes, run the relevant unit/integration
  tests and nearby regression tests when risk warrants them. Run one full
  production CTest before completing a substantial change when its scope
  justifies the broader check.
- For documentation, ROADMAP, or SEO-only changes, check the affected documents,
  links, and formatting. Do not run CTest when application sources and test
  infrastructure are unchanged.
- For release preparation, run full production and diagnostic CTest, plus Distro
  E2E and release gates required by the current release policy. Do not weaken or
  omit required release checks to save time. The current policy and target list
  in `docs/releasing/` are authoritative if older instructions in this file or
  retained tooling mention inactive publication channels.
- Reuse prior test results only when the relevant code and test configuration have
  not changed since those results were obtained. Do not rebuild both production
  and diagnostic configurations without a concrete need.
- When a test fails, inspect its log and reproduce the specific test separately
  before deciding what to do next. Determine whether the failure is caused by
  the change, the environment, or known test instability. Do not automatically
  rerun the full suite after an isolated failure.
- Report a failed full run as failed even if an isolated retry passes. Record
  isolated retries separately. If instability is confirmed, preserve it as
  technical debt rather than hiding the failure.
- Do not run a third or later full suite for the same configuration unless a
  concrete technical reason justifies it, such as a code fix prompted by a
  failure or a required release gate. Do not repeat full runs merely to obtain a
  clean-looking percentage.
- Finish once the change is implemented, related tests pass, remaining checks
  are recorded honestly, and any needed manual-acceptance instructions are
  ready. Do not extend testing indefinitely for secondary diagnostic doubts.
- In the final report, list the tests run and their results, tests not run with
  the reason, and any remaining release or manual-acceptance checks.

### Performance Diagnostics and Acceptance

- Before measuring TaskManager performance, run the diagnostic functional
  preflight against the live KWin session. Verify existing windows and live
  appearance, metadata/icon updates, grouping, and removal. A static pinned list
  is not evidence that TaskManager is active; if preflight is invalid, discard
  the run from performance comparisons.
- Record the absolute executable path, application version, and ELF GNU Build
  ID for every compared run. Also record the profile/config hash, relevant
  environment, renderer, and workload schedule. Version strings alone do not
  establish that two measurements used the same binary.
- Before autonomous diagnostics or candidate runs, make and verify a
  permission-preserving backup of the production KDockW configuration. Keep
  diagnostic configuration isolated; do not overwrite production settings
  with a different profile if an exact backup is unavailable.
- Visual and performance regressions require owner acceptance in a real Plasma
  Wayland session before their related feature or release gate is marked
  accepted/done. Automated tests and synthetic measurements do not replace
  this acceptance.

## Podman / Buildah Resource Management

- Preserve Debian, Ubuntu, and Fedora base images, and the prepared CI builder/runtime images needed by the current release. Keep the current release's test environment and diagnostic artifacts until release acceptance is complete.
- Remove temporary Podman/Buildah containers, intermediate images, and temporary volumes created by a build or E2E process after successful testing and commit. Keep reusable build caches and named release images only when they are part of the current release environment.
- Scope cleanup to resources created by the current process. Never remove resources owned by other projects, including TimeOff and LLM-monitor. Do not use global cleanup commands such as `podman system prune -a`, `podman volume prune`, or `podman system reset`; do not force-remove shared resources.
- Build and E2E scripts should register their temporary resources and clean them with `trap` or an equivalent mechanism on success, failure, and interruption. Preserve logs, screenshots, and other diagnostic artifacts needed to investigate a failed run.
- Before cleanup, verify a resource's project and purpose. After cleanup, inspect `buildah containers` and `podman ps -a --external`; report pre-existing resources that are outside the task's ownership instead of removing them.
- Do not remove the v0.4.0 base images, prepared test environment, or diagnostic artifacts before release acceptance is complete.

## Pull Request Completion

- A PR is ready for review or merge only when every CI check on its head is green, the change has been QA'd in a running KDockW session, and review feedback is resolved.
- QA means exercising the changed behavior in a real KWin Wayland session (for example, maximize a window to check space reservation) and observing the result. Use `kwin-mcp` when the check needs automation. Passing unit tests or reading the code is not QA; never report a feature as working without having observed it.
- Fix E2E and CI failures the PR causes or exposes in that same PR. Do not merge with known E2E breakage or defer it to a follow-up.
- Reproduce and iterate on E2E failures locally with `tests/appium/run-e2e.sh` (Docker) until they pass; do not use repeated CI pushes as the debug loop.

## Visual Evidence for Pull Requests

- Every agent MUST upload media evidence to the PR body or a PR comment for every visual change before requesting or conducting PR review (including internal agent review), marking the PR ready for review, or merging it.
- Dynamic changes (animations, movement, interactive transitions, and live or real-time updates) MUST include a video of the changed behavior. Screenshots cannot replace that video. Use video whenever a change is not clearly static.
- Purely static visual changes may use screenshots instead of video.
- Capture the actual running implementation from the PR revision under review. The media MUST visibly demonstrate each changed appearance or behavior; logs, passing tests, mockups, and unrelated footage are not substitutes.
- For dynamic changes, show the trigger or setup and the resulting motion or live update, not just the final state.
- Use any suitable capture method within existing authorization and safety rules. If one method fails, try another available route (local, containerized, or remote); capture difficulty does not waive this requirement.
- Open the uploaded media and confirm reviewers can view it and the change is clearly visible. Refresh evidence when subsequent commits alter the demonstrated appearance or behavior.
- If no authorized capture route works, report the concrete blocker and required access; keep the visual work incomplete and the PR not ready for review until evidence is attached.

## Branding and Media Assets

- `branding/README.md` is the brand kit and the single home of promotional assets. Read it before creating or editing logos, social cards, screenshots, clips, or any promotional or website media, and follow its palette, wallpaper, and regeneration rules. Never reuse the old brand palette.

## Roadmap

- Obsidian `KDockW/_Roadmap.md` is the planning source for agreed scope and priorities; repository `ROADMAP.md` is its public view of approved milestones and progress. Draft Obsidian versions or ideas are not release commitments.
- Work only on an approved current milestone. Preserve the existing `⬅️` marker process, but do not move it or alter roadmap scope until the corresponding plan is agreed and reflected consistently in both documents.
- After finishing a feature, check the applicable approved ROADMAP items. When an approved milestone is complete, mark it ✅ and move ⬅️ to the next approved milestone in both documents as appropriate.
- Keep the tech stack table current when dependencies change.

## CHANGELOG

- Every user-visible change (feature, bug fix, behavior change) adds an entry under `## [Unreleased]` in `CHANGELOG.md`.
- Categories: `### Added`, `### Improved`, `### Fixed`, `### Removed`.
- Write in English, past tense, from the user's point of view (user benefit, not the commit message).
- Do not record changes invisible to users (internal refactors, CI, agent configuration).

## Release Notes & Changelog Writing Rules

**Audience:** End users, not developers.

All entries in `CHANGELOG.md` and GitHub Release descriptions MUST follow these rules:

1. Write in clear, natural English understandable to ordinary KDE Plasma users.
2. Describe **what was added, improved, fixed, or removed**, not how the underlying code works.
3. Use the sections `Added`, `Improved`, `Fixed`, and `Removed` where applicable.
4. Keep each item short, specific, and focused on a visible user benefit or behavior.
5. Combine multiple low-level fixes addressing the same user-facing problem into one meaningful entry.
6. Avoid implementation details such as internal classes, UUID handling, pointer tracking, QML bindings, D-Bus calls, race conditions, or rendering internals unless essential for users.
7. Do not copy commit messages, debugging logs, QA reports, or technical implementation summaries into release notes.
8. Preserve important information about new features, compatibility, changed defaults, configuration migration, known limitations, and removed support.
9. Never invent features, claim unverified improvements, or attribute a change to the wrong version.
10. Keep detailed technical explanations in QA reports, architecture documents, and Git commit history.
11. Maintain the same reader-friendly style in Russian release notes, using natural Russian rather than literal translations.
12. Before publishing, review every release note from the perspective of a person who has never read the source code.

**Examples**

Bad:
"Reconciled pointer focus across detached Wayland surfaces."

Good:
"Fixed dock magnification when moving between the dock and popup windows."

Bad:
"Resolved grouped TaskManager child-row index mapping."

Good:
"Fixed selecting a specific window from grouped previews."

Bad:
"Used bounded asynchronous MPRIS property verification with fallback routing."

Good:
"Added automatic volume control that works even when a player cannot adjust its own volume."

**Mandatory release gate:** A release is not documentation-ready if its changelog reads like a developer debugging report.

## Obsidian Project Documentation

- After completing each KDockW task, update the corresponding existing Obsidian project note with the work actually completed, relevant commit SHAs, verified test results, and discovered limitations.
- Keep approved roadmap scope synchronized with PM Compass in the Obsidian vault (`Projects/AGENTS.md` and `KDockW/AGENTS.md`): an approved stage is a parent task with independently verifiable results as subtasks. Check for an existing matching card before creating one.
- Keep implemented, investigated, planned, and externally blocked work clearly distinguished. Do not record a task as complete unless its result is supported by evidence.
- Reuse the existing KDockW notes and their structure; do not create a duplicate note when an existing history, status, verification, distribution, or research note is the right place.
- The Obsidian project guide (`KDockW/AGENTS.md`) owns documentation and PM Compass workflow. This file and `.agents/rules/` own repository implementation and release requirements; keep the scopes aligned without duplicating their detailed technical procedures.
- Obsidian is the planning source for agreed scope; this repository’s `ROADMAP.md` is a public view of approved items. Do not promote draft stages into release promises or change roadmap scope without owner agreement.

## Releases

- Releases follow the `release` skill (`.agents/skills/release/SKILL.md`) for versioning, document synchronization, signed tags, required checks, package validation, and GitHub Releases publication.
- GitHub Releases is the only KDockW publication channel. AUR, OBS, COPR, and Launchpad/PPA are inactive; do not create accounts, projects, credentials, keys, or publication steps for them. Retained adapters and legacy packaging recipes are not release gates or assets.
- From v0.3.2, the required package and Distro E2E targets are listed in `tests/distro/release-targets.txt` (currently Debian 13, Ubuntu 26.04 LTS, and Fedora 45). Compatibility targets are available only for explicit manual runs.
- On release, move every `[Unreleased]` entry into a `## [x.y.z] - YYYY-MM-DD` section and leave `[Unreleased]` empty.

## Distribution Support Policy

- The required release matrix is defined by `tests/distro/release-targets.txt` and the target metadata in `tests/distro/targets.tsv`. Starting with v0.3.2 it covers Debian 13, Ubuntu 26.04 LTS, and Fedora 45; update the representatives when the current Debian stable, Ubuntu LTS, or Fedora stable release changes.
- GitHub Releases is the only publication channel. Do not add AUR, OBS, COPR, or Launchpad/PPA to release gates, assets, credentials, or publication instructions.
- Older compatibility rows and their packaging recipes may remain for explicit manual checks. They are not required build/E2E targets or release assets; do not add separate release packages for obsolete releases.
- The scheduled workflow `.github/workflows/distro-release-watch.yml` tracks newly available current-family representatives for the required matrix, not every release offered by an external package channel.

### Agent Rules

- Keep manual compatibility recipes distinct from required release targets. A release-matrix change does not imply that a legacy recipe was removed.
- When removing a packaging recipe, cite the concrete unfixable build failure or blocking dependency requirement and update `tests/distro/targets.tsv`, the README installation table, and CHANGELOG (`### Removed`).
- Report EOL as lifecycle information; it does not add an obsolete release to the required matrix or create an external publication obligation.

## Definition of Done — temporary resources

- Own the temporary resources created for the task. Record project, agent/owner,
  task and a unique run ID before creating them. Run matching `codex-build
  preflight` and `codex-build run` for resource-heavy operations.
- Reuse suitable build directories and caches. Give each extra copy a concrete
  isolation purpose. Preserve current production and development builds.
- Before completion, remove owned, unused, reproducible build outputs,
  containers, images, temporary worktrees and diagnostic files. Check active
  processes, ownership, Git status, unpublished commits and branch integration
  first. Use ordinary worktree removal without force. Preserve other agents'
  resources, source changes, unintegrated branches, unique test evidence,
  working documents, databases, user settings and agent history. Leave uncertain
  resources in place. VM changes require a separate explicit authorization.
- Build/test scripts must clean their own resources through trap/finally on
  success, failure and interruption. Nested container commands must propagate
  `org.codex.project`, `org.codex.task`, `org.codex.run-id` from CODEX_BUILD_*
  with `--container-mutations`, or implement verifiable scoped cleanup.
  A before/after inventory difference alone does not establish ownership.
- Preserve the minimum sufficient failure evidence with a retention reason and
  review condition. Reuse an intact environment after a harness failure. Avoid
  global prune and age-only deletion.
- Measure disk before and after the task. Warn below 100 GiB. Below 50 GiB,
  provide reviewed peak additional disk demand using `--expected-write-gib`.
  The 40 GiB minimum start floor remains, and estimated writes must leave at
  least 30 GiB. Below 30 GiB the guard pauses its own noncritical heavy command,
  resuming from 35 GiB only when the other resource conditions pass.
- Report removed resources, retained resources with size, owner and reason,
  cleanup failures, and before/after free space. Record incomplete cleanup
  explicitly even when tests pass.

For one-off generated build/test scratch data use the run-owned
`$CODEX_BUILD_TMP` so the wrapper can clean it automatically. Save the minimal
failure evidence to the project session before the script exits. Register
retained production/dev outputs and reusable caches with size and purpose.
