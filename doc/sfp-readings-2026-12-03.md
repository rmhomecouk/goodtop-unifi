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
- Compliance shows `10GBASE-SR`, not `10GBASE-T`. The likely reason is that the module's
  EEPROM describes it as SR and names neither the copper code nor an RJ45 connector. The
  bytes were not read, so this is not confirmed.
- Voltage, current and transmit power are probably fixed values on this copper module.
- Not checked: web server responsiveness over time, and a DAC on this build.
