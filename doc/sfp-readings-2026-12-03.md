# SFP+ module readings — 2026-12-03

Our addition on top of upstream 1.7.0: the agent sends temperature, voltage, bias current,
transmit and receive power, and a `10GBASE-T` label rule (see [unifi.md](unifi.md)).

- Build source `099b304`, v1.7.0.
- Tests: `unifi/test` 975, 1017 and 1024 passed, 0 failed; base suite and image check passed.
- Images: Keeplink `5b5302409977e3781610ca29fdf3d3eda5849105fc931891662789b01f835099`,
  DOTX `f3490b323f95a29687d39e4fadebdcec09ea4faa3b8126334a41e0a524c74683`.
- XRAM 39114/49151, initial stack 137. Agent bank (BANK5) 47002 of 49152 bytes: 2150 free.
- Bundle: sibling `output/goodtop-20261203-099b304/` (`installed false` records build time).

## On hardware

- The owner flashed SW-MARCO (DOTX). The Keeplink was not reported as flashed and stays on
  `3a552db`.
- Owner's UniFi SFP tab, port 9: `PACBTECH` `PAC-10G-T`, serial `GW261198`, 10 GbE,
  temperature 51.25 °C, output -3.01 dBm, input -2.01 dBm, 3.37 V, 6 mA. UniFi accepts the
  number format.
- Compliance shows `10GBASE-SR`, not `10GBASE-T`, because the copper module's EEPROM says
  so (see the ID bytes below). The owner chose to report what the chip says, with no
  per-module exception.
- Two `sfp` readings gave the same voltage, current, transmit and receive power, while the
  temperature changed. Treat those four as fixed values on this module.
- Not checked: web server responsiveness over time, and a DAC on this build.

## The module's ID bytes

`sfp` now prints bytes 0 to 63 of the EEPROM (build `4e010a2`, v1.7.0, DOTX image
`6a2460c80687254bebf60a6f92748f531cb3834d82df9469892dfcde247bc937`, bundle
`output/goodtop-20261203-4e010a2/`). The assistant uploaded it to SW-MARCO at the owner's
request; the owner's `sfp` output has the new lines.

- Byte 2 connector `07` (LC), byte 3 `10` (10GBASE-SR), byte 36 `00` (no extended code),
  byte 12 `67` (10G), bytes 60-61 `03 52` (850 nm).
- Seller listing shown by the owner: `PAC-10G-T`, 10G copper RJ45, 30 m.
- The Keeplink was not flashed with `099b304` or `4e010a2`.
