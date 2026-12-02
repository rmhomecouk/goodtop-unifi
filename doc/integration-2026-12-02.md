# GoodTop v1.6.0 integration candidate — 2026-12-02

**Build/test phase record:** integration was initially uninstalled. The owner
subsequently confirmed updating both devices and requested merging the branch.
It is now merged into `custom/keeplink-dotx`; see the
[current deployment record](deployment-2026-12-02.md). Build-time statements below
remain historical; no independent post-update hardware/controller check is claimed.

## Source and changes

- Branch: `integration/goodtop-20261202`, based on custom `f73877b`.
- Merged all 29 upstream commits through
  [`07b76fc`](https://github.com/Perkka2/goodtop-unifi/commit/07b76fc), clean merge.
- Final built source: `26900b1d27cea55fcd033df2d037839cfce5a0fd`, GoodTop v1.6.0.
- Original `custom/keeplink-dotx` and `main` were not changed. Previous `abe89f0`
  images and checksummed 2026-12-01 bundle are preserved separately.
- Relevant upstream work: common PHY/SerDes metadata/initialization refactor,
  external PHY reset sequencing, Keeplink V3.1 RTL8224 reset pin **GPIO30**,
  explicit USWED36 defaults on both boards. DOTX RTL8224 reset remains GPIO_NA;
  DOTX GPIO30 is SFP detection, not a new reset assignment.
- Upstream PoE changes are included in source but disabled on both non-PoE images.
- UniFi crypto, protocol state machine and persistent store files are unchanged
  from the prior custom branch. Agent hardware mapping follows the upstream refactor.
  No new authentication/GCM diagnosis or live compatibility result is claimed.

## Local integration fixes

- `httpd/page_impl.c`: add an explicit `break` to an empty final switch default,
  making it valid C11; no intended runtime behavior change.
- Host NIC test: use Darwin `-dead_strip` rather than GNU `--gc-sections` on macOS.
- STP host fixture: isolate libc HTONS/NTOHS and LITTLE_ENDIAN macros so it uses
  uIP's expression and byte-order convention. The initial macOS macro collision
  produced false BPDU failures; after correction all scenarios pass. No STP
  production implementation change was made.
- Add actual-board tests, compiling each production board definition and
  `machine.c`: nine physical ports, invalid-port lookups, PHY/SFP lane usage,
  board-specific reset/detect pins and Flex8 SFP9→UniFi10 translation.
  These test metadata/functions, not real GPIO waveforms or electrical timing.
- Image verifier checks all five bank window limits and new board metadata.
  `--revision` now reads version/config from the selected commit, supporting
  archived v1.5.1 images without confusing them with current v1.6.0 filenames.

## Validation results

| Check | Result |
|---|---|
| UniFi host ASan/UBSan shapes | Flex5 974, non-PoE Flex8 962, PoE Flex8 969 checks; 0 failed, valid inform JSON |
| Base host suite | All 16 executables passed, including HTTP TX, VLAN/PVID/table/JSON, CPU VLAN variants, timers, NIC RX, LACP, IGMP, LLDP and both actual-board fixtures |
| STP simulation | All scenarios passed with host sanitizers; firmware still retains owner STP-off startup default |
| Keeplink and DOTX SDCC builds | Both succeeded with the existing matching patched toolchain, no new firmware build errors |
| Images | Both 524,288 bytes, correct header/board-model marker and CRC16 `0xb001` |
| Config | Same shared VLAN/PVID/name/NTP file, SHA256 `f3387ed64a1c18130eb8ca830d335aa7eda19ff052288b74d61c9ce625655ffe`; `unifi off` commissioning default |
| Board/personality | Non-PoE USWED36, NO_POE=1, FLASH_DUMP=1; physical SFP9 maps to UniFi10, synthetic UniFi9 unused |
| Live hardware/controller tests | Not performed; no firmware upload, reboot, adoption, VLAN/profile changes or traffic test |

Both builds allocate **38,723 / 49,151 bytes XRAM**, leaving **10,428 bytes**.
Compared with prior `abe89f0`, allocated XRAM increased by 8 bytes; do not claim
an overall XRAM saving. Initial stack reservation increased **137→140 bytes**,
not a measured runtime stack high-water. BANK5 is 44,219 bytes; all banks fit
48-KiB windows. Actual RAM/code/timing under controller traffic remains untested.

## Candidate artifacts

| Target | Filename | SHA256 |
|---|---|---|
| Keeplink V3.1 | `rtlplayground-v1.6.0-26900b1-KEEPLINK_KP_9000_9XHML_X_V3_1.bin` | `75a403694fd0206bab1ba2336650f3932c732d0e6086919e4f08131411f1dd30` |
| DOTX | `rtlplayground-v1.6.0-26900b1-DOTX_DX_1009N.bin` | `2d2d234254d4b308fd741d62310c2c750262edbc49a1338e2efe9857ebe2b607` |

Original outputs: `output/<TARGET>/` in the fresh `goodtop-unifi-work` checkout.
Retained candidate bundle:
`/Users/rico/switch-firmwares/output/goodtop-20261202-26900b1/`.
Contains images, manifest, checksums, maps/memory reports, configuration, final
test/build logs, integration record and previous device handover. No credentials,
adoption keys, raw controller replies or full flash backups are included.

Recheck from a clean integration checkout:

```sh
python3 tools/check_our_switches.py --images --revision 26900b1
gmake -C unifi/test
gmake -C test CC=clang
```

Logs in sibling `reports/`: `goodtop-integration-20261202-build-final.log`,
`goodtop-integration-20261202-unifi-tests-final.log`,
`goodtop-integration-20261202-base-tests-final.log`.

## Deployment gate at build time — historical

Do not flash automatically. Obtain a separate device-specific authorization,
confirm current identity/version/controller profiles and preserved adoption/store
compatibility, then take fresh private backups. Validate real PHY initialization,
SFP10 controller mapping, management/forwarding and config persistence after any
authorized update. Startup defaults do not replace saved startup, and adopting/
provisioning can overwrite local names/VLANs. Do not reset/forget either device.

Exact currently installed GoodTop revisions remain unverified. The owner's prior
DOTX success does not prove this new candidate works on hardware. Keeplink's
stopped check stays stopped; the reset-pin correction does not establish the
cause of its earlier adoption symptom. Off-machine backup/restore not verified.
