# Keeplink and DOTX v1.6.0 deployment handover — 2026-12-02

**Superseded for current state by [2026-12-03](deployment-2026-12-03.md)** (both switches
later flashed with the API-token build `8e741a1`). Content below is unchanged history.

**Owner confirms: “all good - firmware updated on both devices.”** This records
the owner's update of the supplied GoodTop v1.6.0/26900b1 images on Keeplink and
DOTX, not an assistant-executed flash or an independent post-update readback.

## Current state

| Device | Identity | Firmware / evidence |
|---|---|---|
| Keeplink KP-9000-9XHML-X V3.1 | MAC `78:d8:00:32:3e:d3`, last HTTP `172.22.201.134` | Owner-confirmed update to supplied v1.6.0/26900b1 image; exact local version, latest UniFi state and final port profiles not freshly read back |
| DOTX DX-1009N / **SW-MARCO** | MAC `06:0a:03:47:af:18`, last verified DHCP `172.22.201.176` | Same owner-confirmed update; prior working UniFi and port provisioning owner-confirmed. No independent post-update controller/ASIC readback |

- Both are non-PoE RTL8373, USWED36, no external agent host. DOTX Pico is removed.
- Copper1–8 → UniFi1–8; physical SFP+9 → **UniFi10**; UniFi9 synthetic/unused.
- Keeplink's earlier missing-adoption report and stopped login/TLS investigation
  are historical. Do not describe them as a newly established current failure or
  restart troubleshooting. No cause, auth failure or GCM nonce reuse was proven.
- User's latest “all good” is an owner outcome report. It does not establish exact
  cfgversion, per-port readback, all-VLAN throughput, cold-boot or restore acceptance.

## Merged source and retained output

`integration/goodtop-20261202` was fast-forward merged into
`custom/keeplink-dotx` at the owner's request. Integration included upstream
`07b76fc` (29 new commits), plus host portability fixes and actual-board mapping
regressions. Keep `main` upstream-only; no custom changes belong there.

Firmware source remains **`26900b1d27cea55fcd033df2d037839cfce5a0fd`**.
Later handover/merge commits are source history, not newly installed firmware.

| Image | SHA256 |
|---|---|
| `rtlplayground-v1.6.0-26900b1-KEEPLINK_KP_9000_9XHML_X_V3_1.bin` | `75a403694fd0206bab1ba2336650f3932c732d0e6086919e4f08131411f1dd30` |
| `rtlplayground-v1.6.0-26900b1-DOTX_DX_1009N.bin` | `2d2d234254d4b308fd741d62310c2c750262edbc49a1338e2efe9857ebe2b607` |

Both 524,288 bytes, CRC16 `0xb001`, correct non-PoE board/model markers and shared
configuration. Host UniFi 974/962/969 checks, all 16 base executables and STP
scenarios passed. XRAM 38,723/49,151 bytes; 10,428 bytes linker headroom; 140-byte
initial stack reservation, not measured runtime margin; all code banks fit.

Retained immutable local bundle:
`/Users/rico/switch-firmwares/output/goodtop-20261202-26900b1/`.
Its manifest `installed:false` and integration text describe **build-time evidence**;
do not silently rewrite that checksummed snapshot. This deployment record supplies
the later status. Older `goodtop-20261201-abe89f0/` bundle/backups stay preserved.
No off-machine binary/backup replication or tested restore is claimed.

## Configuration and authentication

- Firmware upload preserves saved startup, factory identity and separate native
  adoption/controller/config records. Agent/store/crypto implementations were
  unchanged from the prior custom source; no reset or forget was requested.
- Embedded `unifi off` is a commissioning default, not an override of saved
  startup. Reconnection is expected when saved `unifi on`/controller/key state
  remains intact; this expectation is not an independent post-update check.
- UniFi onboarding/provisioning **can replace local names/VLANs**. Owner observed
  this on SW-MARCO. Manage adopted port profiles in UniFi, not conflicting CLI.
  Intended shared profile mapping remains in the [earlier handover](handover-2026-12-01.md);
  final live profiles have not been queried.
- GUI authentication cannot be disabled by a current setting. `session 3600`
  extends inactivity timeout to one hour; saved startup is needed for persistence.
  User accepted leaving authentication unchanged; no auth bypass was added.
  GUI sessions are independent of UniFi adoption/encryption.

## Future checks and limits

Only with a new authorized task: match local `v1.6.0-26900b1`, MAC and actual
controller destination; verify online/adopted state and stored/running profiles,
SFP10 link and forwarding. Take fresh private backups before any further update.
Do not factory-reset/forget/delete adoption records to manufacture a result.
Resolve login and TLS trust with the owner, never bypass browser certificate checks.

Docs work adds no live flash, reboot, provisioning or traffic-test authorization.
Full installed-image readback, power-cut/adopted-state recovery and comprehensive
throughput/topology/UI-rate testing remain outside this deployment confirmation.

Related: [build/config reference](our-switches.md),
[integration tests](integration-2026-12-02.md),
[historical handover and recovery locations](handover-2026-12-01.md).
