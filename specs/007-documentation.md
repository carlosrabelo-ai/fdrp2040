# 007 — Documentation

- Status: `implementing`
- Depends on: `001`, `002`, `003`, `004`, `005`, `006`

## Goal

A new contributor can learn what fdrp2040 is, how to build, flash, and exercise it with libfido2, and where protocol/architecture details live, using the full bilingual README pair and a `docs/` guide set — without changing firmware behavior.

## Invariants

From [000-constitution.md](000-constitution.md):

- English technical docs; `README-PT.md` and any `docs/*-PT.md` are Brazilian Portuguese counterparts.
- Bootstrap stubs from `001` already exist; this spec expands them to full product documentation.
- `docs/` is created and filled here, not in foundation.
- Documentation specs may use file-existence and bilingual pairing acceptance.
- Specs remain the behavioral definition; docs must not contradict `000`–`006`.

## Behavior

### README.md (English, full depth)

Expand beyond the stub to include, in skeleton-readme order as applicable:

1. Title and one-paragraph description
2. `## Highlights` — plain bullets (FIDO2/CTAP2, RP2040, zero heap, CTAPHID, ClientPIN protocol 1, resident keys)
3. `## Prerequisites` — Pico SDK, Arm GCC, CMake, optional libfido2 tools
4. `## Installation` / build — `make build`, flash UF2
5. `## Usage` — `fido2-token` / `fido2-cred` / `fido2-assert` pointers; link to `docs/` and `demos/`
6. `## Configuration` — `FDRP2040_USB_VID`, `FDRP2040_USB_PID`, `FDRP2040_UP_GPIO`
7. `## Development` — `make test`, `make quality`, `make flash`, specs-driven workflow
8. `## Project Layout` — top-level directories only (no deep `src/` file dumps)
9. `## License` — pointer to `LICENSE`

### README-PT.md

Mirror the same section structure and meaning in Brazilian Portuguese.

### docs/ tree

Create at least:

| File | Content |
| --- | --- |
| `docs/architecture.md` | Layer diagram prose: USB → CTAPHID → CTAP2 → crypto/flash/board; memory and flash map; note that U2F/`CTAPHID_MSG` returns `0x6D00` |
| `docs/building.md` | Pico SDK setup, `make` targets, VID/PID overrides |
| `docs/ctap-support.md` | Tables of CTAPHID and CTAP2 commands supported and limits (`maxMsgSize`, retries, reset window) |
| `docs/security-notes.md` | No SE/OTP caveats, self-attestation, BOOTSEL presence, flash region, heap ban |
| `docs/architecture-PT.md` | Portuguese counterpart of architecture |
| `docs/building-PT.md` | Portuguese counterpart of building |
| `docs/ctap-support-PT.md` | Portuguese counterpart of ctap-support |
| `docs/security-notes-PT.md` | Portuguese counterpart of security-notes |

Cross-links from README to these docs must resolve (relative paths).

### Consistency rules

- Product string, VID/PID defaults, and command codes quoted in docs must match the constitution.
- Do not invent unsupported CTAP commands.
- Demos referenced must exist under `demos/` from earlier specs.

## Acceptance

- `README.md` and `README-PT.md` contain the required sections listed above and are non-empty beyond the original one-line stub.
- All eight `docs/` files exist, are non-empty, and bilingual pairs cover the same topics.
- Relative links between README and `docs/` resolve to existing files.
- Human checkpoint: a reader can follow `docs/building.md` then `demos/conformance.md` without needing information that exists only in chat history.
- No firmware behavior change is required; `make quality` still passes.

## Out of scope

- Formal FIDO Alliance certification paperwork.
- Translating `specs/` (specs remain English-only).
- New protocol features.

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 007.1 Expand README.md — replace stub with full English product README per Behavior; locked by section headings review.
- [x] 007.2 Expand README-PT.md — bilingual sync of the English README; locked by matching section set.
- [ ] 007.3 Architecture and building docs (EN) — add `docs/architecture.md` and `docs/building.md`; locked by non-empty files and README links.
- [ ] 007.4 CTAP support and security docs (EN) — add `docs/ctap-support.md` and `docs/security-notes.md`; locked by non-empty files and README links.
- [ ] 007.5 Architecture and building docs (PT) — add `docs/architecture-PT.md` and `docs/building-PT.md`; locked by bilingual pairing with the English pair.
- [ ] 007.6 CTAP support and security docs (PT) — add `docs/ctap-support-PT.md` and `docs/security-notes-PT.md`; locked by bilingual pairing with the English pair.
