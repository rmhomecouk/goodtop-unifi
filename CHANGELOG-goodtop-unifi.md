# goodtop-unifi: changes

This file lists the versions of the UniFi builds of this firmware. `CHANGELOG.md` is the change log of
RTLPlayground. RTLPlayground is the base firmware.

The rules are in "Versions" in [README.md](README.md). The versions up to 1.5.1 were given
afterwards, from the commits. The images built from those commits all report 1.0.0, with the
commit after it.

## 1.8.1 - 2026-12-04

- In the web interface, a port that supplies PoE power has a small lightning symbol in the accent
  colour. The symbol was a red dot. The `PoE ... W` label in the traffic table has the same colour.
  Red is the colour for errors, thus the red dot looked like a fault.

## 1.8.0 - 2026-12-03

- An adopted switch that lost its controller looks for it. After 4 status messages without an
  authenticated answer, the switch sends the discovery packets and tries these addresses: the
  address that tried SSH on the switch, DHCP option 43, the name `unifi`, the address of a
  `unifi controller` line and the default gateway. The switch stores an address only when the
  answer has the key of the adoption.
- `unifi status` has the line `Controller lost`.
- On the GT-AFGW-SWTG218ANS, the switch got an address without a controller. After 3 minutes, it
  started the search and connected to the controller again. In one test, it found the controller
  through the name `unifi`. In a test image without that step, the controller tried SSH on the
  switch, and the switch connected to that address. With the released image, this took 10 seconds
  from the start of the search. DHCP option 43 and the gateway were not used in the tests.
- The memory figures in the README are measured again. Code bank 5, with most of the agent, has
  0.5 KB free.

## 1.7.1 - 2026-12-03

- `unifi controller <address>` in the console now also moves an adopted switch to that address. The
  switch keeps its adoption and stores the address. Before, an adopted switch stayed disconnected
  when the controller got a new address. A line in the startup configuration operates as before.
- This version was run on the GT-AFGW-SWTG218ANS, installed with the web interface. These functions
  were correct on the switch: the start with the changes from RTLPlayground, PoE, the move to the
  new address of the controller, the data of the SFP+ module in the controller, and the refusal of
  a setting that disables the protected port.
- The return to the earlier configuration was tested on the switch for the first time. UniFi
  disabled the port of the controller. After 150 seconds, the switch enabled the port again. The
  controller sent the setting again, and the switch went back again. Then the switch refused that
  configuration (config error 12).

## 1.7.0 - 2026-12-03

- The agent reports the module in the SFP+ port to UniFi: vendor, part number, serial number and
  the standard, for example `1000BASE-SX`. UniFi shows them on the "SFP" tab of its Ports page.
  UniFi shows this tab only when an SFP+ port has a link.
- This was tested with the simulated switch and the test controller. On the GT-AFGW-SWTG218ANS, the
  firmware 1.6.0 read a D-Link DEM-311GT correctly. The agent of 1.7.0 was not run on the switch.
- The buffer for the status message is 256 bytes larger.
- The firmware contains RTLPlayground up to `fbcd8ae`. RTLPlayground changed how a board gives its
  SFP ports and its external PHYs. The firmware with these changes was built for all boards that
  name a model. It was not run on a switch.

## 1.6.0 - 2026-12-01

- PoE controllers that want the second image of the stock firmware (RTL8238B) get that image. Before,
  the PoE ports of such a unit had no power. The build takes the two images from the file of the stock
  firmware. The second image is in the data area of the flash memory at `0x069000`.
- The last line of `poe show` gives the answer of the PoE controller, the image that it got and the
  state of the second image in the flash memory.
- On the GT-AFGW-SWTG218ANS (RTL8238C), the selection gives the image of 8028 bytes as before, and the
  firmware finds the second image in the flash memory. No RTL8238B was available to receive the second image.
- The firmware can be built for the keepLiNK KP-9000-9XHPML-X (2M-PCB51-ML-V1.1 and
  2M-PCB51-ML-V1.2) with PoE and as USWED37. These builds were not run on a switch.

## 1.5.1 - 2026-12-01 (`a745a7c`)

- A return to the earlier configuration puts back the address, the name servers and the
  management VLAN of the startup configuration.
- The switch applies the address and the management VLAN last. The switch does not apply them when
  the hardware check fails.
- The first configuration after an adoption is on trial like every other one.
- A `unifi` line in the startup configuration does not apply the stored configuration before
  the rest of that file has run.
- The switch answers a firmware update request for the controller's own firmware in name only,
  also when it cannot fetch the file.

## 1.5.0 - 2026-11-30 (`b840485`)

- Firmware update from UniFi: the switch downloads and installs a custom upgrade with an
  `http://<address>` URL. The image must be complete, have the correct checksum and be built for this
  board and UniFi model.

## 1.4.0 - 2026-11-30 (`0fa89ba`)

- Static address, gateway and name servers from UniFi.
- Management network (management VLAN) from UniFi.
- The flash record of the five-port boards is 1024 bytes. The switch still reads the 512-byte record of
  earlier versions. An earlier version cannot use the new record.

## 1.3.0 - 2026-11-30 (`89e08c0`)

- Spanning tree: BPDU guard and edge port for a port, from UniFi.

## 1.2.2 - 2026-11-30 (`8700b29`)

- The UniFi agent uses no internal RAM for its variables. The stack has 6 more bytes.

## 1.2.1 - 2026-11-30 (`0823be3`)

- The request and the response use one buffer. The firmware uses 8 KB less external RAM.

## 1.2.0 - 2026-11-30 (`6decf29`)

- The PoE commands and the PoE page show a note while a UniFi controller manages the switch.

## 1.1.0 - 2026-11-30 (`53fe27b`)

- Port mirroring from UniFi, one session.
- A new configuration is on trial. If the controller does not answer in 150 seconds, the
  switch goes back to the earlier configuration.
- Broadcast and multicast counters for each port, and the overheating flag.
- The log names the line of a rejected configuration.

## 1.0.0 - 2026-11-28 (`ea5153f`)

- UniFi builds identify themselves as goodtop-unifi, with this version.
