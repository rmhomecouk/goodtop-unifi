# goodtop-unifi

<p align="center">
  <img src="doc/images/goodtop/gt-afgw-swtg218ans.png" alt="GoodTop GT-AFGW-SWTG218ANS" width="480"><br>
  <sub>GoodTop GT-AFGW-SWTG218ANS (image: GoodTop)</sub>
</p>

This firmware makes a GoodTop GT-AFGW-SWTG218ANS switch operate as a UniFi switch.
A UniFi Network controller can adopt the switch and control its ports, VLANs and PoE.

The controller shows the switch as a **USW-Flex-2.5G-8-PoE** (Switch Flex 2.5G 8 PoE).

This project is a fork of [RTLPlayground](https://github.com/RTLPlayground/firmware).
RTLPlayground is the base firmware.
The UniFi agent comes from [HoraFlex](https://github.com/msaifuddin/HoraFlex).
HoraFlex does the same task for the Horaco HC-SWTGW215AS switch.
The HoraFlex instructions are in [HoraFlex.md](HoraFlex.md).

> This project has no relation to Ubiquiti or GoodTop. UniFi is a trademark of Ubiquiti Inc.
> The UniFi device protocol has no public documentation.
> This firmware follows the behaviour of the controller as seen in tests.

> **WARNING:** Make a backup of the flash memory before you install this firmware.
> A firmware replacement can make the switch unserviceable.
> You cannot go back to the stock firmware without this backup.

## Status

The tests used one GT-AFGW-SWTG218ANS with stock firmware V200.1.10.
The controller was a self-hosted UniFi Network 10.6.109.

Each function has one of these states:

| State | Meaning |
|---|---|
| 🟢 Tested | The function was used on the switch, and the result was correct. |
| 🟡 Setting tested | The setting came to the switch. The effect on the data was not measured. |
| 🔵 Simulator only | The function operates with a simulated switch and the test controller. It was not used on the switch. |
| ⚪ No equipment | The test needs equipment that was not available. |
| 🔴 Not available | The firmware does not have the function. The note gives the cause. |

A function that is not available has one of these causes:

| Cause | Meaning |
|---|---|
| UniFi does not support it. | The controller has no setting for this model, or it sends nothing to the switch. Work on the firmware cannot change this. |
| The firmware function is missing. | The function must be written in the firmware first. |
| There is no equipment for the test. | The firmware has the function. The work in the agent can start when the equipment is available. |
| Other | The note gives the cause. |

[The list of feature candidates](doc/unifi-feature-candidates.md) gives the details.

### Installation and management

| Function | State | Note |
|---|---|---|
| Installation from the stock firmware | 🟢 Tested |  |
| Adoption, and the switch stays online | 🟢 Tested |  |
| Automatic detection of the uplink port | 🟢 Tested |  |
| Remote syslog server from UniFi | 🟢 Tested |  |
| Time server and time zone from UniFi | 🟢 Tested |  |
| Return to the earlier configuration when a new one cuts off the controller | 🟢 Tested | UniFi disabled the port of the controller. After 150 seconds the switch went back. The second time it also went back, and then it refused that configuration. |
| Refusal of a setting that disables the protected port | 🟢 Tested |  |
| A new address of the controller for an adopted switch (`unifi controller`) | 🟢 Tested |  |
| The adopted switch finds a controller that has a new address | 🟢 Tested | Three sources were each used in a test: the address that tried SSH, the name `unifi` and DHCP option 43. The gateway was not used. |
| Static address, gateway and name servers from UniFi | 🟢 Tested | The static address was the address that the switch had. Then DHCP again. |
| Management network (management VLAN) from UniFi | 🔵 Simulator only |  |
| Firmware update from UniFi (custom upgrade with a URL) | 🟢 Tested |  |
| Controller address from DHCP option 43 | 🟢 Tested | A UniFi gateway gave the option. The adopted switch used it to find its controller. The adoption of a new switch through the option was tested with the simulated switch only. |
| Device login from the site settings of UniFi | 🔴 Not available | The firmware function is missing. The web password of the switch is a different password. |

### Ports and VLANs

| Function | State | Note |
|---|---|---|
| Port names from the controller | 🟢 Tested |  |
| Port enable and disable from the controller | 🟢 Tested |  |
| VLANs from the controller | 🟢 Tested |  |
| Jumbo frames from the global switch settings | 🟢 Tested |  |
| Fixed speed and duplex for a port (10, 100 or 1000 Mbit/s) | 🟢 Tested | 100 Mbit/s full duplex with a computer: the link had 100 Mbit/s, the data rate was 82 Mbit/s, no packet was lost. 10 Mbit/s was not tested. |
| Port mirroring | 🟡 Setting tested | No traffic was measured. |
| Port isolation | 🟢 Tested | Two isolated ports: no traffic between them. Traffic to the other ports continued. |
| Egress rate limit for a port | 🟢 Tested | With a limit of 4000 kbit/s, the data rate went from 230 Mbit/s to 3.8 Mbit/s. |
| Storm control for a port | 🟢 Tested | Broadcast only. With a limit of 100 packets each second, the switch sent on 520 of 8000 broadcast packets in 4 seconds. Without the limit, it sent on all. |
| SFP+ port with a module | ⚪ No equipment | The switch finds a module and reads its data. A link needs a second module and a fibre. |
| Flow control | 🔴 Not available | The firmware function is missing. |
| Link aggregation | 🔴 Not available | There is no equipment for the test. The switch accepts the setting. The ports stay separate. |
| Port security | 🔴 Not available | The firmware function is missing. |
| IGMP snooping from UniFi | 🔴 Not available | UniFi does not support it. `igmp on` in the console of the switch operates. |
| 802.1X, DHCP guarding, QoS | 🔴 Not available | The firmware function is missing. |

### Spanning tree

| Function | State | Note |
|---|---|---|
| RSTP on | 🟢 Tested |  |
| Spanning tree off for one port | 🟡 Setting tested | The port flag in the switch was correct. No second switch was connected. |
| STP, spanning tree off, and priority for the switch | 🔵 Simulator only | The switch is the root bridge of the network. Thus this was not changed on the network. |
| BPDU guard and edge port for a port | 🟡 Setting tested | The port flags in the switch were correct. No second switch was connected. |
| Root guard | 🔴 Not available | UniFi does not support it. The console of the switch has root guard. |
| Loop detection | 🔴 Not available | The firmware function is missing. |

### PoE

| Function | State | Note |
|---|---|---|
| PoE power on ports 1 to 8 | 🟢 Tested |  |
| PoE on and off from UniFi | 🟢 Tested |  |
| PoE power cycle of a port from UniFi | 🟢 Tested |  |
| PoE status, voltage, current and power in UniFi | 🟢 Tested |  |
| PoE power and budget in the UniFi statistics | 🟢 Tested |  |
| PoE page in the web interface of the switch | 🟢 Tested |  |
| Selection of the image that the PoE controller wants | 🟢 Tested | The switch has an RTL8238C. It gets the image of 8028 bytes. |
| The second image, for an RTL8238B | 🟢 Tested | Tested on a keepLiNK KP-9000-9XHPML-X with version 1.8.0. The PoE controller accepted the image of 21164 bytes and supplied power. |
| A PoE change in the console or on the PoE page shows in UniFi | 🔴 Not available | UniFi does not support it. UniFi shows its own setting. |

### Data that UniFi shows

| Function | State | Note |
|---|---|---|
| Link state, speed and packet counters for each port | 🟢 Tested |  |
| Byte counters for each port (traffic in UniFi) | 🟢 Tested |  |
| Broadcast and multicast counters for each port | 🟢 Tested |  |
| Client lists for each port | 🟢 Tested |  |
| LLDP neighbours and topology in UniFi | 🟢 Tested | Needs `lldp on`. |
| Processor load and memory use | 🟢 Tested |  |
| Temperature | 🟢 Tested |  |
| Overheating flag (chip at 100 °C or more) | 🟢 Tested | The flag arrives. It was not tested at 100 °C. |
| Counters for dropped packets | 🔴 Not available | The chip counter is not identified. UniFi shows 0. |
| Data of the SFP+ module: vendor, part number, serial number, standard | 🟢 Tested | The data of a D-Link DEM-311GT came to the controller. UniFi shows the data on the "SFP" tab of its Ports page. UniFi shows this tab only when an SFP+ port has a link. The tab was seen with the simulated switch only. |
| Temperature and optical power of the SFP+ module | 🔴 Not available | The agent does not send them. The module for the test does not measure them. |
| Events and alerts in the UniFi log | 🔴 Not available | The cause of a log entry in UniFi is not known. |

### Commands from UniFi

| Function | State | Note |
|---|---|---|
| Locate (the LEDs flash) | 🟢 Tested |  |
| Restart | 🟢 Tested | The switch was back after 100 seconds, adopted, with the same configuration and the stored address of the controller. The PoE ports have no power during the restart. |
| Cable test | 🔴 Not available | UniFi does not support it. `port <n> cabletest` in the console of the switch operates. |

## The hardware

| Item | Data |
|---|---|
| Model | GoodTop GT-AFGW-SWTG218ANS |
| PCB | PCB-AFGW-SWTG218ANS V2.0.2 (silkscreen `_23308`) |
| Switch chip | Realtek RTL8373 |
| Ports | 8 x 2.5GbE RJ45 with PoE, 1 x 10G SFP+ |
| PoE controller | Realtek RTL8238C (U10) |
| Flash memory | Winbond W25Q16JV, 2 MB, SOIC-8 (U4) |
| Power supply | Internal, 53.5 V, 150 W |
| Serial port | 4-pin header: 3.3 V, GND, RXD, TXD |

Other brands sell switches with the same PCB. One example is the RealHD PSW8-25MG.
Some switches with almost the same model name have a different PCB.
Examine the PCB marking before you install this firmware.

## What UniFi shows

<p align="center">
  <img src="doc/images/goodtop/unifi-topology.png" alt="The switch in the UniFi topology, with its clients, PoE power and temperature" width="900"><br>
  <em>The adopted switch in UniFi Network. The names and addresses in the picture are replaced.</em>
</p>

The UniFi model has 10 ports. This switch has 9 ports.

| UniFi port | Switch port |
|---|---|
| 1 to 8 | RJ45 ports 1 to 8 |
| 9 | No hardware. This port always shows as disconnected. |
| 10 | SFP+ port |

The switch accepts settings for port 9. These settings have no effect.

UniFi shows the clients of each port. One report to the controller contains a maximum of 24 clients. The next
report continues with the next clients. Thus a new client can take some reports to show. The controller removes
a client approximately 5 minutes after the switch last reported it. The switch does not report the clients behind the uplink port.

The SFP+ port has no copper PHY. The "disable port" setting has no effect on the SFP+ port.

## Settings from UniFi

The switch applies these settings from the controller:

| UniFi setting | Effect on the switch |
|---|---|
| Port: link speed | The speed is 10, 100 or 1000 Mbit/s with full or half duplex. "Autonegotiate" permits all speeds. UniFi does not permit a fixed 2.5 Gbit/s. |
| Port: spanning tree off | The port does not take part in the spanning tree. |
| Port: BPDU guard | The switch disables the port when a spanning tree message arrives on it. |
| Port: edge port | With "Enabled", the port sends data immediately. With "Auto", the port sends data after 3 seconds without a spanning tree message. |
| Port: operation "Mirroring" | The port gets a copy of all data that the source port receives and sends. The switch can mirror one port. |
| Port: isolation | Isolated ports cannot send to other isolated ports. They can send to all other ports. |
| Port: egress rate limit | The switch limits the data that it sends out of the port. The steps are 16 kbit/s. |
| Port: storm control | The setting is a limit in packets per second for broadcast, multicast and unknown unicast. The largest limit is 1048575. The switch rounds limits above 32767 down to a multiple of 64. The switch does not support the percentage type. |
| Global switch settings: jumbo frames | When jumbo frames are off, the largest frame is 1536 bytes. When jumbo frames are on, the largest frame is 16383 bytes. |
| Global switch settings: spanning tree | The setting is RSTP, STP or off. UniFi sets the priority of the switch for each device. |
| Device: IP settings | With "Static IP", the switch uses the address, the netmask, the gateway and the two name servers from UniFi. The switch also stops DHCP. With "DHCP", the switch asks for an address again. |
| Device: network override (management network) | The switch moves its own address to the VLAN of this network. The uplink port must carry that VLAN. With DHCP, the switch asks for an address in the new VLAN. |
| Remote syslog server | The switch sends its log to this address and port. |
| Time server (NTP) | The switch uses the first server. The switch also uses the time zone of the site. |

UniFi has spanning tree (RSTP) on by default. Thus an adopted switch operates with RSTP.

The switch uses the UniFi value only when the controller changes it. A syslog or time server from the startup
configuration stays in use until the controller sets a different one. The same applies to a static address and
a management VLAN from the startup configuration.

A static address or a management network can cut the switch off from the controller. If the controller does
not answer in 150 seconds, the switch goes back to the address and the VLAN that it had. The startup
configuration does not change. The switch stores the settings from UniFi with the adoption data.

The switch rejects a static address that cannot operate. Such an address has a gateway that is not in the
network of the address, or a netmask that is not valid. UniFi then shows the switch as "Provisioning".
The log of the switch names the cause.

These buttons in UniFi operate: **Restart**, **Locate** and **Power cycle** (for a PoE port that supplies power).
**Locate** makes all LEDs flash. `unifi locate on` and `unifi locate off` in the console do the same.

The switch gets a command from the controller when it sends its next report. Thus a button can take up to
30 seconds to have an effect.

Other UniFi settings have no effect. The section [Status](#status) lists them as "Not available".

## Firmware update from UniFi

UniFi can install a new version of this firmware. The switch downloads the image from a web server of yours.

1. Build the firmware for the switch. The image is the file `rtlplayground-<version>-<machine>.bin`.
   It has 512 KB.
2. Put the image on a web server that the switch can reach. The address must start with `http://` and
   contain the IP address of the server, for example `http://10.0.1.5:8000/firmware.bin`. The switch does not
   support HTTPS and host names. For a test, `python3 -m http.server 8000` in the directory of the
   image is sufficient.
3. In UniFi, open the settings of the switch. Find the custom upgrade. In Network 10.6.109 it is
   in the **Manage** section. Enter the address. Start the upgrade.
4. The switch downloads the image. This takes approximately one minute. Then the switch starts again and
   installs the image. The restart interrupts the network for approximately 30 seconds. PoE devices
   lose power during that time.

The switch installs an image only if all of these are correct:

- The image has 512 KB and a correct checksum.
- The image was built with the UniFi agent, for this board and for the same UniFi model.

If one item is not correct, the switch keeps its firmware and continues to operate. The log of the switch
gives the cause as a number:

| Number | Cause |
|---|---|
| 2 | The file is not an image of this firmware. |
| 3 | The flash memory is too small, or a write operation failed. |
| 4 | The connection stopped before the image was complete. |
| 5 | The checksum is not correct. |
| 6 | The image is for a different board or a different UniFi model. |
| 7 | The web server did not send the file. |
| 8 | There is no connection to the web server. |

The saved startup configuration and the adoption stay. After the update the switch reports the version
of the new image.

UniFi cannot install an image without the UniFi agent. Use the web interface of the switch
for that.

## PoE

The PoE controller has no firmware of its own.
The stock firmware sends a firmware image to the PoE controller at each start.
This firmware does the same. Without the image, the PoE ports supply no power.

The image is the property of the manufacturer. This repository does not contain the image.
The build takes the image from a file of the stock firmware. You can use one of these files:

- An update file for this switch from the vendor. This is the easy method.
- Your backup of the flash memory.

The version of the stock firmware and the name of the vendor are not important.
The files of the stock firmware contain two images, one for each PoE controller of this family.
The two images are the same in all the files that were examined.
Only the images must be correct:

| PoE controller | Size of the image | SHA-256 of the image |
|---|---|---|
| RTL8238C | 8028 bytes | `401d91bd543feb573ef9ecb99644c456c6f382cecbfcc346ffe89ea4f0d5676b` |
| RTL8238B | 21164 bytes | `95d687e2a03d2d916a72319385eea67f030022df9b374059b12e7042b58cc5c1` |

The build puts the two images into the firmware. At each start, the PoE controller tells the firmware
which image it wants. The stock firmware makes the selection in the same way.
The GT-AFGW-SWTG218ANS has an RTL8238C. Some other switches have an RTL8238C or an RTL8238B in units
of the same model. Refer to "Other switches with PoE".

The build finds the images in the file. It examines the checksum in each image and shows the SHA-256.
If the file does not have the two images, the build stops.
If a SHA-256 is different, the build shows a warning. Then that image was not tested with this firmware.

The image for the RTL8238C is in a code bank. The image for the RTL8238B is too large for a code bank.
It is in the data area of the flash memory, at `0x069000`. The firmware examines its checksum before
it sends the image to the PoE controller.

### Update files from the vendors

Goodtop and Horaco sell this switch. Horaco uses the name ZX-AFGW-SWTG218ANS.
These pages have the update files:

- [Firmware and manuals for Horaco products](https://www.horaconetworks.com/pages/firmware-and-manuals-for-horaco-products)
- [Firmware and manual for GoodTop products](https://www.goodtop-tech.com/pages/firmware-and-manual-for-goodtop-products)

On 1 December 2026, this link gave the Horaco file for V200.1.30:
<https://img.staticdj.com/cc75c23a4e47582350088f1be857604f.zip>.
The archive contains `24368_HRRF_V200.1.30_ZX-AFGW-SWTG218ANS_0302.bin`.

Use an update file only for the build. Do not install it on a switch that has this firmware.

After a start, PoE is on for all eight ports.

The switch reports a total PoE power to the controller. This value is only for the display in UniFi.
The PoE controller of the switch sets the real limit.
The controller can set PoE to off for each port.

### Other switches with PoE

The firmware can be built for the keepLiNK KP-9000-9XHPML-X, with the board 2M-PCB51-ML-V1.1 or
2M-PCB51-ML-V1.2. This switch has 8 PoE ports and 1 SFP+ port, as the GT-AFGW-SWTG218ANS.
Version 1.8.0 was run on a switch with the board 2M-PCB51-ML-V1.1 and an RTL8238B.
The adoption, the PoE power, the PoE power cycle from UniFi and the UniFi topology operated.
The PoE data was on the correct ports for ports 5 to 8. Ports 1 to 4 were not examined.
The build for the board 2M-PCB51-ML-V1.2 was not run on a switch.

| Board | `MACHINE` |
|---|---|
| 2M-PCB51-ML-V1.1 | `KEEPLINK_KP_9000_9XHPML_X_V1_1` |
| 2M-PCB51-ML-V1.2 | `KEEPLINK_KP_9000_9XHPML_X` |

The startup configuration for the build is `unifi/release/kp-9000-9xhpml-x.txt`.
Use an update file for this switch from keepLiNK as the file of the stock firmware.
`KP-9000-9XHPML-X-AC_V100.9.5.bin` has the two images of the table above.

The switch has a small PoE board. There are two types of this board:

| PoE board | PoE controller | Image that the controller wants |
|---|---|---|
| StandardPOE8-SKY-V1.3 | RTL8238C | 8028 bytes |
| StandardPOE8-V1.0 | RTL8238B | 21164 bytes |

The last line of the command `poe show` gives the selection, for example
`Chip: type 0x3a, 0xe8=0x01, image 21164 bytes loaded, second image in flash ok`.
The value of `0xe8` gives the selection: 2 is the image of 8028 bytes, and a different value is the
image of 21164 bytes. The type is `0x3a` on the two PoE controllers.
`poe show` does not change the PoE power. Thus you can use it through an access point that the
switch supplies with power. `poe load` stops the PoE power for a short time, and then you do not get its answer.

The table of the PoE ports for this switch is from the RTLPlayground work for the same switch.
If the table is not correct for a unit, all the ports continue to supply power.
But a PoE command for one port then changes a different port, and the power data is on the incorrect ports.

## Tools and parts

- A computer with Docker and a wired Ethernet port.
- An SPI programmer for 3.3 V flash memories. The tests used an XGecu TL866II Plus.
- A SOIC-8 test clip with an adapter for the programmer.
- The `minipro` software for the programmer.

## Procedure

### 1. Make a backup of the flash memory

1. Disconnect the switch from the mains power.
2. Remove the cover of the switch.
3. Find the flash memory U4. It is between the two heat sinks.
4. Attach the clip to U4. Pin 1 of U4 is the corner near resistor R60.
5. Read the flash memory two times:

   ```
   minipro -p "W25Q16JV@SOIC8" -r stock-1.bin
   minipro -p "W25Q16JV@SOIC8" -r stock-2.bin
   cmp stock-1.bin stock-2.bin && shasum -a 256 stock-1.bin
   ```

6. Make sure that `cmp` shows no difference.
7. Make sure that the file size is 2 097 152 bytes.
8. Keep `stock-1.bin` in a safe location. Do not publish the file.

The file contains the MAC address and the password of the switch.

If the programmer shows "Overcurrent protection", examine the position of the clip.
Then try again.

### 2. Build the firmware

1. Copy a file of the stock firmware into the repository. The build takes the image for the
   PoE controller from this file. The file can be an update file from the vendor or the backup
   (refer to [PoE](#poe)):

   ```
   cp <file of the stock firmware> stock_fw/GOODTOP_GT_AFGW_SWTG218ANS.bin
   ```

2. Build the Docker image:

   ```
   docker build -t rtlplayground-dev .
   ```

3. Build the first firmware. This firmware has no UniFi agent and no PoE:

   ```
   docker run --rm -v "$PWD":/workspace rtlplayground-dev \
     make MACHINE=GOODTOP_GT_AFGW_SWTG218ANS CONFIG=unifi/release/gt-afgw-swtg218ans.txt \
     FLASH_DUMP=1 NO_POE=1
   docker run --rm -v "$PWD":/workspace rtlplayground-dev make -C installer
   cp installer/output/rtlplayground_oem_upgrade.bin step1-oem-upgrade.bin
   ```

4. Remove the build output:

   ```
   docker run --rm -v "$PWD":/workspace rtlplayground-dev make clean
   ```

5. Build the UniFi firmware:

   ```
   docker run --rm -v "$PWD":/workspace rtlplayground-dev \
     make MACHINE=GOODTOP_GT_AFGW_SWTG218ANS CONFIG=unifi/release/gt-afgw-swtg218ans.txt \
     UNIFI=1 UNIFI_VERSION=2.1.8.971
   cp output/rtlplayground.bin step2-unifi.bin
   ```

The first build compiles the SDCC compiler. This takes some minutes.

The build stops if the file is not in `stock_fw/`.

### 3. Install the first firmware

**CAUTION:** During this procedure, devices that get power from the switch lose power.

1. Connect the computer to an RJ45 port of the switch.
2. Open the web interface of the stock firmware. The default login is `admin` / `admin`.
3. Open **Firmware Upgrade**.
4. Click **Upgrade**. Then click **Confirm**. The switch starts again in loader mode.
5. Load the web page again. The page shows an upload form.
6. Select `step1-oem-upgrade.bin`. Start the upload.
7. Wait 5 minutes. Do not remove the power.
8. Find the new address of the switch in the DHCP list of your router.
   The MAC address of the switch does not change.
9. Open the address in a browser. The password is `1234`.

Use only the `-oem-upgrade` file with the stock firmware.

If there is no DHCP server, the switch uses the address `192.168.10.247`.

Make sure that the ports have a link and that data flows.
PoE is off while this first firmware operates.

### 4. Install the UniFi firmware

1. Open the **Firmware update** page of the web interface.
2. Select `step2-unifi.bin`. Start the upload.
3. Wait until the switch starts again.
4. Make sure that the PoE devices get power.

The web interface can show a warning that the image is for a different switch.
This occurs when the hardware name in the image is different from the name in the switch.
Continue only if you built the image for this switch.

### 5. Adopt the switch

1. Open **System > Startup configuration** in the web interface.
2. Add these lines:

   ```
   passwd <your new password>
   unifi controller <address of the controller> 8080
   ```

3. Save the configuration. Then start the switch again.
4. Open UniFi Network. The switch shows in **Devices**.
5. Click **Adopt**.

The second line is not necessary in these two conditions:

- The controller is the gateway of the network.
- The DHCP server sends the address of the controller in option 43.

## Settings

Add these lines in **System > Startup configuration**. Save the configuration. Then start the switch again.

| Line | Function |
|---|---|
| `unifi controller 192.168.1.10` | Sets the address of the controller. In the console, the command also moves an adopted switch to this address. |
| `unifi off` | Stops the UniFi agent. The switch operates as a standard switch. |
| `unifi uplink 3` | Sets port 3 as the uplink port and as the protected port. |
| `passwd ...` | Sets the password of the web interface. |
| `unifi budget 120` | Sets the PoE power in watts that the switch reports to the controller. The default is 120. |
| `lldp on` | Starts LLDP. The switch then reports its LLDP neighbours to the controller. |
| `ip 192.168.1.240` | Sets a fixed address. Remove the `ip dhcp` line. Add `gw` and `netmask`. |

The switch finds two ports automatically:

- The uplink port is the port that connects to the default gateway. UniFi uses it for the topology.
- The protected port is the port that connects to the controller.

These are the same port when the controller is the gateway.

### Controller address from DHCP

The switch can get the address of the controller from the DHCP server.
The switch asks for DHCP option 43 and identifies itself with the vendor class `ubnt`.
UniFi devices use the same procedure.

The option contains sub-option 1 with the four bytes of the address.
For the controller `192.168.1.10`, the value is `01:04:c0:a8:01:0a`.
On a UniFi gateway, this is the setting **Option 43** of the DHCP server of the network.

The switch uses the address in this sequence:

1. The address from a `unifi controller` line.
2. The address from DHCP option 43.
3. The address of the default gateway.

After the adoption, the switch always uses the controller that adopted it.
A `unifi controller` line in the startup configuration does not change this.

### A controller with a new address

UniFi devices get a new address of the controller from the controller through SSH. This firmware
has no SSH. Thus the adopted switch looks for the controller itself.

The search starts when 4 status messages in sequence got no answer with the key of the adoption.
Then the switch sends the UniFi discovery packets, and it tries these addresses in this sequence:

1. The address that tried to connect to port 22 (SSH) of the switch during the search. A
   controller does this when it hears a device that does not report. The switch refuses the
   connection. It only reads the address.
2. The address from DHCP option 43.
3. The address of the name `unifi` from the name server.
4. The address from a `unifi controller` line.
5. The address of the default gateway.

The switch sends one status message to each address. It does the sequence again after 60 seconds,
or immediately when a new address tries SSH.
The switch stores an address only when the answer has the key of the adoption. Only the
controller has this key. After each other result, the switch uses its earlier address again.

`unifi status` shows the state of the search in the line `Controller lost`.

You can also enter `unifi controller <new address>` in the console. The switch keeps its adoption
and its configuration, and it stores the new address.

The switch refuses a setting from the controller that disables the protected port.
The switch also refuses a setting that removes the default network from the protected port.

## Commands

Enter these commands in **System > Console** of the web interface.

| Command | Function |
|---|---|
| `unifi status` | Shows the state of the UniFi agent and the last errors. |
| `unifi locate <on\|off>` | Makes all LEDs flash, or stops this. |
| `poe show` | Shows the PoE state, voltage and current of each port. |
| `poe port <1-8> <on\|off>` | Sets PoE on or off for one port. |
| `poe global <on\|off>` | Sets PoE on or off for all ports. |
| `poe load` | Sends the firmware image to the PoE controller again. |

The **PoE** page of the web interface shows the same data and has a switch for each port.

The controller does not see a PoE change that you make with these commands or with the PoE page.
It sets PoE again the next time it sends its configuration. While a controller manages the switch,
the commands and the PoE page show a note about this.

If a new configuration from the controller cuts the switch off from the controller, the switch
applies the earlier configuration again after 150 seconds. `unifi status` shows how many times this
occurred.

## Recovery

| Condition | Action |
|---|---|
| The UniFi agent has a fault, and the web interface operates. | Install an earlier image from the **Firmware update** page. |
| The switch does not start, or the web interface does not operate. | Write an image to the flash memory with the programmer. |
| You want the stock firmware. | Write `stock-1.bin` to the flash memory with the programmer. |
| The adoption is incorrect. | Hold the reset button for more than 10 seconds. Then adopt the switch again. |

The reset button is not tested on this switch.

Use this command to write the backup to the flash memory:

```
minipro -p "W25Q16JV@SOIC8" -w stock-1.bin
```

Disconnect the mains power before you attach the clip.

## Limits

- The internal RAM of the processor is almost full. Not all new functions can be added.
- UniFi has no firmware for this switch. The usual firmware update of UniFi installs nothing. The switch
  reports that the update is complete. To install a new version from UniFi, use
  [a custom upgrade](#firmware-update-from-unifi).
- Other controller versions are not tested.

More data about the UniFi agent is in [doc/unifi.md](doc/unifi.md).

## Memory

The figures are for the GT-AFGW-SWTG218ANS with the UniFi agent and PoE, with the firmware update from UniFi.
1 KB is 1024 bytes.

### The flash memory

The flash memory has 2 MB. The firmware image is the first 512 KB of it.

| Address | Size | Contents | In use |
|---|---|---|---|
| `0x000000` | 16 KB | Code that is always in the address space | 12 KB |
| `0x004000` | 5 × 48 KB | Code banks 1 to 5. The 8051 has a 64 KB address space. One bank at a time is in this space. | 207 KB |
| `0x040000` | 164 KB | The files of the web interface, compressed | 64 KB |
| `0x069000` | 24 KB | The image for the RTL8238B PoE controller | 21 KB |
| `0x06F000` | 4 KB | The startup configuration from the build | |
| `0x070000` | 4 KB | The startup configuration that you save | |
| `0x071000` | 60 KB | Not used. The last two bytes are the checksum of the image. | |
| `0x080000` | 512 KB | A new image waits here during a firmware update. The switch copies it to the start at the next restart. | |
| `0x100000` | 1 MB | The firmware does not use this area, with two exceptions. The UniFi agent keeps its adoption data and the last configuration in two sectors of 4 KB at `0x180000` and `0x181000`. The top of the memory holds data from the manufacturer, with the MAC address at `0x1FC000`. | |

Thus the code can have 256 KB. It has 220 KB. The free 36 KB are in six parts. The first
area has 4 KB free. Code banks 1 to 4 have between 6 KB and 10 KB free. Code bank 5 has 0.5 KB
free. It contains most of the UniFi agent.

### Code and RAM

| | RTLPlayground | This firmware without the UniFi agent | This firmware |
|---|---|---|---|
| Code | 142 KB | 158 KB | 220 KB |
| External RAM, of 48 KB | 16.4 KB | 17.3 KB | 38.4 KB |
| Internal RAM, of the 128 bytes with direct access | 108 bytes | 114 bytes | 119 bytes |
| Bytes for the stack | 148 | 142 | 137 |

The UniFi agent uses 61 KB of code, 21.0 KB of external RAM and 5 bytes of internal RAM. The PoE
driver with the image for the PoE controller, and the other additions, also use memory. They use
16 KB of code, 1.0 KB of external RAM and 6 bytes of internal RAM.

The internal RAM is the limit. It has 9 bytes free. The agent keeps its variables in external RAM. Its
5 bytes are flags and temporary values that the compiler puts in internal RAM. When a function is
too complex, the compiler puts more temporary values there. The agent has no such function now.

A firmware update from UniFi uses no RAM for the image. Each part of the image goes from the network
buffer to the flash memory.

### How to use less

None of these changes is made. The savings are estimates.

| Change | Saves | Effect |
|---|---|---|
| Read the earlier configuration from flash for a return to it. A new configuration is not written to flash before the controller confirms it. | 0.7 KB of external RAM | None |
| Keep three items at the end of the buffer for requests and responses. The items are the parsed configuration, the buffer for the flash record and the working copy of the plan. | 3.3 KB of external RAM | The largest response from the controller becomes 9 KB. It is 12.5 KB now. The largest seen is 3.5 KB. |
| Put the two AES tables in the code | 0.5 KB of external RAM | 0.5 KB more code |
| Make the buffer for requests 8 KB. It is 12.5 KB for a report with every counter at its largest value. A usual report has 7 KB. | 4 KB of external RAM | A report that is too large goes without its client list. |
| Compile the agent for small code | Not measured | None |

These changes are all in the UniFi agent. They do not change a build without the agent. They
do not add write operations to the flash memory.

## Versions

A UniFi build has the name goodtop-unifi and a version of its own, for example `v1.5.1-6d14022`.
This example contains the version and the commit. The web interface and the `version` command show it.
[CHANGELOG-goodtop-unifi.md](CHANGELOG-goodtop-unifi.md) lists the changes of each version.

The commit messages follow Conventional Commits. The type of the commit gives the version:

| Type of commit | Version |
|---|---|
| `feat` | The second number increases. The third number becomes 0. |
| `fix`, `perf` | The third number increases. |
| A change that is not compatible (`!` or `BREAKING CHANGE`) | The first number increases. |
| `docs`, `test`, `build`, `chore`, `refactor`, and a merge of RTLPlayground | The version does not change. |

A commit that only adds a switch or a board is a `build` commit. The firmware gets no new function,
thus the version does not change. If the new board needs new code in the firmware, for example a
driver, that code is a `feat` commit.

A commit that changes the version sets `GT_VERSION` in the `Makefile` and adds its entry to the
change log, in the same commit.

This version is not the version that UniFi shows. UniFi shows `UNIFI_VERSION` from the build.
This value must look like a version of the real UniFi switch.

## Tests

```
make -C unifi/test
```

The tests operate on the computer. They do not use the switch.
They examine three port layouts: 5 ports, 10 ports, and 10 ports with PoE.

## Credits

- [HoraFlex](https://github.com/msaifuddin/HoraFlex) (MIT) by msaifuddin: the UniFi device agent.
- [RTLPlayground](https://github.com/RTLPlayground/firmware) (MIT) by its contributors: the base
  firmware and the support for this PCB.
- RTLPlayground pull request 712 by HL Yi (hlyi): the PoE infrastructure and the tool that takes
  the PoE image from the stock firmware.
- RTLPlayground commit 966db0d by themmm: the RTL8238C PoE driver and the table of the PoE ports
  of the keepLiNK KP-9000-9XHPML-X.
- scow92, in RTLPlayground pull request 712: the selection of the second PoE image by register
  `0xe8`, found and tested on two units of the keepLiNK KP-9000-9XHPML-X.
- [unifi-stubd](https://github.com/konstruktor1/unifi-stubd) (AGPL-3.0): the protocol reference
  of HoraFlex. The firmware contains no unifi-stubd code.

## License

MIT. See [LICENSE](LICENSE) and [LICENSE.RTLPlayground](LICENSE.RTLPlayground).
