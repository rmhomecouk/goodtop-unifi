/*
 * Discovery packet and inform JSON for the UniFi agent
 */
#ifndef _UF_MSG_H_
#define _UF_MSG_H_

#include "uf_port.h"
#include "uf_cfg.h"

struct uf_tport {
	uint8_t enabled;
	uint8_t up;
	uint16_t speed;		/* Mbit/s, 0 when down */
	uint8_t full_duplex;
	uint8_t rx_pkts[8];	/* big endian 64-bit */
	uint8_t tx_pkts[8];
	uint8_t rx_bytes[8];
	uint8_t tx_bytes[8];
	uint32_t rx_err;
	uint32_t tx_err;
	uint16_t macs;
#if UF_POE_PORTS
	uint8_t poe_admin;	/* PoE enabled on the port */
	uint8_t poe_on;		/* delivering power */
	uint8_t poe_class;	/* 0..8, 0xff unknown */
	uint8_t poe_volt;	/* volts */
	uint16_t poe_ma;
#endif
};

/*
 * switch_caps.feature_caps bits, found by setting one at a time against
 * Network 10.6.109 and reading what the controller then adds to system_cfg:
 *   0x02 802.1X          0x04 port isolation    0x08 storm control
 *   0x10 LLDP-MED        0x20 egress rate limit 0x40 spanning tree
 *   0x80 DHCP snooping   0x200 port security    0x100000 keepalive
 *   0x800000 QoS
 * Without a bit the controller leaves that part out, whatever is set in its UI.
 * Only what the firmware applies is claimed.
 */
#define UF_CAP_ISOLATION	0x04
#define UF_CAP_STORM	0x08
#define UF_CAP_EGRESS	0x20
#define UF_CAP_STP	0x40
#define UF_FEATURE_CAPS	(UF_CAP_ISOLATION | UF_CAP_STORM | UF_CAP_EGRESS | UF_CAP_STP)
/* switch_caps.stp_caps, named in the controller's web interface: 1 BPDU guard,
 * 2 auto edge, 4 root guard, 8 uplink. With 1 and 2 the controller sends
 * stp.bpdu_guard and stp.edge for every port; it sent nothing for root guard. */
#define UF_STP_CAPS	3

/* The chip temperature from which the switch reports that it is overheating */
#ifndef UF_OVERHEAT_C
#define UF_OVERHEAT_C	100
#endif

#define UF_TC_RX_MCAST	0
#define UF_TC_RX_BCAST	1
#define UF_TC_TX_MCAST	2
#define UF_TC_TX_BCAST	3

/* LLDP neighbours reported to the controller, at most one per UniFi port */
#define UF_LLDP_MAX	8
#define UF_LLDP_ID_LEN	13	/* port ID text, NUL terminated */

struct uf_tlldp {
	uint8_t port;		/* UniFi port, 0 = unused entry */
	uint8_t chassis[6];	/* chassis ID, a MAC address */
	uint8_t id_is_mac;	/* port ID is the MAC address in id[0..6) */
	char id[UF_LLDP_ID_LEN];
};

/*
 * Clients: addresses the switch has learned, reported in the mac_table of their
 * port. One report carries at most UF_MACS_MAX of them and the next report
 * continues in the address table where this one stopped. Network 10.6.109
 * keeps a client for about 340 s after the last report that named it, so the
 * table has to come round within that time: with a report every 22 s that is
 * enough for some 300 clients.
 */
#define UF_MACS_MAX	24

struct uf_tmac {
	uint8_t port;		/* UniFi port */
	uint8_t mac[6];
	uint8_t vlan[2];	/* big endian */
};

#define UF_SFP_STR_LEN	17	/* 16 characters of the EEPROM field and the end */

struct uf_tele {
	struct uf_tport p[UF_NPORTS];
	struct uf_tlldp lldp[UF_LLDP_MAX];
	uint8_t cpu;		/* percent of the time the main loop was busy */
	uint8_t mem;		/* percent of the external RAM the firmware uses */
	uint16_t mem_total;	/* bytes */
	uint16_t mem_used;
	uint8_t nmacs;
	struct uf_tmac mac[UF_MACS_MAX];
	uint8_t temp;		/* degrees Celsius, 0 = not reported */
	uint8_t overheat;	/* temp is at or above UF_OVERHEAT_C */
	uint8_t locating;	/* the LEDs flash; the controller then offers to stop it */
	/* Per port: speed and duplex are set by the controller, no autonegotiation.
	 * Kept out of uf_tport: its size decides how much internal RAM SDCC
	 * needs for the port loop, and there is none to spare. */
	uint8_t forced[UF_NPORTS];
	/* Multicast and broadcast packets, big endian 64-bit: UF_TC_* */
	uint8_t cast[UF_NPORTS][4][8];
#if UF_POE_PORTS
	uint16_t poe_budget;	/* watts the power supply has for PoE, 0 = not reported */
#endif
#if UF_PORT_SFP
	/* The module in the cage of UF_PORT_SFP, from its EEPROM: text without
	 * the padding, "" when the module does not give it */
	uint8_t sfp_found;
	char sfp_vendor[UF_SFP_STR_LEN];
	char sfp_part[UF_SFP_STR_LEN];
	char sfp_serial[UF_SFP_STR_LEN];
	/* Bytes 3, 6 and 8 of the EEPROM: the transceiver codes of SFF-8472 for
	 * 10G Ethernet, for Ethernet and for the cable. Then byte 36, the
	 * extended code, byte 2, the connector, and byte 12, the rate in
	 * 100 Mbit/s. All 0 when not read. */
	uint8_t sfp_id[6];
	/* The measured values, when the module has them: bytes 96 to 105 of the
	 * diagnostic page of SFF-8472, big endian: temperature, supply voltage,
	 * bias current, transmit power and receive power */
	uint8_t sfp_ddm;
	uint8_t sfp_diag[10];
#endif
};

/* What the device says about itself */
struct uf_self {
	uint8_t mac[6];
	uint8_t ip[4];
	uint32_t uptime;
	uint32_t time;		/* unix seconds, 0 when unknown */
	uint8_t adopted;
	uint8_t uplink;		/* UniFi port, 0 when unknown */
	uint8_t inform_ip[4];
	uint16_t inform_port;
	char cfgversion[UF_CFGVER_LEN];	/* "" reports "?" */
	char hostname[UF_NAME_LEN];
	char version[UF_FWVER_LEN];	/* firmware version reported to the controller */
	uint32_t disc_seq;
};

extern UF_X struct uf_tele uf_tele;
extern UF_X struct uf_self uf_self;

/* Returns the discovery packet length */
uint16_t uf_disc_build(UF_X uint8_t * UF_X buf) UF_BANKED;
/* Writes the inform JSON into buf[0..max). Returns its length, 0 if it did not fit */
uint16_t uf_inform_build(UF_X uint8_t * UF_X buf, UF_X uint16_t max) UF_BANKED;

#if UF_PORT_SFP
/* A power in units of 0.1 uW as dBm, in hundredths. No light is -40 dBm. */
int16_t uf_dbm100(UF_X uint16_t raw);
#endif

#endif
