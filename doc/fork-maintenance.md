# Agent runbook: maintain and compile our GoodTop fork

Read [AGENTS.md](../AGENTS.md), [build/config reference](our-switches.md) and
[latest deployment evidence](deployment-2026-12-03.md) first. This runbook is for
source maintenance/builds; it grants no live device or controller access.
Update its deployment link when a later authorized deployment is documented.

## Repository and permissions

- Active fork: `origin` = `https://github.com/rmhomecouk/goodtop-unifi.git`.
- Direct parent: `upstream` = `https://github.com/Perkka2/goodtop-unifi.git`.
- `main` is upstream-only. Custom production source is `custom/keeplink-dotx`.
- Historical sibling `goodtop-unifi/`, RTLPlayground and Pico checkouts are
  preserved evidence, not the active fork. Locate the active repo dynamically;
  do not recreate the deleted rtlplayground-custom remote or discard old work.
- An update check permits fetch/review, not merge/build/flash. An integration or
  build request permits only that scope. Promote/push branches when requested;
  flashing, rebooting, adoption, profile changes and traffic tests need separate
  device-specific authorization. Never factory-reset/forget as a side effect.
- Inspect status before work. Preserve unrelated tracked/untracked changes,
  `.DS_Store`, output, private backups and credentials. No reset/force-push or
  broad clean/delete commands. Use explicit paths when staging; never `git add .`.

## 1. Review updates before integrating

From the active checkout:

```sh
git status --short --branch
git remote -v
git fetch --all
git rev-parse HEAD origin/custom/keeplink-dotx upstream/main
git rev-list --left-right --count custom/keeplink-dotx...upstream/main
git log --oneline custom/keeplink-dotx..upstream/main
git diff --stat custom/keeplink-dotx...upstream/main
```

Record exact custom base and upstream SHAs. Triple-dot diff shows changes from
the common ancestor; also compare relevant files directly against the custom
branch to identify interactions with our changes. Do not conflate a fetched
upstream SHA, custom/documentation HEAD and actual built/installed image SHA.

Review board/reset/PHY/SerDes mapping, VLAN/PVID application, UniFi port shape,
store layout/migration, crypto/auth, update/flash layout, toolchain patches and
RAM/code-bank effects. PoE source additions must not enable PoE on our targets.
Report relevant changes and unresolved risks, not just commit counts.

## 2. Isolate changes and preserve fork behavior

Only after integration is authorized and tracked work is clean or safely isolated:

```sh
git switch custom/keeplink-dotx
git switch -c integration/goodtop-YYYYMMDD
git merge --no-edit <reviewed-upstream-sha>
```

Use a unique branch name; replace placeholders, do not type angle brackets
literally. Feature/fix work similarly starts from custom on `feature/<topic>`
or `fix/<topic>`. Pin the reviewed upstream SHA so review and merge match.
Resolve conflicts deliberately; preserve upstream behavior unless a custom change
is requested. Document local deviations and add focused regressions. Do not
silently reintroduce historical custom GUI/protocol code.

Invariant targets: `KEEPLINK_KP_9000_9XHML_X_V3_1` and `DOTX_DX_1009N`, RTL8373,
**USWED36/non-PoE**, copper1–8→UniFi1–8, physical SFP9→UniFi10, dummy9 unused.
Keep owner-reviewed `configs/our-switches.txt` unchanged unless requested.
Keeplink external RTL8224 reset is GPIO30; DOTX external reset is GPIO_NA and
GPIO30 is SFP detection. GPIO metadata tests are not electrical validation.

## 3. Toolchain and host prerequisites

Use Python 3, GNU make, host C compiler, GNU binutils/objcopy and the project's
patched SDCC. Check `Makefile`, `sdcc/build.sh` and `sdcc/*.patch` at the selected
source revision; a stock or mismatched SDCC is not an interchangeable substitute.
If upstream changes patches/compiler requirements, rebuild following the project's
instructions; do not reuse a toolchain solely because its directory exists.

Known successful macOS environment (2026-12-02; verify paths before reuse):

- Host argp-compatible `gcc` wrapper: sibling `standalone-build-support/bin/`.
- GNU binutils: `/opt/homebrew/opt/binutils/bin`.
- Patched SDCC prefix: sibling
  `rtlplayground-standalone/toolchain/sdcc-1397895099`.

These are local aids, not portable dependencies or public artifacts. Do not copy
private migration helpers/credentials into Git. On a different machine resolve
equivalent dependencies or build the matching toolchain rather than guessing.

## 4. Test, commit and compile reproducibly

```sh
python3 tools/check_our_switches.py
gmake -C unifi/test
gmake -C test CC=clang
git diff --check
```

Retain full logs outside Git. Host tests use sanitizers; review actual results
and warnings. As of 26900b1, UniFi shapes pass 974/962/969 checks and the base
suite includes both real-board fixtures plus STP simulations. Counts may change;
zero failures and relevant coverage matter, not frozen totals. If a failure is
host portability, establish that with evidence—do not suppress assertions or
weaken warnings to manufacture a pass. Rebuild stale host binaries when source,
flags or dependencies changed, using narrowly scoped test clean targets only.

Commit reviewed source changes before final firmware compilation. The image
verifier rejects tracked dirty state; never bypass that gate. Save the full
`git rev-parse HEAD` as **build source revision** and record toolchain/flags.

Portable invocation, substituting a verified patched toolchain path:

```sh
MAKE=gmake sh tools/build_our_switches.sh SDCC_PREFIX=/path/to/patched/sdcc
```

Known local invocation from the active checkout (after checking sibling paths):

```sh
env PATH="$(pwd)/../standalone-build-support/bin:/opt/homebrew/opt/binutils/bin:$PATH" \
  MAKE=gmake sh tools/build_our_switches.sh \
  SDCC_PREFIX="$(pwd)/../rtlplayground-standalone/toolchain/sdcc-1397895099"
```

Redirect build/test output to uniquely named logs in sibling `reports/` when
available. The script builds machines **serially** because generated headers/HTML
are shared; parallel compilation inside one target is supported, concurrent
target builds in the same checkout are not. It enforces USWED36, compatibility
version 2.1.8.971, NO_POE=1, FLASH_DUMP=1 and the shared config. Reconfirm these
after upstream Makefile changes. Never substitute a vendor/official UniFi image.

The script runs image verification and writes `output/our-switches-manifest.json`.
After documentation commits, verify retained output with:

```sh
python3 tools/check_our_switches.py --images --revision <build-source-sha>
```

This command rewrites the working output manifest; it does not change retained
bundles. It requires clean tracked state, matching config and per-target `.ccflags`,
`.map` and `.mem` from the same build. Old binaries with newly overwritten map
files are not a valid archived verification set. Use a separate clean checkout
and retained evidence when checking an older source/config/toolchain.

## 5. Verify and retain a candidate

- Both images must be 524,288 bytes, expected board/model marker, CRC16 `0xb001`,
  correct config and non-PoE flags; all five code banks fit their 48-KiB windows.
- Record SHA256, config SHA256, full build/upstream SHAs, branch, version,
  toolchain identity, flags, test results and logs. Compare RAM/banks to the prior
  build; linker headroom and initial stack reservation are not runtime measurements.
- Before another build overwrites per-target outputs, create a **new** retained
  bundle `output/goodtop-YYYYMMDD-<short-build-sha>/` outside the checkout.
  Include binaries, manifest, per-target maps/memory/**.ccflags**, config, logs,
  handover and metadata. Fail on an existing destination rather than overwrite.
- Generate `SHA256SUMS` for bundle contents and run
  `shasum -a 256 -c SHA256SUMS` within it. Recheck older retained bundles untouched.
- Keep binaries/generated output out of source Git. Never include credentials,
  raw replies, adoption keys, startup exports or flash rollback backups in a public
  bundle/repo. Do not publish releases/assets unless separately requested.
- Immutable bundle `installed:false` means build-time status. A later deployment
  belongs in a new dated handover, not a rewrite of the checksummed snapshot.
  Local retention alone is not proof of off-machine replication or tested restore.

## 6. Document and promote only after authorization

Add a dated integration/build record with source/artifact SHAs, changes, tests,
known failures/limits and **not deployed** status. Link it from AGENTS/build docs.
Commit docs separately from compiled source; do not rebuild merely to make the
firmware SHA equal a newer documentation HEAD.

When promotion is requested and gates pass, verify custom hasn't advanced;
if it has, integrate its new commits and rerun applicable tests/builds first.

```sh
git switch custom/keeplink-dotx
git merge --ff-only <tested-integration-branch>
git push origin custom/keeplink-dotx
```

If fast-forward fails, stop and inspect; don't force/reset the branch. Keep
integration history and old bundles. `main` stays upstream-only; any requested
main refresh must be fast-forward-only from upstream, never our custom branch.

## 7. Deployment is a separate task

An authorized update must preserve identity, saved startup and native adoption/
controller records. Keep saved `unifi on` for already adopted units; embedded
`unifi off` is only commissioning default. Review store/updater compatibility
and take fresh private backups before future updates. UniFi owns adopted port
profiles; uploads and controller provisioning are different operations.

Record owner-confirmed outcomes separately from independent local version/MAC,
controller adoption, profile/ASIC, SFP10, forwarding, cold-boot and recovery checks.
Update current deployment handover, AGENTS entry points, homelab inventories/IPAM
and runbooks (their TL:DR and Version History too). Keep historical reports/bundles
frozen, protect unrelated homelab changes, and validate its docs site before push.
Never claim hardware/restore acceptance from host tests or a successful build.
