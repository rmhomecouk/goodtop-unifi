# UniFi agent: feature candidates

This document lists features that the UniFi agent did not have when the list was made. It gives
what is known about each feature. The section "Added since this list was made" lists the features
that the agent has now. No other feature here is implemented or scheduled. [unifi.md](unifi.md) describes what the
agent does today.

## How to read the tables

**Controller** says what UniFi Network 10.6.109 does for the feature:

- *Seen*: The keys are in configurations that were captured from the controller.
- *Needs a capability bit*: The controller sends the keys only when the inform claims the bit in
  `switch_caps.feature_caps`. Refer to `uf_msg.h`.
- *Not checked*: Nobody examined what the controller sends or shows.

**Firmware** says if RTLPlayground can do the feature now. If it can, a console command exists.
If it cannot, the function itself must be written first.

**Test** says where the feature can be tested:

- *Simulator*: The test uses the host build of the agent against the Docker test controller. This
  test shows what the controller sends and shows. It is safe and needs no hardware.
- *Free port*: The test is on the switch, on ports 3 to 7, with a computer connected. Ports 1, 2
  and 8 carry the access points and the uplink. These ports are not used for tests.
- *Risky*: An error makes the switch unreachable. Keep the SPI programmer and a flash backup
  ready.
- *Needs equipment*: The test needs something that is not on the bench today.

## Added since this list was made

These features were built on 30 Nov 2026. They pass the host tests. They were run in the simulator
against the test controller. On a GT-AFGW-SWTG218ANS, these items were checked: the counters, the
overheat flag, the PoE note and a mirror port set from UniFi. Mirrored traffic and the roll back
were not checked.

| Feature | What was built |
|---|---|
| Port mirroring | The agent applies `opmode=mirror` and `mirror_port` with the mirror function of the firmware. There is one session. The inform now claims `max_mirror_sessions` 1. Without that claim, the controller refuses to make a mirror port. |
| Roll back a configuration that cuts off the controller | A new configuration is on trial until an inform gets through. After 150 s without an inform, the agent applies the earlier configuration again. The new configuration goes to flash only when it is confirmed. |
| More port counters | The counters are `rx_multicast`, `rx_broadcast`, `tx_multicast` and `tx_broadcast`. They come from chip counters 3, 4, 6 and 7. The drop counters stay 0, because the chip counter for drops is not identified. |
| Overheat flag | `overheating` is true when the chip is at 100 °C or more. |
| Local PoE changes | The console commands and the PoE page show a note while a controller manages the switch. The controls are not locked. |
| Rejected configurations | The log names the line that was rejected. |
| BPDU guard and edge port | The agent applies `stp.bpdu_guard` and `stp.edge` of a port to the spanning tree of the firmware. The inform claims `stp_caps` 3. Only the host tests and the simulator tested this feature. |
| Static address, gateway and name servers | The agent applies `netconf.1.ip` and `.netmask`, `route.1.gateway` and `resolv.nameserver.1.ip` and `.2.ip`. `netconf.1.ip=0.0.0.0` is DHCP again. These settings are part of the plan. Thus they are on trial and in the flash record of the agent. Only the host tests and the simulator tested this feature. |
| Management VLAN | `switch.managementvlan` sets the management VLAN of the firmware. The uplink guard accepts the VLAN tagged or as the port's own VLAN. Only the host tests and the simulator tested this feature. |
| Firmware upgrade from UniFi | A custom upgrade is `upgrade-external` with an `http://<address>` URL. The agent downloads the upgrade into the staging area of the web update. The upgrade is installed at the restart. The image must be 512 KiB. It must have the image checksum and the marker of this board and model. The host tests tested this feature. The simulator tested it with a real image from a local web server. On 1 Dec 2026 it installed two images on the GT-AFGW-SWTG218ANS from the UniFi Network 10.6.109 controller. |

For link aggregation, the controller answers `TooManyAggregate` when a port is put in an aggregate.
The cause is that the inform claims no `max_aggregate_sessions`. Thus the setting cannot make the
switch stuck. If `opmode=aggregate` arrives anyway, the agent accepts it. The agent does not apply
it.

## Reasonable to add

The work is in the agent. The "Firmware" column tells if the firmware has the function.

| Feature | Controller | Firmware | Test | Notes |
|---|---|---|---|---|
| Flow control | Seen. The key is `switch.port.N.flowctrl`. It comes from the global switch settings. | No. The firmware reads if pause was negotiated. The firmware cannot set pause. The PHY always advertises pause. | | The feature needs new firmware work first. |
| Link aggregation | Seen. The keys are `switch.port.N.opmode=aggregate` and `switch.port.N.lag=<group>` on every member. The controller sends them when the inform claims `max_aggregate_sessions` and the LACP bit (`0x2000`). | `lag`, `laghash`, `lacp` | Simulator for the keys. Needs equipment for traffic. The equipment is a second device that does LACP on two ports. | UniFi shows an aggregate as one port. The port report must match. |
| SFP+ module data | The web interface code has these field names: `sfp_vendor`, `sfp_part`, `sfp_serial`, `sfp_rev`, `sfp_compliance`, `sfp_temperature`, `sfp_voltage`, `sfp_current`, `sfp_txpower`, `sfp_rxpower`. Done in 1.7.0 for `sfp_found`, `sfp_vendor`, `sfp_part`, `sfp_serial` and `sfp_compliance`. `sfp_temperature`, `sfp_voltage`, `sfp_current`, `sfp_txpower` and `sfp_rxpower` are built, and UniFi showed them from a DX-1009N with a 10GBASE-T module. The agent does not send `sfp_rev`. | `sfp` reads the module. The web interface of the firmware reads temperature, voltage, current and power when the module measures them. | Simulator for the display: done. For the measured values, the test needs a module that measures them. | UniFi shows the "SFP" tab of its Ports page only when an SFP+ port has a link. |
| Drop counters | The agent sends `rx_dropped` and `tx_dropped` as 0. | The chip counter is not identified. In the counter layout of other Realtek switch chips, counter 8 is the discards on the way out. In that layout, counter 9 is the discards on the way in. On the switch, counter 8 was 20 on the uplink port and 0 on an access point port. This is not confirmed. | Free port, with traffic that the switch must drop. | |

## Checked on 30 Nov 2026

These features were open questions. Each question was checked in the simulator against the test
controller (Network 10.6.109). The firmware code was read. Nothing was tested on the switch.

| Feature | Controller: result | Firmware: result | Verdict |
|---|---|---|---|
| Cable test | Not available. No command reaches the device. The API answers "ok" to `cable-test`. The API also answers "ok" to command names that do not exist. Thus that answer shows nothing. The web interface code has no cable test. | `port <n> cabletest` exists. The result has four pairs, with state and fault distance. The link drops for 1 to 6 s. The results are printed as text only. | Not possible from UniFi for this model. The cable test can be added to the switch's own web page. |
| IGMP snooping | Not sent. The controller sends no configuration after any of the settings in "Checked again on 1 Dec 2026". In these checks, the inform claimed the IGMP bits (`0x100`, `0x4000000`). The first check was as `USWED37` and as a US-8-150W. It only switched `igmp_snooping` of a VLAN-only network. | The firmware has a global on and off only. It has no setting per VLAN. The code uses VLAN 1. It has no querier. | Not possible from UniFi as far as the test controller shows. It stays a console setting. It was not checked on a controller with a gateway. |
| Loop detection and keepalive | With capability bit `0x100000`, the controller sends `switch.port.N.keepalive=enabled` or `disabled`. | The firmware has no loop detection and no keepalive frames. Only the RLDP register names exist. | Not now. The function must be written first. Spanning tree, with BPDU guard in the console, covers the same fault. |
| Port security | With capability bit `0x200`, the controller sends `switch.port.N.port-security=enabled` and `switch.port.N.port-security.mac.M=<address>`. | A learn limit per port exists as a register. It is set to unlimited. No command sets it. The code does not document the actions other than "flood". Static entries cannot be added for user ports. | Not now. The feature needs register work on the chip first. |
| LLDP-MED | With capability bit `0x10`, the controller sends `switch.port.N.lldpmed.opmode` and `.topology_notify`. For a voice network on the port, the controller sent nothing. | The firmware sends no MED TLVs. The frame has room: approximately 19 more bytes per port for capabilities and network policy. | Low value. Without a voice VLAN from the controller, only the capability TLV would be new. |
| Events and alerts | Not resolved. The controller has switch events (PoE overload, PoE power denied, loop detected, spanning tree blocking, overheat). The controller stores a reported `"overheating":true` on the device. That report gave no log entry within a minute. The controller code also has these state fields: `is_stp_blocked`, `network_loop_detected`, `rogue_dhcps`. | Agent only | Partly possible. The agent now reports `overheating` from the chip temperature. The trigger of the log entries is still an open question. |
| Local PoE changes shown in UniFi | No. The controller shows its own setting as the PoE mode. The report from the device does not change this. Only the delivered power and the powered state come from the device. | Agent only | A local "off" shows in UniFi as "PoE on, nothing powered". The clean fix applies while the switch is adopted. It makes the PoE switches in the console and on the web page read-only. |

This document first reported port mirroring and link aggregation as "nothing is pushed". That
report was wrong. The agent of that day rejected a configuration that it could not apply. The
simulator saved only accepted configurations. When the simulator saves every received
configuration, the two features show their keys.

A simulated US-8-150W is not `MCU_BASED`. It gets the same keys. In these runs, the simulator
claimed `max_mirror_sessions` and `max_aggregate_sessions`. The firmware did not claim them.
Without them, the controller refuses the two settings.

## Checked again on 1 Dec 2026

Root guard, the cable test and IGMP snooping were checked again, with more settings.
The check used the test controller: Network 10.6.109 in Docker, without a gateway.
A simulated `USWED37` recorded each configuration that the controller sent.
No check was made on a UniFi OS server.

| Feature | Test | Result | Confidence |
|---|---|---|---|
| Root guard | The port settings of one port got `stp_root_guard` and `stp_loopback_detection`. The simulated switch claimed `stp_caps` 15. | The controller does not keep the two fields. It sends no configuration. The web interface code has the two names in one list of default values only. It has no control for them. | High |
| Cable test | `cmd/devmgr` got `cable-test` and two command names that do not exist. | The controller answers "ok" to all three. No command came to the device. | High |
| IGMP snooping | The default network is not VLAN-only. On it: `igmp_snooping` on and off, `igmp_fastleave`, and a `querier_address` for this switch in `igmp_querier_switches`. In the global switch settings: `forward_unknown_mcast_router_ports` and `flood_known_protocols` on and off. | The controller keeps the values. It sends no configuration for them. The configuration has no line with `igmp`, `mcast` or `querier`. | Medium |

These items are open for IGMP snooping:

- The cause is not known. Possibly the controller needs data in the reports that the simulated
  switch does not send. Possibly the controller's data about the model says that the model has no
  IGMP snooping.
- The test controller has no gateway. A controller with a gateway can give a different result.

A check on a UniFi OS server needs the full configuration that the server sends.
The switch writes to its log only the port settings that it does not know.
There are two methods to get the full configuration:

- Adopt a simulated switch on that server.
- Add a console command that shows the last configuration that the switch received.

## Where the answers come from

Ubiquiti does not document the device protocol. These sources were used or examined:

- **The controller's web interface code** (`webapps/ROOT/app-unifi/react/js/swai.*.js` in the
  controller). The code is minified, but it keeps the field names and the constant names. It gave
  the counter field names and the SFP field names in the earlier sections. It also gave the full
  table of `switch_caps.feature_caps` bits:

  | Bit | Name | Bit | Name |
  |---|---|---|---|
  | `0x1` | L3 routing | `0x200` | Port security |
  | `0x2` | 802.1X | `0x2000` | LACP |
  | `0x4` | Port isolation | `0x10000` | Port FEC |
  | `0x8` | Storm control | `0x100000` | Keepalive loop protection |
  | `0x10` | LLDP-MED | `0x400000` | Etherlighting |
  | `0x20` | Egress rate limit | `0x800000` | ProAV QoS |
  | `0x40` | Spanning tree | `0x1000000` | MC-LAG |
  | `0x80` | DHCP snooping | `0x4000000` | Advanced IGMP snooping |
  | `0x100` | IGMP snooping | `0x8000000` | Stacking |

  It also names the `switch_caps.stp_caps` bits: `1` BPDU guard, `2` auto edge, `4` root guard,
  `8` uplink. BPDU guard and auto edge are built and claimed. Root guard is in the console of
  the firmware. The controller has no setting for root guard. Refer to
  "Checked again on 1 Dec 2026".
- **The controller's device database** (`data/uidb.json`). The entry for `USWED37` has the device
  capabilities `SWITCH`, `MCU_BASED` and `HAS_CLIENTS`. Thirteen models are `MCU_BASED`. The Flex
  Mini and all three Flex 2.5G models are among them.
- **A simulated switch of another model.** The simulator was also built as a US-8-150W
  (`USC8P150`). The test controller adopted it. Mirroring and aggregation give the same keys as
  for `USWED37`. Thus `MCU_BASED` does not limit them. On the two models, the controller sends
  nothing for the IGMP snooping setting of a network. It also sends nothing for a voice network
  on a port. The reason is not known.
- **The web interface code has no cable test** for any switch in this version. It also has no
  control for root guard.
- **Public write-ups** describe the transport and the adoption. They do not describe the switch
  configuration. The write-ups are
  [jk-5/unifi-inform-protocol](https://github.com/jk-5/unifi-inform-protocol),
  [fxkr/unifi-protocol-reverse-engineering](https://github.com/fxkr/unifi-protocol-reverse-engineering),
  the [unofficial UniFi guide](https://jrjparks.github.io/unofficial-unifi-guide/protocols/inform.html)
  and [jda/nanofi](https://github.com/jda/nanofi). Other than HoraFlex, no public project that
  emulates a UniFi switch was found.

## Not reasonable now

The firmware does not have the function, or the hardware does not have it.

| Feature | Controller | Why not |
|---|---|---|
| Second time server, syslog level | `ntpclient.2.server`, `syslog.level` | The firmware has one time server and no log levels. Thus there is nothing to set. |
| 802.1X | Capability bit `0x2`, `switch.dot1x.status` | The feature needs a RADIUS client and an authenticator. The firmware has no support for it. The internal RAM is full. |
| DHCP snooping and DHCP guard | Capability bit `0x80`, `switch.dhcp_snoop.status`, `switch.dhcp_guard.N.*` | The feature needs packet filters that the firmware does not set up. |
| QoS | Capability bit `0x800000`, `switch.qos.status` | The firmware has no QoS function. |
| Device login from the site settings | `users.N.name`, `users.N.password` | The password arrives as a SHA-512 crypt hash. The switch has no SSH. The web password stays separate. |
| Etherlight, PTP, stacking, routing | `switch.etherlight.*`, `switch.ptp.*`, `switch.stacking.*`, `switch.routing_enabled` | The hardware has none of these. |
| Fixed 2.5 Gbit/s link | No setting | UniFi does not offer it for this model. |

## Tests still to do for existing features

These functions exist. They are not fully tested on hardware.

| Function | State | Test |
|---|---|---|
| Return to the earlier configuration | Tested on the switch in 1.7.1 | Done. `unifi uplink 3` moved the protection from the port of the controller. Then UniFi disabled that port. |
| Static address, gateway and name servers | Tested on the switch with its current address | A static address in a different network is the same test as the return to the earlier configuration. |
| Management VLAN | Simulator only | Needs a second VLAN in which the switch can connect to the controller. |
| The second PoE image, for an RTL8238B | Tested on 4 Dec 2026, with 1.8.0 on a keepLiNK KP-9000-9XHPML-X: `0xe8=0x01, image 21164 bytes loaded`. Before that: build only. | Needs a switch with an RTL8238B, for example a keepLiNK KP-9000-9XHPML-X with the PoE board StandardPOE8-V1.0. The last line of `poe show` must give `image 21164 bytes loaded`. |
| The builds for the keepLiNK KP-9000-9XHPML-X | The V1.1 board: tested on 4 Dec 2026 (adoption, PoE, power cycle of port 5, topology). The V1.2 board: build only. Still to do: PoE ports 1 to 4. | Needs that switch. Examine the adoption, the sequence of the ports and the PoE commands for each port. |
| BPDU guard and edge port | The setting is applied: the flags `STP_PF_ADMEDGE` and `STP_PF_BPDUGUARD` were correct on the switch. | Free port. A second switch that sends spanning tree messages shows the guard. |
| Restart from UniFi | Tested on the switch | Done. The access points on the PoE ports lose power for the restart. |
| Controller address from DHCP option 43 | Tested on the switch: the gateway of the network gave the option (`dhcpd_unifi_controller` of the network), and the adopted switch found its controller with it. | The adoption of a new switch through the option. This needs a switch that is not adopted. |
| Spanning tree: STP, off, priority | Simulator only | Free ports. Do not change the spanning tree mode of the live network without warning. The switch is the root bridge there. |
| Spanning tree off for one port | The setting is applied: the flag `STP_PF_ENABLED` was cleared on the switch. While spanning tree is off for a port, the controller does not send the edge and BPDU guard settings of that port, and the switch keeps the last values. | A second switch. |
| Port isolation, egress rate limit, storm control | Tested on the switch with traffic. Storm control: broadcast only. | Storm control for multicast and unknown unicast. |
| Fixed speed and duplex | Tested on the switch with a computer, 100 Mbit/s full duplex. | 10 Mbit/s and half duplex. |
| SFP+ port | The switch finds a module and reads its data. No link was made. | Needs equipment. The equipment is a second module and a fibre. |
| Module data in UniFi | Tested on the switch in 1.7.1. The "SFP" tab was seen with the simulated switch only. | A link on the SFP+ port shows the tab. |

## Work that makes other boards possible

- Done. A board names its UniFi model with `MACHINE_UNIFI_MODEL` in its PCB source.
  `make UNIFI=1` uses that name. The models and their port shapes are in `unifi/models.mk`.
- Free internal RAM. The internal RAM is full when the agent is enabled. Each new feature must
  use `__xdata`.
