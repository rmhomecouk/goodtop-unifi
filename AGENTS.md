# Keeplink and DOTX GoodTop builds

- Read `doc/our-switches.md` before working on these targets. This is a fresh
  direct fork of Perkka2/goodtop-unifi, not the historical local checkout.
- Keep main upstream-syncable; custom work is on custom/keeplink-dotx.
- Before upstream syncs, fork changes or compilation, follow
  [the fork maintenance runbook](doc/fork-maintenance.md). It defines branch
  promotion, toolchain requirements, regression gates and immutable build bundles.
  Never infer permission to merge, publish or deploy from a read-only update check.
- Owner confirms both devices updated to the supplied v1.6.0/26900b1 firmware on
  2026-12-02. Read `doc/deployment-2026-12-02.md` for current evidence and
  `doc/integration-2026-12-02.md` for build/test results. No independent post-update
  version/adoption/profile readback was performed; do not imply one.
- integration/goodtop-20261202 is merged into custom/keeplink-dotx.
  Older abe89f0 and current 26900b1 output bundles remain preserved separately.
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
