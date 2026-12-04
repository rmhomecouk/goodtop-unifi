# Keeplink and DOTX GoodTop builds

- Read `doc/our-switches.md` before working on these targets. This is a fresh
  direct fork of Perkka2/goodtop-unifi, not the historical local checkout.
- Keep main upstream-syncable; custom work is on custom/keeplink-dotx.
- Before upstream syncs, fork changes or compilation, follow
  [the fork maintenance runbook](doc/fork-maintenance.md). It defines branch
  promotion, toolchain requirements, regression gates and immutable build bundles.
  Never infer permission to merge, publish or deploy from a read-only update check.
- Owner flashed both devices with the API-token build (source `8e741a1`, v1.6.0) and
  confirmed the token survived a reboot, then with the Dashboard UniFi-card build
  (source `58be433`, `GET /unifi.json`) and reports the card visible. Read `doc/deployment-2026-12-03.md` for current
  evidence (both report `v1.6.0-8e741a1` via the token API), `doc/api-token.md` for the
  feature, and `doc/deployment-2026-12-02.md` / `doc/integration-2026-12-02.md` for the
  earlier v1.6.0/26900b1 deployment and its build/test results.
- `doc/readback-2026-12-02.md` records a read-only readback of the 26900b1 state (both
  reported it). Controller adoption and UniFi port profiles remain unchecked.
- Installed build is now upstream 1.7.0 merged (source `3a552db`, owner-flashed on both;
  SFP+ module seen in UniFi): see `doc/integration-2026-12-03.md`. SW-MARCO only was then
  flashed with `099b304` then `4e010a2` (SFP+ readings, `sfp` byte dump): see `doc/sfp-readings-2026-12-03.md`.
- Installed on both switches: upstream 1.8.1 merge (source `42c8f98`, owner-flashed 2026-12-04); this
  supersedes the installed builds named below. See `doc/integration-2026-12-04.md`.
- Code in `unifi/` must not call httpd-bank helpers (`itoa16_html`, `json_char_to_html`);
  host tests cannot catch it. See the addendum in `doc/deployment-2026-12-03.md`.
- API token: a token is not a login (status endpoints; with `rw` also non-credential
  console commands). Never send or store a token or password on the owner's behalf:
  provide a script they run. Do not test `/reset` or `/l2_del.json` with a token.
- integration/goodtop-20261202 is merged into custom/keeplink-dotx.
  Older abe89f0 and 26900b1 bundles the 8e741a1 token bundle and the current 58be433 bundle are preserved
  separately.
- DOTX is SW-MARCO, previously owner-confirmed working in UniFi with provisioning.
  Keeplink's older missing-adoption symptom is historical, not a current failure
  claim; its stopped investigation found no established cause. Do not resume it.
  Native 62c4a6e is the prior independently verified baseline.
  DOTX's Pico is removed. A successful build is not an installed firmware revision.
- Both targets are non-PoE RTL8373: KEEPLINK_KP_9000_9XHML_X_V3_1 and
  DOTX_DX_1009N. Use USWED36, never a PoE board/personality/blob or official image.
- Physical SFP+ 9 maps to UniFi 10; UniFi 9 is synthetic. Preserve this working
  GoodTop compatibility mapping unless separately authorized to redesign it.
- Build/test requests authorize no live flash, reboot, adoption, reset, VLAN,
  controller or client-record changes. Old adoption/config records require review.
- Keep credentials, flash backups, startup exports and raw replies outside Git.
  Embedded reviewed shared configuration is not a live settings export.
- Firmware upload preserves saved startup and separate agent records. The embedded
  commissioning default is unifi off, but it cannot override preserved startup.
- Keep tests/build evidence distinct from hardware/forwarding/controller acceptance.
