# Explorer folder-size opt-in

## Goal

Add an optional, per-user Windows Explorer integration to Bloodroot that can show
folder sizes in Explorer's Details view. The feature is off by default, lives
inside Bloodroot's Settings and installer/uninstaller flow, and never changes
system-wide Explorer settings.

## Constraints

- No administrator rights and no HKLM writes.
- No modification of Windows system files.
- The toggle must be reversible from Bloodroot; turning it off restores the
  Explorer state that existed before Bloodroot was enabled.
- Explorer must stay responsive; folder-size work is bounded and cancellable.
- If the installed Explorer build does not support the integration, Bloodroot
  reports that clearly instead of leaving Explorer in a broken state.

## Status

Implementation in progress. This document is updated with the chosen mechanism,
compatibility checks and verification evidence as the work lands.
