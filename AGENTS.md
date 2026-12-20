# MaxStudio — instructions for Codex

Read README.md and docs/HANDOFF.md first, followed by docs/requirements.md, docs/interaction-contract.md, docs/ux/critical-review.md and docs/windows-feasibility.md.

## Project state

Stage 01 adds the Windows installation and recording probe. See docs/reports/01.md for the build, actual tests and pending hardware checks. Max selected Figma v0.2 as the current working baseline on 2026-12-01; implementation, a final technology stack and all draft UX proposals are NOT thereby approved. The next project phase is prototype refinement unless the user explicitly assigns implementation.

## Development handoff

When Max assigns development, start with the assigned stage in docs/development-plan.md. Deliver its runnable artifact and write docs/reports/NN.md using docs/stage-report-template.md. Include the tested revision, CI and artifact links, actual outcomes and untested hardware cases. Provide Max with the manual check and Mia with the report link for review. Record their verdicts only when received. Use docs/codex-stage-01.md for the first assignment.

## Sources of truth

- GitHub docs: product requirements, interaction contracts, decisions, known issues and acceptance criteria.
- Figma: current visual screens and components. Resolve exact node IDs in docs/design/screens.json or docs/design/screens.md.
- Historical exports under docs/migration/source and docs/archive are provenance, not current implementation instructions. Their original Figma documentation nodes and v0.1 screens are intentionally removed after migration.

## Design and behavior

- Do not implement fixed demo navigation/data as application state. Preserve projectId, selectedTrackId, selectedClipId, cursor, range, source and version identity.
- A recording controls result by the armed track type; every Record/Stop entry invokes the same command.
- Fix/resolve the 8 P0 findings before treating the prototype as an executable specification.
- Keep audio device settings, per-track audio/MIDI input and virtual instrument selection separate.
- Preserve original recordings and MIDI. Edits/FX/version selection must be reversible. Model a new performance take separately from a processed version.
- Do not rename, recreate, delete, or replace retained Figma node IDs merely to change layout/text. Update documentation links whenever a justified replacement occurs.
- The INDEX/Scenarios frame is a review launcher, not a committed production navigation requirement.

## Windows implementation constraints

The product must be an installable Windows desktop app. Supported OS versions/architectures, native audio backend, latency/clock handling, dependencies and licensing must be decided and demonstrated, not inferred from the visual design. JUCE/Tracktion and Tauri + native engine remain evaluated options, not approved dependencies.

A clean-machine install and the two-guitar recording/save/reopen/export/USB-disconnect test in docs/acceptance.md are the first technical evidence gate. Do not claim real recording, recovery, AI integration or universal hardware support based on Figma.

## Scope discipline

This migration does not authorize starting implementation, choosing paid services, creating cloud infrastructure, publishing releases, or changing audiences. Continue the user's assigned phase. Record approved decisions and meaningful checks in docs/decisions.md and docs/CHANGELOG.md.

## Release targets and ownership

Target Windows 10 and 11 on x64 and ARM64. Start stage 01 on Windows 11 x64. Track build, install and audio verification separately. The first release is a local studio with stable source and clip identity, exact ranges and versions. End-user Mia exchange follows v1. Max is CEO, Mia is Product Owner and Codex is the development team. Max brings each report and his observations to Mia for review. Max owns acceptance and priorities.
