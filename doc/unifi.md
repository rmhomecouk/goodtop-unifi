# UniFi device emulation

An optional agent lets a UniFi Network controller adopt and manage an RTLPlayground switch as a
UniFi switch. The agent runs on the 8051 of the switch. It uses no extra hardware and no extra
host. The UniFi identity is a build option. It is separate from the hardware `MACHINE`.

The agent was tested on a Horaco HC-SWTGW215AS (`MACHINE=SWTG024AS_A_V2_0_1_5C_1SFP`) as USWED35
(USW-Flex-2.5G-5). The controller was a UCG Ultra with UniFi Network 10.6.109.

The agent was also tested on a GoodTop GT-AFGW-SWTG218ANS (`MACHINE=GOODTOP_GT_AFGW_SWTG218ANS`)
as USWED37 (USW-Flex-2.5G-8-PoE). The controller was a self-hosted UniFi Network 10.6.109. Refer
to [Port shapes](#port-shapes).

Other switches and controller versions are not tested.

## Build

```
make MACHINE=SWTG024AS_A_V2_0_1_5C_1SFP UNIFI=1 UNIFI_VERSION=2.1.8.971
```

| Option | Meaning |
|---|---|
| `UNIFI=1` | enables the agent (`-DUNIFI`) with the UniFi model of the board, see [Port shapes](#port-shapes) |
| `UNIFI_MODEL` | a UniFi model code other than the one of the board; also enables the agent |
| `UNIFI_VERSION` | firmware version reported (default 2.1.8.971) |
| `UNIFI_MODEL_DISPLAY` | display name (default "Switch Flex Mini 2.5G 5") |
| `FLASH_DUMP=1` | only the flash backup features below; implied by `UNIFI=1` and `UNIFI_MODEL` |

The agent is in code BANK5 (flash 0x34000-0x3FFFF). Without `UNIFI=1` or `UNIFI_MODEL`, the build
does not change.

In the default shape, UniFi ports 1-5 are the front-panel ports 1-5 (`machine.phys_to_log_port`).
The agent does not report other ports, in particular the SFP+ port. These ports keep their VLAN
membership when the controller changes VLANs.

## Port shapes

The UniFi model code selects the port shape. The file `unifi/models.mk` lists the models and their
shapes. The file `unifi/uf_port.h` sets the shape itself.

A board names its model in its PCB source, next to `MACHINE_CHIPSET`:

```
#define MACHINE_UNIFI_MODEL USWED37
```

`make UNIFI=1` uses that model. A board without the line needs `UNIFI_MODEL=...`. To use the agent
on another board, add the line to the PCB source of that board. Use the model whose shape fits the
board.

| Model code | UniFi model | Ports reported | Necessary board |
|---|---|---|---|
| `USWED35` | USW-Flex-2.5G-5 | 5 copper ports | 5 or more copper ports |
| `USWED36` | USW-Flex-2.5G-8 | 10 | 8 copper ports and 1 SFP+ port |
| `USWED37` | USW-Flex-2.5G-8-PoE | 10, ports 1 to 8 with PoE | 8 copper ports and 1 SFP+ port |

In the ten-port shapes:

- UniFi ports 1 to 8 are the front-panel ports 1 to 8.
- UniFi port 9 has no hardware. It always reports no link. The agent accepts its settings and
  does not apply them.
- UniFi port 10 is the SFP+ port. The agent applies its VLANs and its name. The agent reports its
  link state, speed and counters. The SFP+ port has no copper PHY, thus the disable setting has no
  effect.
- An adopted switch that lost its controller looks for it (`find_ctrl()` in `uf_hw.c`).
  `uf_agent.lost` counts the informs in sequence without an authenticated answer. From
  `UF_LOST_TRIES` (4), the agent sends the discovery packets and `uf_agent_lost()` is 1. The glue
  then gives one address at a time to `uf_agent_try()`: the sender of a TCP SYN to port 22 (noted
  in the receive path of `rtlplayground.c`, the connection is refused as before), DHCP option 43,
  the name `unifi`, the address of a `unifi controller` line, the default gateway. The agent
  stores an address only after an answer with a correct GCM tag. After each other result, it uses
  the earlier address again. A round starts each 60 seconds, or immediately when a new address
  sends a SYN to port 22.
- The agent reports the module in the SFP+ port: `sfp_found`, and for a module `sfp_vendor`,
  `sfp_part`, `sfp_serial` and `sfp_compliance`. The firmware reads the first three when the module
  comes. The agent reads the transceiver codes (bytes 3, 6 and 8 of the EEPROM) one time for each
  module. `sfp_compliance` is `10GBASE-T` when byte 36 is 0x16 or 0x1C, or when the connector is
  RJ45 and the rate is 10G. Else it is the first standard that the codes name: a 10GBASE standard,
  then `DAC` or `Active cable`, then a 1000BASE or 100BASE standard. A module that names none has no
  `sfp_compliance`.
- For a module with internally calibrated diagnostics, the agent also reads and reports
  `sfp_temperature` (°C), `sfp_voltage` (V), `sfp_current` (mA), `sfp_txpower` and `sfp_rxpower`
  (dBm), each as text with two decimals. No light is `-40.00`. A module without diagnostics, such
  as a DAC, has none of these. UniFi accepts this format (seen on a DX-1009N). A copper module
  possibly gives fixed values for voltage, current and power, and can describe itself as an optical
  module. UniFi shows the data on the "SFP" tab of its Ports page. UniFi shows this tab
  only when an SFP+ port has a link.

### Boards that name a model

These boards name a model, thus `make MACHINE=<name> UNIFI=1` builds the agent for them.
"Tested" means that the agent was used on the switch. "Build only" means that the firmware builds
and that it was not run on the switch.

| Model | Board (PCB source) | `MACHINE` | State |
|---|---|---|---|
| `USWED37` | `PCB_AFGW_SWTG218ANS_V2_0_2_23308__POE` | `GOODTOP_GT_AFGW_SWTG218ANS`, `REALHD_PSW8_25MG` | Tested on the Goodtop switch |
| `USWED37` | `2M_PCB51_ML_V1_1__POE` | `KEEPLINK_KP_9000_9XHPML_X_V1_1` | Tested on the keepLiNK switch |
| `USWED37` | `2M_PCB51_ML_V1_2__POE` | `KEEPLINK_KP_9000_9XHPML_X` | Build only |
| `USWED36` | `PCB_SWTG018AS_A_V2_0_1_19649` | `GOODTOP_GT_ST018M`, `HORACO_HC_SWTG218AS`, `HORACO_HC_SWTGW218AS_V2_0_1_19649`, `MOKERLINK_2G08110GSN`, `AMPCOM_WAM902_SWTG018AS`, `SWTG018AS_A_V2_0` | Build only |
| `USWED36` | `PCB_SWTG118AS_V2_0_16029`, `PCB_SWTG118AS_V2_1_17462` | `HORACO_HC_SWTGW218AS_V2_0_16029`, `MOKERLINK_ZX_SWTGW218AS`, `HORACO_ZX_SWTGW218AS`, `XIKESTOR_SKS3200M_8GPY1XF` | Build only |
| `USWED36` | `PCB_SWTG118AS_V1_0_11430` | `DOTX_DX_1009N` | Build only |
| `USWED36` | `PCB_SWTG018AS_V2_1_0_19030` | `XIKESTOR_SKS3200_8E1X` | Build only |
| `USWED36` | `2M_PCB23_V2_0`, `2M_PCB23_V2_2`, `2M_PCB23_V3_1`, `2M_PCB23_V3_2` | `KEEPLINK_KP_9000_9XH_X`, `KEEPLINK_KP_9000_9XHML_X_V2_2`, `KEEPLINK_KP_9000_9XHML_X_V3_1`, `KEEPLINK_KP_9000_9XHML_X_V3_2` | Build only |
| `USWED36` | `PB_2132` | `GOALAKE_IG108` | Build only |
| `USWED36` | `PCB_K0801W_V2_0` | `HISOURCE_HI_K0801WS` | Build only |
| `USWED36` | `FG_8GT_1SX` | `RUIYING_RY_8GT_1SX` | Build only |
| `USWED36` | `S25G1109FP_V1_3` | `SIRIVISION_SR_S25G2109F` | Build only |
| `USWED36` | `2G5F_20G_V1_01` | `LIANGUO_HYWS_SGT0108S` | Build only |
| `USWED35` | `PCB_SWTG024AS_A_V2_0_1_19650__1S1C` | `SWTG024AS_A_V2_0_1_5C_1SFP`, `HONGYAVISION_LG_SG5T1__WEB_` | Tested on the Horaco HC-SWTGW215AS |
| `USWED35` | `PCB_SWTG024AS_V2_1_0_19023__1S1C` | `SODOLA_SL902_SWTGW215AS` | Build only |
| `USWED35` | `PCB_SWTG115AS_V2_0_16030`, `PCB_SWTG115AS_V2_1_17443` | `LIANGUO_ZX_SWTGW215AS`, `SODOLA_SL_SWTGW215AS_D` | Build only |
| `USWED35` | `2M_PCB38_V1_1` | `KEEPLINK_KP_9000_6XH_X` | Build only |
| `USWED35` | `PCB_K0501W_V2_0` | `DAVUAZ_DA_K6501W` | Build only |
| `USWED35` | `PCB_SL310S_4T1T1X_V1_0_1_24107` | `HORACO_ZX310S_4T2XH` | Build only |
| `USWED35` | `PCB_SWTG024AS_V2_0_16895` | `SWTG024AS_V2_0` | Build only |

The agent keeps its data at `0x180000` in the flash memory. Thus the switch must have a flash memory of
2 MB or more. This was not examined for the boards with the state "Build only".

Boards with 4 copper ports and 2 SFP+ ports name no model. No port shape of the agent fits them.

The port masks, the stored record and the transmit buffer become larger with the port count.
The five-port build does not change.

## PoE

`USWED37` reports ports 1 to 8 as PoE ports. The board must have a PoE driver (`poe/`).

- The agent reads the PoE state of each port from the driver for each inform message.
- The agent reports `poe_mode`, `poe_enable`, `poe_good`, `poe_class`, `poe_power`, `poe_voltage`
  and `poe_current`.
- The setting `switch.port.<P>.poe=shutdown` sets PoE to off on that port. UniFi Network
  10.6.109 sends this value for "Off". All other values set PoE to on.
- The agent sends a change to the PoE controller only when the setting changes.

Without a PoE driver, the ports report PoE as off and no power.

If a setting has no effect, run `unifi status`. The line "Unhandled keys" shows the port settings
that the agent did not use.

## Use

The agent starts by itself after the startup configuration has run. Until a controller adopts the
switch, the agent informs the address in DHCP option 43 of its lease. This address is in
sub-option 1 and has four bytes. The agent requests it with the vendor class `ubnt`. If the lease
has no such address, the agent informs the gateway of the network. On UniFi gateways (UCG, UDM,
UXG), the gateway is the controller.

These are the commands for the console and for the startup configuration:

```
unifi                                  status (on the serial console and syslog)
unifi controller 192.168.1.10 [8080]   use this controller instead of the gateway; in the console,
                                       also move an adopted switch to this address
unifi controller auto                  back to DHCP option 43 or the gateway
unifi uplink 1                         always protect UniFi port 1 (default: the port the controller is reached through)
unifi off | on                         stop / resume informing; "unifi off" in the configuration keeps it off
unifi forget                           drop the adoption and reset the reported ports
unifi discovery on|off                 UDP discovery broadcasts (default off, see below)
unifi budget 120                       PoE shapes: watts reported as total_max_power (0 = not reported)
unifi locate on|off                    flash all LEDs, as the controller's Locate does
```

Adopt the device in the controller. The agent does not support `set-inform` over SSH.

The release configuration gets an address by DHCP. The static address that the configuration sets
before `ip dhcp` is the fallback. If the switch has no lease after 60 s, it uses the fallback
address. The switch then asks for a lease again every minute. The switch sends DHCP requests from
0.0.0.0.

When you hold the reset button for more than 10 seconds, the switch restores the default
configuration. This applies only where the board defines a reset button. The reset also clears the
UniFi adoption. It keeps the GCM nonce epoch.

## What works

- The controller adopts the switch under the default key. After that, the messages use AES-GCM
  with the key of the controller.
- The agent applies these port settings:
  - Port enable and disable (`switch.port.N.status`)
  - Native VLAN (PVID)
  - Tagged and excluded VLANs
  - Port names

  Any configuration error rejects the whole configuration. The agent applies no part of it.
- The agent stores the applied configuration and its cfgversion in flash. The agent applies the
  stored configuration at boot, as a UniFi device does. The controller does not re-provision a
  rebooted device.
- A forget or a remove from the controller resets the reported ports to VLAN 1 untagged.
- The agent applies a forced link (`switch.port.N.autoneg=disabled` with `.speed` 10, 100 or 1000
  and `.duplex`). The agent reports it back as `autoneg` false.
- `switch.jumboframes` sets the frame length limit of every reported port. The limit is 1536 or
  16383 bytes.
- The agent applies these spanning tree settings: `switch.stp.version` (rstp, stp, disabled),
  `switch.stp.priority` and `switch.port.N.stp.port_mode`. The controller sends these settings
  only because the inform carries `switch_caps.feature_caps` with the spanning tree bit. The file
  `uf_msg.h` lists the other bits.
- The agent applies these three settings. Each of the three needs its bit in `feature_caps`.
  - `switch.port.N.isolation` isolates a port. An isolated port reaches itself, the CPU and every
    port that is not isolated.
  - `switch.port.N.egress_rate_limit_kbps` sets the egress bandwidth limit.
  - `switch.port.N.stormctrl.*` with type `rate` sets limits in packets per second. The multicast
    limit goes to the known multicast meter and to the unknown multicast meter.

  The agent stores storm limits in 16 bits (refer to `uf_cfg.h`). The cause is that the record of
  the five-port shape was 512 bytes when the storm limits were added.
- `syslog.remote.*`, `ntpclient.1.server` (first server only) and `system.timezone` set the syslog
  client and the NTP client of the firmware. `system.timezone` is a POSIX TZ: the offset, and the
  EU or US daylight saving rule. Only a change of these settings reaches the clients. Thus the
  settings of the startup configuration itself stay until then.
- The agent obeys these controller commands: `reboot`, `set-locate`, `unset-locate` and
  `power-cycle`. The agent accepts all of them only from GCM-authenticated responses.
  - `set-locate` and `unset-locate`: the agent toggles all LED outputs twice a second and reports
    this as `locating`.
  - `power-cycle`: PoE is off for 3 s.

  A command arrives with the response to the next inform.
- The telemetry contains the link, the speed and the packet counters and error counters for each
  port. It also contains the multicast and broadcast packets in both directions (`rx_multicast`,
  `rx_broadcast`, `tx_multicast`, `tx_broadcast`), and the chip temperature. `overheating` is true
  from `UF_OVERHEAT_C` (100 °C). `rx_dropped` and `tx_dropped` are always 0. The cause is that it
  is not known which counter of the chip counts drops.
- `switch.port.N.stp.bpdu_guard` sets the BPDU guard of the port in the spanning tree of the
  firmware. `switch.port.N.stp.edge` (auto, enabled, disabled) sets the edge flags of the port.
  The controller sends them for every port because the inform claims `switch_caps.stp_caps` 3
  (BPDU guard and auto edge). A port that the guard switched off runs again when the guard is
  removed. The inform does not claim root guard, because the controller sent nothing for it.

  In the plan, these settings share the byte of the forced link. The cause is that the flash
  record of the five-port shape had no room for more at that time.
- Address of the switch: a static address uses `netconf.1.ip` with `netconf.1.netmask`,
  `route.1.gateway` and `resolv.nameserver.1.ip` and `.2.ip`. This is "Static IP" in the IP
  settings of the device. `netconf.1.ip=0.0.0.0` is DHCP. The address goes to uIP. The name
  servers go to the resolver of the firmware. The agent stops the DHCP client. The agent starts it
  again when the controller goes back to DHCP.

  The agent rejects these values (config error 13):
  - a netmask that is not ones followed by zeros
  - an address that is the network address or the broadcast address
  - a gateway on another network
- `switch.managementvlan` sets the management VLAN of the firmware (`vlan <n> mgmt`). The CPU port
  is a tagged member of every VLAN. Thus the VLAN has only two conditions: it must be a VLAN of
  the configuration, and it must be on the uplink. The switch asks for a DHCP lease again in the
  new VLAN. The controller sends the VLAN of the "network override" of the device, tagged on every
  port.
- The address and the management VLAN are both part of the plan:
  - They are on trial like the rest of the plan.
  - They are in the flash record of the agent.
  - The agent applies them at start-up, after the startup configuration. The agent does not
    change the startup configuration.

  DHCP and VLAN 1 in a plan mean that the controller sets nothing. Then the startup configuration
  decides. When the controller first sets its own values, the agent saves the values that the
  firmware had. These values are the address, the netmask, the gateway, the name servers, the
  static fallback of the DHCP client and the management VLAN. The agent puts them back when the
  plan returns to DHCP or VLAN 1. This includes a return that a rollback or `unifi forget` causes.
- The agent applies the address and the management VLAN last, after the read-back of the VLAN
  table. If the read-back fails, the address and the management VLAN are as before.
- A `unifi` line in the startup configuration does not start the agent before the last line of
  that file has run. Thus no later `ip` or `vlan` line undoes the stored plan.
- The flash record is 1024 bytes for every port shape. A five-port build still reads the
  512-byte record of earlier builds, with its plan. The other direction does not work. An earlier
  five-port build takes the larger record for data that is not its own. Such a build never writes
  to flash, thus the controller cannot adopt it.

  No command erases the two sectors. For a downgrade of a five-port switch, erase the two sectors
  with a programmer.
- Port mirroring: `switch.port.N.opmode=mirror` with `switch.port.N.mirror_port=M` makes port N the
  monitor port for everything that port M receives and sends. The agent supports one session. The
  inform claims this number with `switch_caps.max_mirror_sessions`. The agent reports the port
  with `op_mode` `mirror`.
- Trial of a new configuration: the agent stores a configuration that replaces an applied
  configuration in flash only after an inform got through with it. If no inform gets through in
  `UF_TRIAL_SECS` (150 s), the agent applies the earlier configuration again. The switch then
  reports the earlier cfgversion. Thus the controller sends the new configuration again.

  The agent refuses a configuration that went back in this way twice. The refusal stays until the
  configuration changes or the switch restarts (`unifi status`: config error 12). After a restart
  during the trial, the switch also has the earlier configuration. The first configuration after
  an adoption is on trial too. If that trial fails, the switch goes back to the state without a
  configuration from the controller.
- The agent logs a rejected configuration with its error, the line number and the start of the
  line.
- Clients: the agent puts the learned entries of the address table into the `mac_table` of their
  port, as `mac` and `vlan`. The controller calculates the uptime itself. A report carries at most
  `UF_MACS_MAX` (24) entries. The next report continues where the previous report stopped.

  Network 10.6.109 keeps a client for approximately 340 s after the last report that names it.
  Network 10.6.109 shows a port that is missing from a report as down. Thus only the clients
  rotate. The agent leaves out entries on the uplink port.
- With `USWED37` and a PoE driver, the agent reports the PoE state, class, voltage, current and
  power for each port.

## Firmware upgrades

The device reports `required_version` 99.0.0 (`UNIFI_REQUIRED_VERSION`). The controller offers only
firmware that is at least that new. Thus the controller does not push the firmware of the real
device.

The agent handles an upgrade request (`_type` `upgrade`, GCM-authenticated, adopted) by its `url`:

- `http://a.b.c.d[:port]/path`: the agent fetches it (`uf_upg.c`). The controller sends this for a
  custom upgrade (`cmd/devmgr` with `upgrade-external`), with `version` `unknown`. The inform
  cycle pauses for the download. The agent builds the request for the image in the shared buffer.
- In these cases, the agent installs nothing:
  - The `url` is anything else (https, a host name).
  - The download does not start like an image of this firmware.
  - The agent cannot get the download at all.

  When the request names a version, the agent stores that version in flash and reports it from
  then on. Thus the controller does not repeat the request. Forget and the factory reset return to
  the built-in `UNIFI_VERSION`.

The image goes to the staging area of the web update (0x80000, 512 KiB). The agent writes it one
flash page at a time from the network buffer. Thus no RAM holds the image. The boot code installs
a staged image that starts with `00 40` and has the image checksum (CRC-16, 0xb001 over the
512 KiB).

The agent checks more than the boot code, and it does so before the boot code can see the image.
The agent checks the two leading bytes and does not write them until the end. The agent writes
them only when all of these conditions are true:

- The server answered 200 with `Content-Length: 524288`.
- All 512 KiB arrived and their CRC-16 is 0xb001.
- The image contains the marker `0x7f "uf-image <model> <PCB name>\n"` of this build
  (`uf_upg_marker`). Every image with the agent carries its own marker, because the search
  compares against it. An image for another board, for another UniFi model or without the agent
  has a different marker or no marker.

A restart at any time before that write finds no image. After the agent writes the two bytes and
reads them back, it clears the stored version. Thus the new image reports its own version. Then
the switch restarts. `unifi: firmware download failed, reason N` in the log names the cause
(`UF_UE_*` in `uf_upg.h`).

This was tested with host tests, with the simulator and on the switch. `upgrade-external` from the test
controller made the host build of the agent download a real image from a local web server. The
staged copy was identical. On 1 Dec 2026, `upgrade-external` from the UniFi Network 10.6.109 controller
installed two images on the GT-AFGW-SWTG218ANS. The switch downloaded each image from a web server in
the same network, restarted after approximately 2 minutes, and stayed adopted.

## Safety

- The agent applies a configuration only from responses whose GCM tag verified.
- The uplink guard refuses a configuration that disables the uplink. It also refuses a
  configuration that removes the management VLAN from the uplink. If the management VLAN stays the
  same, the uplink must also carry it as before, tagged or untagged. The guard accepts a new
  management VLAN that is tagged or that is the own VLAN of the port.
- A configuration can pass the guard and still cut off the controller. The agent takes back such
  a configuration after 150 s. Refer to "Trial of a new configuration" in the section
  "What works".
- The agent handles these controller commands, and only from an authenticated response: restart,
  locate and the PoE power cycle of a port. The agent logs and ignores all other commands. The
  agent handles firmware upgrades as the section "Firmware upgrades" describes.
- The agent installs a firmware image only from an authenticated request. The image must also be
  complete, have the checksum of an image and be built for this board and model. The download
  itself is plain HTTP. The checksum finds damage, not a forged image. Thus you must trust the web
  server and the network between it and the switch, as for the web update.
- The adoption state uses two flash sectors (0x180000, 0x181000) with CRC and sequence numbers.
  The agent never erases a sector that holds data that is not the data of the agent.
- GCM nonces are a stored epoch plus a counter. The agent writes the epoch before the first GCM
  message of each boot.

## Limitations

- UDP discovery is off by default. With UDP discovery on, the controller tries SSH adoption, and
  SSH adoption fails.
- 10/100 links report full duplex unless the link is forced.
- The load is the share of 5 ms ticks in which the main loop was awake. The memory figure is the
  external RAM that the linker allocated. This figure does not change.
- The agent reports LLDP neighbours only when LLDP is on (`lldp on`). The agent reports one
  neighbour for each port, and a maximum of 8 neighbours.
- The agent reports PoE only with `USWED37` on a board with a PoE driver.
- Internal RAM is almost full. New code must keep its temporary values in XDATA, and must not
  use the 32-bit division helpers.
- GCM takes 1.6-1.9 s for each message on the 8051 (bit-serial GHASH). The management plane
  waits. Forwarding does not wait.
- The request and the response share one buffer. The buffer is as large as the largest inform and
  at least 8 KiB. The agent rejects responses that are larger than the buffer. The largest
  response seen was approximately 3 KiB. Each claimed capability bit adds lines for every port.
- The agent does not apply flow control, aggregation and IGMP snooping from the controller. The
  controller does not let you put a port in an aggregate, because the inform claims no
  `max_aggregate_sessions`. If the controller sends `opmode=aggregate` anyway, the agent accepts
  the configuration. The ports continue to switch on their own, and the log says so.
- The ten-port PoE shape uses 79 % of the external RAM (approximately 10.5 KiB free).
- `uf_cfg.c` is in BANK4 and `uf_upg.c` is in BANK3, because BANK5 has no room for them.
- A web update and a download from the controller at the same time write the same staging
  area. Then neither is installed, because the boot code checks the checksum of what it finds.

## Flash backup without a programmer

When you are logged in, `GET /flash.bin?NN` returns the 32 KiB block NN, address `NN * 0x8000`:

```
curl -c c -d pwd=1234 http://SWITCH/login
for i in $(seq 0 63); do curl -b c "http://SWITCH/flash.bin?$(printf %02x $i)"; done > flash.bin
```

A staged update image that fails its CRC is kept and not erased. Thus you can still read data that
an OEM install left in 0x80000-0xFFFFF.

## Tests

`make -C unifi/test` runs the host unit tests (ASan/UBSan). `unifi/test/hostrun.c` runs the agent on
a host against a real controller.
