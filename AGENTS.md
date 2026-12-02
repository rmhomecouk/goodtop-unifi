# Keeplink and DOTX GoodTop builds

- Read `doc/our-switches.md` before working on these targets. This is a fresh
  direct fork of Perkka2/goodtop-unifi, not the historical local checkout.
- Keep main upstream-syncable; custom work is on custom/keeplink-dotx.
- Upstream v1.6.0 candidate is isolated on integration/goodtop-20261202.
  Read `doc/integration-2026-12-02.md`; built source 26900b1 is NOT deployed.
  Original custom branch and abe89f0 bundle remain unchanged.
- Read `doc/handover-2026-12-01.md` for current evidence. Owner confirms DOTX is
  SW-MARCO, working in UniFi with port provisioning. Exact installed GoodTop
  revision is not independently read back. Keeplink adoption remains unverified;
  owner requested leaving it alone. Native 62c4a6e is the prior verified baseline.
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
