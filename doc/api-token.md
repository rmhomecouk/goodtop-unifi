# API token (design and UI mock-up)

**Status: implemented on branch `feature/api-token`; host-tested and flashed to both
switches (see "Hardware results").** The firmware, web UI card and host simulator
(`tools/httpd_sim.py`) all implement it.

## Behaviour

- Console/config command, persistent like `passwd`: `token <value> [rw]` sets it,
  `token off` removes it, `token` shows the state (never the value).
- Scripts send `Authorization: Bearer <value>`; the cookie login is unchanged.
- Value: 16-32 letters or digits. Short numeric tokens (e.g. 6 digits) can be
  guessed in about a million requests, so they are refused.
- **Read only (default):** GET of the status endpoints in [api.md](api.md) only.
- **`rw`:** also `POST /cmd`, except `passwd` and `token` (need a login).
- Never available to a token: `/config`, `/cmd_log` and `/flash.bin` (the saved config
  and command history hold the password and token in plain text), `/upload`,
  `/config` upload, `/reset`, `/l2_del.json`.
- `information.json` gains `"api_token":"off|ro|rw"`; the value is never returned.
- Wrong, missing or read-only token on `/cmd` or any closed endpoint: 401. A write
  token's `passwd`/`token`/`history` command: 400 with "Needs a login".

## UI (System tab, "API token" card)

Status badge, masked token field with Show, Generate (24 random hex characters from
`crypto.getRandomValues`), Copy, "Allow changes" switch, Apply, Remove token, and a
ready-made `curl` example. Apply and Remove ask for confirmation.
Only English strings were added; other languages fall back to English.

## Firmware

- Storage: `api_token[33]`, `api_token_rw` (sessions.c); +42 bytes XRAM in total.
- `httpd.c` only records the `Authorization` header pointer in `scan_header()`;
  the comparison (`token_check()`) and the endpoint list (`token_allows_get()`)
  live in bank 3 (sessions.c), because the web server's bank is full. A token
  never sets `authenticated`; it only sets `token_scope`, so every existing
  check still refuses it unless explicitly relaxed. The list is an allow list:
  a new endpoint stays closed to tokens until added.
- Whole token compared with no early exit; the header value must end at CR, LF,
  a blank or the buffer end.
- `/cmd` accepts a token only with `rw`. `cmd_restricted` is set for that request
  (decided when the headers arrive, so a body in a later segment stays restricted
  and another request cannot lift it): `passwd`, `token` and `history` then answer
  "Needs a login" (`history` prints the passwd and token lines as typed).
- `token` command: `cmd_parser.c` (`parse_token`); saved through the command
  history like `passwd`. Never prints the value.
- `information.json` reports `"api_token":"off|ro|rw"`.

## Tests

`test/test_httpd_tx.c` drives the real `httpd.c` + `sessions.c`: valid, wrong,
prefix, longer, other-scheme, empty and missing tokens; every closed endpoint
with a write token; query strings; read-only and write tokens on `/cmd`, a login
being unrestricted, and a body arriving in a later segment. Making the endpoint
check accept everything fails 3 of them. The rest of the host suite still passes.

## Hardware results (2026-12-03)

Built from `8e741a1`, flashed by the owner to both switches. Terminal test run by the
owner (the token was typed by the owner, not by the assistant); only PASS/FAIL lines
were kept. Both switches reported `v1.6.0-8e741a1` and a read-write token.

| Check (each switch) | Result |
|---|---|
| Token reads `information.json`, `ports`, `vlanlist`, `traffic`, `stp`, `lldp`, `vlan`, `l2` | 200 |
| No token, wrong token, last character changed | 401 |
| `/config`, `/cmd_log`, `/flash.bin` with the token | 401 |
| Web page with the token | 302 to login |
| Write token runs `lldp show` | 200 |
| Write token `passwd`, `token`, `history` | 400 "Needs a login" |
| `/cmd` with no token | 401 |

Owner also reports the token survived a reboot (configured and saved to flash).

Not tested on hardware: a read-only token (host tests and simulator only), the System
tab card, `/reset` and `/l2_del.json` with a token (they reboot or change the switch).
No guess-rate limit exists, and the token travels over plain HTTP.

## Known limits

Plain HTTP: the token is visible on the network, as the password and cookie already
are. No rate limiting or lockout on guesses. An uploaded config can contain the token.
