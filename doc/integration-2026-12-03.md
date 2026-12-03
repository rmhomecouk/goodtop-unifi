# Upstream 1.7.0 integration and build — 2026-12-03

**Built and host-tested, not deployed.** The switches still run `58be433`
([deployment record](deployment-2026-12-03.md)).

- Custom base `bba9f28`, upstream `ca1eac7` (the one new commit: the agent reports the
  SFP+ module to UniFi; upstream says it was not run on a switch). Clean merge, build
  source `3a552dba91eb473691c7f6d929471372fb6f26c6` on `integration/goodtop-20261203`.
- Tests: image/config check, `unifi/test` (975, 995 and 1002 passed, 0 failed) and the
  base suite with STP scenarios all passed; `git diff --check` clean.
- Images (v1.7.0): Keeplink `c8a46ab2ab4fe0d39331319186846727acbeb8a079545494459fafc791ed0f27`,
  DOTX `f8933a5c04c25004973a0ab2b58b6b8c591e53b45fdfcc2ed9a5940bbd11f854`.
- XRAM 39086/49151 (was 38772), initial stack 137. Agent bank (BANK5) 45890 of 49152
  bytes: 3262 free.
- Bundle: sibling `output/goodtop-20261203-3a552db/` (`installed false`).
- Unchecked until flashed: the SFP tab for the Keeplink DAC in UniFi, and `/unifi.json`
  and the Dashboard card on this build. DOTX has no module, so nothing new shows there.
