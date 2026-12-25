# Optional catalog and browser publication boundaries

GitHub Releases is the only active publication channel for KDockW packages.
KDockW also has an owner-confirmed KDE Store listing for catalog discovery; it
does not replace package releases or add a release gate. This document records
boundaries only and does not authorize changes to catalog listings.

## Current destination state

- **KDockW KDE Store card:** [record 2382610](https://store.kde.org/p/2382610/),
  owned by `thicking`. Verified read-only via OCS API on 2026-12-25:
  name `KDockW - Native Dock for KDE Plasma 6 Wayland`, current version
  `0.8.0`. The v0.8.1 update packet is prepared under
  `.agent-work/sessions/kde-store-2382610-2026-12-25/`; publication requires
  the owner's authenticated KDE Store session.
- KDE Store record `2376676` belongs to Krema (`isac322`), originally created
  by Byeonghoon Yoo. Do not edit it for KDockW; it is unrelated to the KDockW
  card `2382610`.
- AlternativeTo returned HTTP 403 during the last public audit. The identity, owner, and relationship are unverified. A 403 is not evidence that the listing exists or is absent.
- Launchpad/PPA is not used for KDockW releases. The original
  `isac322/krema` resources are unrelated and must remain unchanged.

Any future catalog changes require a separate owner decision and verified
destination. A listing must not be treated as a package publication channel or
as a prerequisite for releasing packages on GitHub. Never infer ownership from
a similar name, repository login, or historical Krema records.

Do not create a project or listing, upload a package, approve OAuth access, or
publish a change under this playbook. See
[`packaging/submissions/README.md`](../../packaging/submissions/README.md) for
the retained submission metadata and [`initial-channel-setup.md`](initial-channel-setup.md)
for the inactive adapter policy.

## Known release-tooling debt (recorded 2026-12-25)

- `scripts/prepare_submission_kit.py` expects a legacy `vX.Y.Z` tag
  (`release_tokens()` requires `context.tag == "v" + version`), so it fails on
  current `kdockw-vX.Y.Z` tags such as `kdockw-v0.8.1`. Its schema validation
  also assumes `v{version}` for `observed_release.tag`, and
  `packaging/submissions/kde-store.json` still carries a stale baseline.
- `scripts/release_stores.py` still pins `KDE_RECORD = "2376676"` (Krema) and
  reports KDE Store as `blocked`; it does not know the verified KDockW card
  `2382610`. Update the tooling and tests together before using the adapter
  for KDE Store updates. This debt does not block GitHub Releases.
