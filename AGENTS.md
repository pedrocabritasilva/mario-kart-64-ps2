# Repository & Build Rules for AI Agents

## 1. Active Branch & Version Control (Mandatory)
- **Active development branch is `hd-boot-menu`:** Never commit or push changes to `main` unless explicitly instructed by the user.
- **Commit and push before building an ISO:** Every standard build (`make` / `make iso`) MUST run from a clean Git working tree so the embedded `SMK64_BUILD_ID` inside the PS2 ELF (boot stamp, Select menu, crash screen) and the ISO filename (`releases/SLUS_999.99.MarioKart64PS2_<short_hash>.iso`) match an exact commit pushed to `origin/hd-boot-menu`.
- **RC builds are strictly opt-in:** Never create `YYYYMMDD_RC<N>` builds unless the user explicitly asks for a temporary/uncommitted test ISO (`make iso RC=1`).
- **Keep build artifacts out of Git:** Never track or commit `build/`, `releases/`, `compilaciones/`, `*.iso`, or temporary scratch files.

## 2. Codebase Terminology & Naming
- **Use SpaghettiKart / MK64 decomp English terminology:** Align identifiers, headers, filenames, and comments with the English `mk64` / SpaghettiKart decompilation conventions (e.g., `vehicle_paths_table.h`, `use_banana_bunch_item`). Do not introduce new Spanish or Spanglish names.
