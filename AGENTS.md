> 📚 [MeoArch 主文档 / Master Doc](https://github.com/QwQdoge/MeoArch-os-workspace/blob/main/docs/MEOARCH_MASTER.md)：全部仓库地图、操作手册、Cloudflare 清单、全部文档链接。<!-- meoarch-master -->

## Workflow rules from the owner (override anything below)

- Commit directly on the repository's current/default branch (`main` unless the repo is deliberately on another working branch). Do not create feature branches or PR branches unless asked.
- After committing, push immediately. Do not ask for permission to commit or push, and do not leave finished work uncommitted or unpushed.
- Keep verification minimal: run only the quick check for the touched code (typecheck or the one relevant test). Do not run full suites or write extra tests unless asked.
- Do the whole task in one pass; do not stop to ask routine questions that have an obvious default.
- Never put secrets, tokens or credentials in code, logs or commits.
- **Repository-first testing & local zero-wait pacman dev sync (never patch VM/local installed files directly, and do NOT trigger GitHub Actions CI for routine dev testing):** Always make fixes in the owning Git repository, commit, and push to `main` first. Then verify on the VM/device by running `curl -fsSL https://raw.githubusercontent.com/QwQdoge/meo-repo/main/tools/meo-dev-local.sh | bash -s -- <component>` (pulls `main` directly on the machine, compiles locally with `makepkg`, updates the local `[meo-dev-local]` pacman repo, and installs via `pacman` with zero cloud wait). Do NOT trigger GitHub Actions (`dev-publish.yml` or `release.yml`) unless the user explicitly asks to publish a remote package or beta/stable release. Never hand-edit installed system files or local VM configs as a shortcut, because local-only edits hide unpushed or packaging bugs.

## MeoUI specification (read before UI work)

- People: https://meoarch.org/docs/ . Agents: https://meoarch.org/llms.txt , then the Markdown pages it lists; start with https://meoarch.org/docs/meoui/for-agents.md (decision tables and checklists).
- Window chrome and toolbar, where app settings live and their categories, About, and open-source credits: https://meoarch.org/docs/meoui/app-shell.md .
- The canonical source is MeoUI `docs/design/`; the site is generated from it. If they disagree, MeoUI wins. Propose rule changes there, not in this repository.

# MeoKDE agent rules

## Start here

MeoKDE owns Plasma/KWin/KDE-native integration. Inspect `git status`, the affected package/native bridge, and its nearest contract/test before editing. Read only the relevant docs; do not scan all packages or historical material by default.

Read `docs/component-status.md` before changing shell composition, applet roles, standalone Dock code, old time/task surfaces, or deciding whether a historical component is still current.

## Scope control

Product contracts deliberately describe long-term MeoArch coverage. They are not an instruction to implement every missing feature during an unrelated task.

- Follow the current MeoArch milestone/scope contract when one is provided by the workspace/release task.
- Implement only the requested/current-milestone capability, work required to integrate it safely, and security/data-loss correctness fixes discovered directly in that work.
- Record unrelated bugs, missing features, architecture improvements, historical experiments, and technical debt instead of implementing them automatically.
- Do not restore an old branch feature merely because it is absent from `main`; first confirm that it still belongs to the current product direction.
- If a historical design conflicts with the current owning-repository contract, the current contract wins. Keep historical material only for migration/provenance where useful.

Repository cleanup, validation, and review tasks must not silently turn into open-ended feature development.

## Ownership

- Reusable platform-neutral MD3 controls/tokens/motion belong in MeoUI.
- Plasma packages, plasmoids, shell/layout defaults, themes, native KDE/Qt bridges, Meo.System, packaging, and KDE-specific policy belong here.
- Use real KDE/Qt/DBus APIs or a maintained KCM handoff. Do not fake network, Bluetooth, audio, brightness, power, task, display, or session state.
- Do not copy shared MeoUI components into this repository to avoid a dependency boundary.
- Code classified as Legacy in `docs/component-status.md` is not a target for new feature work unless the task explicitly revives/migrates it.

## User-approved desktop appearance

The user's Googlebook / Pixel reference images are the visual authority for
this task. Preserve Meo branding and functionality while following these
concrete requirements:

- **Latest user restriction (2026-10-14):** preserve the existing top-bar
  structure, placement, order, dimensions and component composition. Revert
  this pass's top-bar structural rearrangement while retaining color work.
  Reference-image guidance does not authorize further top-bar rearrangement.
- **User update (2026-10-17):** move the clock from the far left to the
  far right of the top bar. This narrowly supersedes the clock-placement
  restriction above; retain the other top-bar structure/dimensions and the
  full-width Shelf. Default shortcuts: Meta launcher, Meta+E files, Meta+I
  Settings, Meta+L lock, Meta+A Quick Settings, Meta+N notifications. Fixes
  must ship through source/package/install defaults, not only a test VM.
- **Preview before integration:** test subsequent UI candidates in isolated
  local preview files and the validation VM, and show the user screenshots.
  Only after the user reviews and approves may those UI changes enter the
  authoritative source, commits or an ISO. Store pending candidates under
  outputs; do not overwrite the production implementation before approval.

- **Order and change scope:** establish real boot/install viability before
  visual refinement. Compare each relevant image in the user-approved
  9to5Google Googlebook hands-on article with the corresponding actual Meo
  surface. Keep established structures such as the Shelf; refine expanded
  surfaces, borders, corners, components and hierarchy incrementally, with
  real-session verification after each coherent change.
  The user subsequently prioritized desktop UI: leave a functional installer's
  appearance alone; fix only installer defects that affect functionality.
- **Lock-screen repair first:** restore the existing Meo lock screen if it is
  not loading. Trace package contents,
  session selection, the active loader, QML imports/assets, runtime errors and
  fallback behavior; verify actual lock/unlock while preserving the existing
  authentication and secure session-lock authorities. The user subsequently
  authorized visual refinement after restoring this loading path: emphasize
  time/date, retain the wallpaper, simplify the unlock area and reduce bulky
  cards in line with the supplied reference. Use vertically stacked hours and
  minutes, a small date below, and a bottom lock glyph/unlock hint. Keep the
  default ambient view free of a large dashboard; reveal authentication on
  intentional interaction. Replacing the design does not
  repair a broken loading path; KDE/PAM must continue to own authentication.

- **Bottom taskbar / Shelf:** a full-width surface along the bottom edge, with
  the launcher and application icons centered inside it. Keep generous,
  consistent icon spacing, sizing and active/hover/pressed indicators. These
  reference images do not show a short floating Dock; do not turn the Shelf
  into a floating capsule merely because earlier wording called it a Dock.
  KDE remains the task/window authority; do not revive the legacy standalone
  Dock for this work.
- **Top status bar:** transparent background over the wallpaper, rather than
  an opaque KDE panel. Keep the existing approved component placement;
  the latest restriction above supersedes earlier reference-driven relocation
  of the clock, notifications or other top-bar entries.
- **Wallpaper-aware foreground:** black text and status glyphs over light
  wallpaper regions, white text and glyphs over dark regions. Determine
  contrast from the actual wallpaper region behind the relevant surface;
  system light/dark mode and the wallpaper's global average are insufficient
  for wallpapers with mixed brightness. Refresh after wallpaper, output or
  layout changes. Use cached, bounded sampling rather than continuous screen
  capture or per-frame analysis.
- **Coherent presentation:** reuse MeoUI semantic tokens and controls for
  typography, spacing, shape, surfaces and interaction states. Keep the
  wallpaper prominent and avoid dense toolbars, unrelated small buttons and
  inconsistent popup styles.
- **Runtime acceptance:** compare actual Plasma screenshots and interactions
  with the supplied references. Include full-width taskbar alignment, fully
  transparent top-bar background, and foreground legibility on light, dark
  and mixed wallpapers. Offscreen builds and screenshots prove only their
  own scope, not Live ISO or installed-system acceptance.

For this ISO validation task, run at most one VM at a time (default 2 vCPU /
4 GiB) and compile with one job by default. Check memory and free disk before
heavy work; preserve existing user builds, ISOs, VMs and uncommitted changes.

## Runtime system state

System-facing UI must derive variable facts and capabilities from the real runtime rather than hard-coded production values.

- Machine/session/hardware/service/account/package/configuration facts that can vary between systems must come from their authoritative KDE/Qt/DBus/native owner or a documented Meo.System contract whenever practical.
- Prefer maintained native APIs over parsing generic command output. Use stable read-only kernel/system interfaces only where no suitable owner API exists.
- Never substitute guessed or plausible hardware/system values when detection fails. Expose unavailable/unknown, hide the hardware-specific surface, or disable the capability with an explanation.
- Keep mutable state reactive where practical and re-read authoritative state after requested changes rather than assuming success.
- Test/preview fixtures may use fake deterministic values only behind explicit test/preview paths; production startup must not silently use them.
- Static branding, design policy, translated copy, stable identifiers, and the compile-time version of the exact component being run are product constants and may remain static.

This applies in particular to Meo.System, Plasma shell surfaces, Quick Settings, login/lock integration, system monitoring, power, displays, network, audio, Bluetooth, notifications, sessions, and hardware-dependent presentation.

## Validation matrix

Run only the checks matching the changed surface.

- Shell/script change: `bash -n` the affected entry points.
- Source-contract/theme/widget/input/auth change: run the matching unittest suite under `tests/`; use the full set from `.github/workflows/contracts.yml` only when the change crosses several areas.
- `native/system/` or related Meo.System change: mirror `.github/workflows/native-system-build.yml` — configure with `BUILD_TESTING=ON`, build, staged-install if relevant, then `QT_QPA_PLATFORM=offscreen ctest --test-dir build/native-system --output-on-failure --timeout 60`.
- Other native components: follow their nearest CMake target/workflow rather than compiling unrelated native trees.
- Shared visual primitive change: make it in MeoUI and satisfy MeoUI's own validation/Showcase requirements there.

Static/build/offscreen success does not prove a real Plasma/KWin session, hardware integration, login/session behavior, or live configuration changes.

## Live-system boundary

Do not restart/reload Plasma or KWin, log out, reboot, unload effects, switch display managers, or change the live display/theme/session state without explicit authorization. Prefer source, offscreen, staged, or VM validation first.

## Files and generated output

Keep maintained code contracts in `docs/`. Project records belong under `$MEO_DOCS_ROOT/Projects/meo-kde/`. Existing workflows may use ephemeral local build trees; retained evidence and deliverables belong under `$MEO_OUTPUT_ROOT/meo-kde/{build,install,validation,packages,tmp}/`. Do not invent machine-specific paths if those roots are unset.

Preserve unrelated dirty work. Never use broad deletion, `git reset`, or `git clean` as routine cleanup.

## Deferred user request: account avatar

TODO: synchronize user avatars globally with Meo Account, including login,
lock screen, desktop and Settings. The user explicitly deferred implementation
on 2026-10-14: first repair boot, installation and basic runtime viability.
Do not expand the current stabilization pass into avatar synchronization.

## MeoArch documentation map

- Docs site: https://meoarch.org/docs/ (MeoUI specification: app shell, settings pattern, page types, dynamic color, API lifecycle, localization). Agent entry points: https://meoarch.org/llms.txt and https://meoarch.org/docs/meoui/for-agents.md. The canonical source is the MeoUI repository `docs/`; if they disagree, the repository wins.
- Packaging and releases: https://github.com/QwQdoge/meo-repo - read its `AGENTS.md`, `docs/MEOARCH_IMPLEMENTATION_RUNBOOK.md`, `manifests/{beta,stable}/` and the "MeoArch repository release" workflow (https://github.com/QwQdoge/meo-repo/actions/workflows/release.yml).
- Release approval: the `sign-and-publish` and AUR jobs wait on the protected `release` Environment. After the owner confirms in chat, agents approve with `gh api -X POST repos/QwQdoge/meo-repo/actions/runs/<run>/pending_deployments -F environment_ids[]=<id> -f state=approved` (details in meo-repo `AGENTS.md`); the owner can also use Actions -> "Review deployments" -> `release`.
- Before tagging a component for release: its source archive must extract cleanly (no tracked build output such as `target/`, no absolute symlinks) and its CI must be green; tag the newest green commit.
- Other repositories: MeoUI (design system), meo-kde (Plasma shell), meo-ai (Meo AI), meo-api (cloud API), MeoArch-account (account app), MeoSettings, MeoArch-os-workspace (ISO/installer/repair), OmniStore, meo-login-manager, meo-repo (packages), meoarch-site (meoarch.org).

## Shared workspace rules (owner)

Source: the owner's local `projects/agent.md`, repeated here on purpose. These rules apply to every repository and win over generic caution in the rest of this file.

- "All repositories" means: the `projects` folder inside WSL Arch (`~/projects`), the Windows `projects` folder, and whatever `gh repo list QwQdoge` shows; confirm with `gh`.
- Reading a repository: `git pull` and `git push` first so it matches the cloud. If there are open PRs/branches, merge all of them. If a branch is large or needs a decision, ask once, then merge everything without asking again before each merge; after merging, ask whether to run tests. Exceptions: old dependency-bump branches and branches that are clearly unneeded.
- Work: update dependencies to the newest versions dynamically; only if a bug survives a real fix attempt, roll back and tell the user. Never create working branches: one shared workspace on the default branch, kept tidy. Push every piece of work to the cloud right away; always `git pull` then `git push`, no delay.
- Ask the user as little as possible: anything solvable by a simple attempt, or that matches the user's stated wishes, is done without asking. Ask only after repeated real attempts show the goal cannot be reached.
- Read every relevant document before working: local ones and https://meoarch.org/docs/ (agent entry: https://meoarch.org/llms.txt).
- Releases the owner asks for are authorized end to end (tag, manifest, dispatch, approve via `gh api .../pending_deployments`); do not stop for extra approvals.
- Never write personal or machine-specific details (usernames, absolute local paths, emails, VM or machine layout, secrets, resource ids) into repositories or published docs; keep them in local-only files (`~/.claude/CLAUDE.md`, the owner's local `projects/agent.md`).
