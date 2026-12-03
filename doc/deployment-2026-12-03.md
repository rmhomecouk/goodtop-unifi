# Keeplink and DOTX API-token deployment handover — 2026-12-03

**Owner flashed both switches with the token build (source `8e741a1`) and confirmed the
token survived a reboot.** This is the current deployment record; it follows
[2026-12-02](deployment-2026-12-02.md) (v1.6.0/26900b1) and does not rewrite it.

## Current state

| Device | Identity | Evidence |
|---|---|---|
| Keeplink KP-9000-9XHML-X V3.1 (`SW-OFFICE-RACK-2G5`) | MAC `78:d8:00:32:3e:d3`, `172.22.201.134` | Reports `goodtop-unifi 2M_PCB23_V3_1 v1.6.0-8e741a1`, token scope `rw` |
| DOTX DX-1009N (`SW-MARCO`) | MAC `06:0a:03:47:af:18`, `172.22.201.176` | Reports `goodtop-unifi PCB_SWTG118AS_V1_0_11430 v1.6.0-8e741a1`, token scope `rw` |

- Version and token scope were read **through the token API** by an owner-run terminal
  test (the owner typed the token; the assistant never sent it). This is independent
  confirmation of the running version, not of the flashed file's checksum.
- Flashing, token configuration, saving to flash and the reboot were done by the
  owner; the reboot persistence is owner-reported, not observed by the assistant.
- Controller adoption state, UniFi port profiles, forwarding and SFP10 were not checked.

## What changed

Bearer-token access to the HTTP API; design and test table in
[api-token.md](api-token.md). `token <16-32 letters/digits> [rw]` / `token off`, shown in
the System tab, saved like the password. A token is not a login: it reads an allow list
of status endpoints and, with `rw`, runs console commands except `passwd`, `token` and
`history`. Plain HTTP, no guess-rate limit; a write token can still reboot or
reconfigure the switch.

## Source and retained output

Branch `feature/api-token` was fast-forward merged into `custom/keeplink-dotx` and
pushed (`f198a03`). Firmware source is **`8e741a1a131de1540b69295a111424a60e0bee8d`**;
later commits are documentation only and do not re-version installed images.

| Image | SHA256 |
|---|---|
| `rtlplayground-v1.6.0-8e741a1-KEEPLINK_KP_9000_9XHML_X_V3_1.bin` | `c991fc81c63b74cc0dd8d5e318f967c0a93cb769d8d9cf2601033ca8e09578c2` |
| `rtlplayground-v1.6.0-8e741a1-DOTX_DX_1009N.bin` | `0f69e6f035a69e5acb54fe48a4a4085a04cb67b0979e7a5658bd0b7e96e834e9` |

Both 524,288 bytes, verified non-PoE USWED36. XRAM 38,765/49,151 (+42 bytes against
26900b1); initial stack reservation 140 bytes, not a measured runtime margin. Host
tests: UniFi 974/962/969 checks and the base suite pass, including new token scenarios.
The owner flashed the supplied images; the flashed files were not checksummed on the
devices. Earlier `cc8599b` and `-dirty` builds were superseded and are not retained.

Retained local bundle: `/Users/rico/switch-firmwares/output/goodtop-20261203-8e741a1/`
(images, manifest, maps, flags, config, logs, this handover). Older
`goodtop-20261202-26900b1/` and `goodtop-20261201-abe89f0/` bundles and rollback
backups are untouched. No off-machine replication or tested restore is claimed.

## Security note

The token used for testing was pasted into an assistant chat. The owner was advised to
replace it; whether that was done is not recorded here.

## Not tested

Read-only token on hardware (host tests and simulator only), the System-tab card on the
real switches, `/reset` and `/l2_del.json` with a token, power-cut recovery, and
everything listed as unchecked in [the 2026-12-02 deployment](deployment-2026-12-02.md).
A related read-only device readback is in [readback-2026-12-02.md](readback-2026-12-02.md).

## Addendum: Dashboard UniFi card (`58be433`)

A UniFi card on the Dashboard shows adoption state, controller, config version,
inform counters, last reply and auth failures, from the new read-only
`GET /unifi.json` ([api.md](api.md)). Labels are greyed like the System card; the
one-line summary shows only when the state needs explaining (not adopted, failing,
trial, off, rollbacks).

- Source `58be433` (images `rtlplayground-v1.6.0-58be433-*`), retained in
  `/Users/rico/switch-firmwares/output/goodtop-20261203-58be433/`:
  Keeplink `b28829d91235fc23b2342f70964a503d80e80d3103d9da8cf5c3e573543605da`,
  DOTX `0860892bd437ed95986e062d2e89406458ae51e14951d9740a7ec53ec5df0d7b`.
  XRAM 38772/49151.
- Owner flashed both and reports the card visible. The assistant did not read back
  the version of the final image.
- Lesson: the first build (`b05d796`) cut `/unifi.json` off after the controller
  address, because code in the agent's flash bank called `itoa16_html` and
  `json_char_to_html`, which live in the httpd bank, without a bank switch. The host
  tests do not build the agent and cannot catch this; only a flashed switch showed it.
  Code in `unifi/` formats its own output, or calls only unbanked helpers.
- `8e741a1` images are superseded as the installed build by `58be433`.

