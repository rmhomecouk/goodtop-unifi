# Our Keeplink and DOTX GoodTop firmware

Build/config reference for two non-PoE RTL8373 switches. Read the
[current deployment handover](deployment-2026-12-03.md): both devices run the
API-token build (`8e741a1`, v1.6.0), version read back through the token API; then
the Dashboard UniFi-card build (`58be433`, see the addendum there), owner-reported;
now v1.7.0 `3a552db` ([integration record](integration-2026-12-03.md)), owner-flashed; then SW-MARCO only has
`4e010a2` with [SFP+ readings and the `sfp` byte dump](sfp-readings-2026-12-03.md). DOTX is
SW-MARCO. Adoption/profile state is not claimed; docs authorize no live changes.

Both switches now run the upstream 1.8.1 merge (`42c8f98`), superseding the builds above:
[2026-12-04 record](integration-2026-12-04.md).

The [2026-12-02 integration record](integration-2026-12-02.md) covers upstream
v1.6.0 and passing host regressions. Integration is now merged into
`custom/keeplink-dotx`; documentation commits do not re-version installed images.

| Hardware target | PCB | UniFi personality |
|---|---|---|
| KEEPLINK_KP_9000_9XHML_X_V3_1 | 2M_PCB23_V3_1 | USWED36, non-PoE Flex 2.5G 8 |
| DOTX_DX_1009N | PCB_SWTG118AS_V1_0_11430 | USWED36, non-PoE Flex 2.5G 8 |

Physical ports 1–8 map to UniFi 1–8. Physical SFP+ **9** maps to UniFi **10**;
UniFi 9 is synthetic/down. This deliberately retains GoodTop compatibility.
Both installed switch flash chips are 4 MiB; images use the standard 512-KiB
layout, staging at 0x80000, native startup at 0x70000. No Pico is needed on DOTX.

## Configuration and commissioning

`configs/our-switches.txt` contains the owner's shared 12 VLANs, nine PVIDs, port
names, DHCP, LLDP, STP-off and NTP settings (60-minute interval, UTC/EU DST).
The only commissioning addition is `unifi off`. The full agent is compiled in;
this is not an agent-free build. Enable it only after separately authorized
deployment, saved-startup/agent-record review and management/forwarding checks.

**A firmware upload is not a settings reset.** The native boot updater preserves
saved startup and separate UniFi records. Embedded defaults do not replace them.
Keeplink can still have records from its earlier GoodTop adoption; DOTX's prior
Pico adoption was held on Pico flash, not equivalent native agent records.
Never assume either switch's existing agent sectors are blank or safe to erase.
Back up fresh startup, identity and full chip when available; verify sectors and
store-format compatibility. For an already adopted switch preserve saved `unifi
on` and its records; `unifi off` is only for separately authorized commissioning,
not a required step before an ordinary update. Do not forget/reset/adopt or delete controller
records as a side effect. Old controller plans may override the shared startup
after activation; reconcile ownership deliberately.

The last independently verified pre-GoodTop production revision was native
RTLPlayground `62c4a6e` on both switches. The latest v1.6.0/26900b1 update on both
is owner-confirmed; no new independent version/profile readback was performed.
Original MACs are Keeplink `78:d8:00:32:3e:d3` and
DOTX `06:0a:03:47:af:18`. Preserve their identity and existing VLAN management path.

## API token

Optional bearer token for scripts: `token <16-32 letters/digits> [rw]`, `token off`,
System tab card. Not a login; see [api-token.md](api-token.md) and [api.md](api.md).
The configured token is stored in the saved startup like the password, so never put
a startup export in Git. Image checks: `--revision 8e741a1` for the current images.

## Build and checks

Agents must follow [fork maintenance and compilation](fork-maintenance.md) for
future changes, upstream integrations, validation, packaging and promotion.

```sh
MAKE=gmake sh tools/build_our_switches.sh SDCC_PREFIX=/path/to/patched/sdcc
```

macOS needs the existing argp-compatible host compiler wrapper and GNU objcopy;
the SDCC patch set must match before reusing a toolchain. The script serializes
machine builds because generated version/HTML headers are shared. It forces
USWED36, NO_POE=1 and FLASH_DUMP=1 for both targets; no vendor PoE blobs are used.

```sh
python3 tools/check_our_switches.py
gmake -C unifi/test
```

Final image verification checks source revision, exact board/model marker, image
size/CRC, embedded configuration, non-PoE compiler flags and linker memory use.
Manifest: `output/our-switches-manifest.json`; binaries/maps remain gitignored.
For retained images after documentation commits, verify the pinned build source
with `python3 tools/check_our_switches.py --images --revision 8e741a1`.
Older `abe89f0` and `26900b1` bundles are retained separately as historical output.
Structural checks are not execution of the native config parser. Host tests are
not live controller/hardware acceptance; stack reservation is not measured stack
high-water. No cold boot, forwarding, VLAN throughput, UI rates or independent
adoption pass is implied by these checks; owner observations are recorded separately.

Keep `main` tracking Perkka2/goodtop-unifi; custom changes belong on
`custom/keeplink-dotx`. Preserve upstream behavior rather than silently porting
all old custom GUI/protocol changes. Upstream custom firmware downloads and its
reported-version fallback remain as supplied; no new updater/security behavior
is introduced by this build preparation.
