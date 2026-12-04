# Upstream 1.8.1 integration and build — 2026-12-04

**Owner flashed both switches on 2026-12-04** (see Deployment below). Promoted to `custom/keeplink-dotx` and pushed.

- Custom base `0c380fd`, upstream `7918348` (five commits: 1.7.1, 1.8.0, docs, 1.8.1).
  Build source `42c8f9848dbfec3f8b6b7db834d59dd8f7d561ed` on `integration/goodtop-20261204`.
- One conflict, `html/index.html`: kept our `.badge.warn` rule with upstream's PoE
  lightning symbol (not visible on our non-PoE switches).
- 1.7.1: console `unifi controller <address>` also moves an adopted switch.
- 1.8.0: an adopted switch that lost its controller searches for it (sender of an SSH
  connection attempt, DHCP option 43, name `unifi`, configured address, gateway) and
  stores an address only after an authenticated answer.
- Tests: image/config check, `unifi/test` (1026, 1068 and 1075 passed, 0 failed), base
  suite and `git diff --check` passed.
- Images (v1.8.1): Keeplink `ab6011c8f70458053f0eb16d32138a8b36f22e0467f67c093159832401dbe749`,
  DOTX `b88a6a990d2dca1f57d0ce793f642652f1843aaf5a3e929ff8b69d2d4f6dd9b6`.
- XRAM 39150/49151, initial stack 137. **Agent bank (BANK5) 48403 of 49152 bytes: only
  749 free** (about 2150 before). Further agent features need care.
- Bundle: sibling `output/goodtop-20261204-42c8f98/`.
- Not checked: anything on hardware. Upstream's hardware results are from other models.
- Saved adoption record: format unchanged (no store files changed; the new `lost`/`n_found`
  fields are runtime state). 1.8.0 and 1.7.1 can now rewrite the stored controller address.
- Our SFP+ changes are identical before and after the merge; older bundle checksums pass.

## Deployment

The owner flashed both switches. Read from each Dashboard in the owner's signed-in browser,
about one to two minutes after the reboot:

| | SW-OFFICE-RACK-2G5 (Keeplink) | SW-MARCO (DOTX) |
|---|---|---|
| Version | `v1.8.1-42c8f98` | `v1.8.1-42c8f98` |
| UniFi | Adopted, AES-GCM, 1 inform ok, 0 failed | Adopted, AES-GCM, 2 informs ok, 0 failed |
| SFP+ (port 9) | 10G | 10G |

SW-MARCO port 1 (`MARCO-PC`) showed 10M; the cause was not examined. Not checked: the UniFi SFP
tab, the controller search, forwarding, cold boot and longer-term stability.
