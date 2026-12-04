/*
 * RTL837x platform glue for the UniFi agent: flash, clock, logging, switch
 * telemetry and configuration, uIP transport, CLI and diagnostics.
 *
 * The agent starts by itself after the startup configuration ran ("unifi off"
 * there prevents it). Without "unifi controller" it informs the address in
 * DHCP option 43 of its lease, or else the network's gateway, which is the
 * controller on a UniFi gateway (UCG, UDM, ...).
 *
 * UniFi port p is front-panel port p, i.e. logical port
 * phys_to_log_port(p). In the default five-port shape the other
 * logical ports, the SFP+ in particular, are never reported and never changed
 * by the controller; VLAN writes keep their existing membership.
 *
 * With UF_PORT_DUMMY set that UniFi port has no hardware: it reports down and
 * its configuration is accepted without effect, and the UniFi ports above it
 * are the front-panel ports one lower. UF_PORT_SFP is reported with its VLANs
 * and name applied; it has no copper PHY, so disabling it has no effect.
 */
#include <stdint.h>
#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_flash.h"
#include "rtl837x_port.h"
#include "rtl837x_phy.h"
#include "phy.h"
#include "rtl837x_sfr.h"
#include "machine.h"
#include "dhcp.h"
#include "uip/uip.h"
#include "uf_hw.h"
#include "uf_agent.h"
#include "uf_cfg.h"
#include "uf_msg.h"
#include "uf_store.h"
#include "uf_http.h"
#include "uf_glue.h"
#include "rtl837x_lldp.h"
#include "page_impl.h"
#include "rtl837x_stp.h"
#include "syslog.h"
#include "ntp.h"
#include "dns.h"
#include "rtl837x_bandwidth.h"
#include "rtl837x_storm.h"
#if UF_POE_PORTS && defined(POE_PRESENT)
#include "poe/poe.h"
#endif

#if LLDP_NB_PORT_ID_LENGTH + 1 < UF_LLDP_ID_LEN
#error "UF_LLDP_ID_LEN is longer than the LLDP neighbour's port ID"
#endif

#pragma codeseg BANK5
#pragma constseg BANK5

#define DISC_PORT	10001

#if UF_NPORTS - (UF_PORT_DUMMY ? 1 : 0) > 9
#error "more UniFi ports than the switch has front-panel ports"
#endif

extern __code const struct machine machine;
extern __xdata uint8_t sfr_data[4];
extern volatile __xdata uint32_t ticks;
extern __xdata struct flash_region_t flash_region;
extern __xdata struct dhcp_state dhcp_state;
extern __xdata char port_names[9][PORT_NAME_SIZE];
extern __xdata uint8_t cmd_buffer[];
extern __xdata uint8_t cmd_words_len;
extern __xdata uint8_t cmd_words_b[];

__xdata uint8_t uf_rx_port = 0xff;	/* ingress port of the frame being processed */
__xdata uint8_t uf_gw_port = 0xff;	/* logical port the default gateway is behind */

static __xdata struct uip_conn * __xdata uf_conn;
static __xdata struct uip_udp_conn * __xdata uf_udp;
static __xdata uint8_t disc_pending;
static __xdata uint8_t uplink_log = 0xff;	/* logical port the controller talks through */
static __xdata uint8_t uplink_forced;		/* UniFi port set by CLI, 0 = automatic */
#if UF_POE_PORTS
/* PoE budget reported as total_max_power. The controller only shows it; the
 * PSE controller does the real limiting. */
#ifndef UF_POE_BUDGET
#define UF_POE_BUDGET	120
#endif
static __xdata uint16_t poe_budget = UF_POE_BUDGET;
#endif
/* Controller commands waiting for uf_glue_poll(); times are 5 ms ticks */
static __xdata uint8_t reboot_due;
static __xdata uint16_t reboot_t;
static __xdata uint8_t locating, locate_dark;
static __xdata uint16_t locate_t;
static __xdata uint8_t locate_reg[4];
#if UF_POE_PORTS
static __xdata uf_pmask_t cycle_mask;
static __xdata uint16_t cycle_t;
#endif
static __xdata uint8_t ctrl_ip[4];
static __xdata uint16_t ctrl_port = 8080;
static __xdata uint8_t g_started;
extern __xdata uint16_t management_vlan;
extern __xdata uint32_t flash_size;

static __xdata uint8_t ctrl_auto = 1;		/* follow the gateway until adopted */
static __xdata uint8_t cfg_off;			/* "unifi off" before the agent started */

/* Diagnostics: longest inform cycle, response handling and apply, in 5 ms ticks.
 * Stack depth is measured with the HEALTH=1 build ("health" command). */
__xdata uint16_t uf_t_build_max, uf_t_open_max, uf_t_apply_max, uf_t_last_open;

/* Scratch kept at file scope so nothing spills into internal RAM */
static __xdata uint8_t h_i, h_l, h_b;
static __xdata uint16_t h_vid;
static __xdata uint16_t h_mem, h_tag, h_keep_mem, h_keep_tag;
static __xdata uint32_t h_m;

/* The tick ISR can update ticks between the two byte loads; read until stable */
static uint16_t ticks16(void)
{
	__xdata uint16_t a = (uint16_t)ticks, b;

	do {
		b = a;
		a = (uint16_t)ticks;
	} while (a != b);
	return a;
}

uint8_t uh_flash_read(__xdata uint32_t addr, __xdata uint8_t * __xdata buf, __xdata uint16_t len) __banked
{
	flash_region.addr = addr;
	flash_region.len = len;
	flash_read_bulk(buf);
	return 1;
}

uint8_t uh_flash_erase(__xdata uint32_t addr) __banked
{
	/* The store slots are the only sectors this agent ever erases */
	if (addr != UF_STORE_SLOT_A && addr != UF_STORE_SLOT_B)
		return 0;
	flash_region.addr = addr;
	flash_sector_erase();
	return 1;
}

uint8_t uh_flash_write(__xdata uint32_t addr, __xdata const uint8_t * __xdata buf, __xdata uint16_t len) __banked
{
	if ((addr & ~0xfffUL) != UF_STORE_SLOT_A && (addr & ~0xfffUL) != UF_STORE_SLOT_B)
		return 0;
	flash_region.addr = addr;
	flash_region.len = len;
	flash_write_bytes((__xdata uint8_t *)buf);
	return 1;
}

/*
 * The staging area of firmware updates, FIRMWARE_UPLOAD_START and the
 * 512 KiB after it. The boot code installs an image it finds there, and it
 * knows one by its first two bytes. A sector is erased when the write
 * reaches its first byte; the first sector, where writing starts at the
 * third byte, by uh_fw_open().
 */
#define FW_END	((uint32_t)FIRMWARE_UPLOAD_START * 2)

static __xdata uint32_t fw_addr, fw_end;
static __xdata uint16_t fw_n;
static __xdata uint8_t fw_sig[2];

uint8_t uh_fw_open(void) __banked
{
	if (flash_size < FW_END)
		return 0;
	flash_region.addr = FIRMWARE_UPLOAD_START;
	flash_sector_erase();
	return 1;
}

/* The 32-bit sums of uh_fw_write(), one to a function: inside it the
 * compiler keeps a value in internal RAM for them */
static void fw_first(void)
{
	fw_addr += FIRMWARE_UPLOAD_START;
}

static void fw_last(void)
{
	fw_end += fw_addr;
}

static void fw_next(void)
{
	fw_addr += fw_n;
}

uint8_t uh_fw_write(__xdata uint32_t off, __xdata const uint8_t * __xdata buf, __xdata uint16_t len) __banked
{
	fw_addr = off;
	fw_first();
	fw_end = len;
	fw_last();
	if (off < 2)
		return 0;
	if (fw_end > FW_END)
		return 0;
	while (len) {
		/* One flash page at a time: a page program does not cross pages */
		fw_n = FLASH_PAGE_SIZE - ((uint16_t)fw_addr & (FLASH_PAGE_SIZE - 1));
		if (fw_n > len)
			fw_n = len;
		if (!((uint16_t)fw_addr & (FLASH_SECTOR_SIZE - 1))) {
			flash_region.addr = fw_addr;
			flash_sector_erase();
		}
		flash_region.addr = fw_addr;
		flash_region.len = fw_n;
		flash_write_bytes((__xdata uint8_t *)buf);
		buf += fw_n;
		fw_next();
		len -= fw_n;
	}
	return 1;
}

uint8_t uh_fw_commit(void) __banked
{
	fw_sig[0] = 0x00;
	fw_sig[1] = 0x40;
	flash_region.addr = FIRMWARE_UPLOAD_START;
	flash_region.len = 2;
	flash_write_bytes(fw_sig);
	fw_sig[0] = fw_sig[1] = 0xff;
	flash_region.addr = FIRMWARE_UPLOAD_START;
	flash_region.len = 2;
	flash_read_bulk(fw_sig);
	if (fw_sig[0] != 0x00)
		return 0;
	if (fw_sig[1] != 0x40)
		return 0;
	return 1;
}

uint32_t uh_uptime(void) __banked
{
	reg_read_m(RTL837X_REG_SEC_COUNTER);
	return ((uint32_t)sfr_data[0] << 24) | ((uint32_t)sfr_data[1] << 16) | ((uint16_t)sfr_data[2] << 8) | sfr_data[3];
}

void uh_random(__xdata uint8_t * __xdata buf, __xdata uint8_t len) __banked
{
	while (len) {
		get_random_32();
		for (h_i = 0; h_i < 4 && len; h_i++, len--)
			*buf++ = sfr_data[h_i] ^ (uint8_t)ticks;
	}
}

void uh_log(__code const char * __xdata msg, __xdata uint16_t val) __banked
{
	print_string(msg);
	itoa_short(val);
	write_char('\n');
}

void uh_log_x(__code const char * __xdata msg, __xdata const char * __xdata s) __banked
{
	print_string(msg);
	print_string_x((__xdata char *)s);
	write_char('\n');
}

uint8_t uh_ip(__xdata uint8_t * __xdata ip) __banked
{
	memcpy(ip, (__xdata void *)uip_hostaddr, 4);
	if (!(ip[0] | ip[1] | ip[2] | ip[3]))
		return 0;
	return !dhcp_state.state || dhcp_state.state == DHCP_LEASING;
}

/* Logical port of UniFi port p, 0xff when it has no hardware */
static uint8_t log_port(__xdata uint8_t p)
{
#if UF_PORT_DUMMY
	if (p == UF_PORT_DUMMY)
		return 0xff;
	if (p > UF_PORT_DUMMY)
		p--;
#endif
	return (uint8_t)phys_to_log_port(p);
}

static uint8_t link_speed_code(void)
{
	reg_read_m(RTL837X_REG_LINKS_STS);
	if (!((sfr_data[(h_l >> 3) + 1] >> (h_l & 7)) & 1))
		return 0xff;
	if (h_l < 8)
		reg_read_m(RTL837X_REG_LINKS);
	else
		reg_read_m(RTL837X_REG_LINKS_89);
	h_b = sfr_data[3 - ((h_l & 7) >> 1)];
	return (h_l & 1) ? h_b >> 4 : h_b & 0xf;
}

/* MIB counters 0 and 1 of the RTL837x are ifInOctets and ifOutOctets, 64 bit
 * like the packet counters. Found by reading the counters of a GT-AFGW-SWTG218ANS:
 * 2-4 and 5-7 are the unicast, multicast and broadcast packets in and out. */
#define STAT_RX_OCTETS	0
#define STAT_TX_OCTETS	1
#define STAT_RX_MCAST	3
#define STAT_RX_BCAST	4
#define STAT_TX_MCAST	6
#define STAT_TX_BCAST	7

static void stat_be64(__xdata uint8_t * __xdata dst)
{
	reg_read_m(RTL837X_STAT_V_HIGH);
	dst[0] = sfr_data[0]; dst[1] = sfr_data[1]; dst[2] = sfr_data[2]; dst[3] = sfr_data[3];
	reg_read_m(RTL837X_STAT_V_LOW);
	dst[4] = sfr_data[0]; dst[5] = sfr_data[1]; dst[6] = sfr_data[2]; dst[7] = sfr_data[3];
}

static uint32_t stat32(__xdata uint16_t reg)
{
	reg_read_m(reg);
	return ((uint32_t)sfr_data[0] << 24) | ((uint32_t)sfr_data[1] << 16) | ((uint16_t)sfr_data[2] << 8) | sfr_data[3];
}

/* Bytes of external RAM the linker gave to variables, from its area lengths */
static uint16_t xseg_len(void) __naked
{
	__asm
	.globl	l_XSEG
	mov	dptr, #l_XSEG
	ret
	__endasm;
}

static uint16_t xiseg_len(void) __naked
{
	__asm
	.globl	l_XISEG
	mov	dptr, #l_XISEG
	ret
	__endasm;
}

#define XRAM_SIZE	49151	/* --xram-size of the link */

/* Load since the last call, and the (fixed) memory use */
static void tele_sys(void)
{
	static __xdata uint16_t last, win, busy, step;

	uf_tele.locating = locating;
	/* Chip temperature in 1/128 degree, signed */
	reg_read_m(RTL837X_TM_RESULT);
	uf_tele.temp = (sfr_data[2] & 0x80) ? 0 : (uint8_t)((sfr_data[2] << 1) | (sfr_data[3] >> 7));
	uf_tele.overheat = uf_tele.temp >= UF_OVERHEAT_C;

	uf_tele.mem_total = XRAM_SIZE;
	uf_tele.mem_used = xseg_len() + xiseg_len();
	for (uf_tele.mem = 0, win = uf_tele.mem_used; win >= XRAM_SIZE / 100; win -= XRAM_SIZE / 100)
		uf_tele.mem++;

	win = ticks16() - last;
	if (win < 200)
		return;
	last += win;
	busy = uf_busy_ticks;
	uf_busy_ticks = 0;
	for (step = 0; win >= 100; win -= 100)
		step++;
	for (uf_tele.cpu = 0; busy >= step && uf_tele.cpu < 100; busy -= step)
		uf_tele.cpu++;
}

#if UF_PORT_SFP
extern __xdata uint8_t sfp_pins_last;
extern __xdata char sfp_module_vendor[2][17];
extern __xdata char sfp_module_model[2][17];
extern __xdata char sfp_module_serial[2][17];
extern __xdata uint8_t sfp_buf[16];
extern __xdata uint8_t sfp_options[2];

/* The module in the cage of UF_PORT_SFP. sfp.c reads the EEPROM when the
 * module comes; bit 0 of a slot's nibble in sfp_pins_last is set while the
 * cage is empty. The transceiver codes are read here, once for each module:
 * a module that comes, or one with another serial number. The measured values
 * are read each time, from a module that has them. Values that need the
 * module's own calibration data (bit 4 of byte 92) are not reported. */
static void tele_sfp(void)
{
	static __xdata uint8_t have_id;

	h_l = log_port(UF_PORT_SFP);
	uf_tele.sfp_found = 0;
	uf_tele.sfp_ddm = 0;
	if (h_l != 0xff && port_to_sds_usage(h_l) == SDS_SFP) {
		h_l = (uint8_t)port_to_sds(h_l);
		if (!(sfp_pins_last & (0x1 << (h_l << 2))))
			uf_tele.sfp_found = 1;
	}
	if (!uf_tele.sfp_found) {
		have_id = 0;
		return;
	}
	if (!have_id || memcmp(uf_tele.sfp_serial, sfp_module_serial[h_l], UF_SFP_STR_LEN - 1)) {
		memset(uf_tele.sfp_id, 0, sizeof(uf_tele.sfp_id));
		have_id = sfp_read_block(h_l, 0, 16);
		if (have_id) {
			uf_tele.sfp_id[0] = sfp_buf[3];
			uf_tele.sfp_id[1] = sfp_buf[6];
			uf_tele.sfp_id[2] = sfp_buf[8];
			uf_tele.sfp_id[4] = sfp_buf[2];
			uf_tele.sfp_id[5] = sfp_buf[12];
			if (sfp_read_block(h_l, 36, 1))
				uf_tele.sfp_id[3] = sfp_buf[0];
		}
	}
	memcpy(uf_tele.sfp_vendor, sfp_module_vendor[h_l], UF_SFP_STR_LEN);
	memcpy(uf_tele.sfp_part, sfp_module_model[h_l], UF_SFP_STR_LEN);
	memcpy(uf_tele.sfp_serial, sfp_module_serial[h_l], UF_SFP_STR_LEN);
	uf_tele.sfp_vendor[UF_SFP_STR_LEN - 1] = 0;
	uf_tele.sfp_part[UF_SFP_STR_LEN - 1] = 0;
	uf_tele.sfp_serial[UF_SFP_STR_LEN - 1] = 0;
	/* register 224 is byte 96 of the diagnostic page */
	if ((sfp_options[h_l] & 0x50) == 0x40 && sfp_read_block(h_l, 224, 10)
	    && !(sfp_buf[2] == 0xff && sfp_buf[3] == 0xff)) {
		memcpy(uf_tele.sfp_diag, sfp_buf, sizeof(uf_tele.sfp_diag));
		uf_tele.sfp_ddm = 1;
	}
}
#endif

#if UF_POE_PORTS
/* PoE state of UniFi port h_i + 1. PoE port n is front-panel port n, as UniFi
 * port n is. Kept apart from uh_telemetry and without a port pointer, which
 * SDCC would hold in internal RAM across the calls. */
static void tele_poe(void)
{
#ifdef POE_PRESENT
	if (h_i < UF_POE_PORTS) {
		poe_port_num = h_i;
		poe_get_port();
		uf_tele.p[h_i].poe_admin = poe_st_admin;
		uf_tele.p[h_i].poe_on = poe_st_on;
		uf_tele.p[h_i].poe_class = poe_st_class;
		uf_tele.p[h_i].poe_volt = poe_st_volt;
		uf_tele.p[h_i].poe_ma = poe_st_ma;
		return;
	}
#endif
	uf_tele.p[h_i].poe_admin = 0;
	uf_tele.p[h_i].poe_on = 0;
	uf_tele.p[h_i].poe_class = 0xff;
	uf_tele.p[h_i].poe_volt = 0;
	uf_tele.p[h_i].poe_ma = 0;
}
#endif

/* The first LLDP neighbour of each reported port, for the controller's topology */
static void tele_lldp(void)
{
	__xdata uint8_t n, k;

	memset(uf_tele.lldp, 0, sizeof(uf_tele.lldp));
	k = 0;
	for (n = 0; n < LLDP_NB_MAX && k < UF_LLDP_MAX; n++) {
		if (!lldp_nb[n].ttl)
			continue;
		for (h_i = 1; h_i <= UF_NPORTS; h_i++)
			if (log_port(h_i) == lldp_nb[n].port)
				break;
		if (h_i > UF_NPORTS)
			continue;
		for (h_b = 0; h_b < k; h_b++)
			if (uf_tele.lldp[h_b].port == h_i)
				break;
		if (h_b < k)
			continue;
		uf_tele.lldp[k].port = h_i;
		memcpy(uf_tele.lldp[k].chassis, lldp_nb[n].chassis, 6);
		uf_tele.lldp[k].id_is_mac = lldp_nb[n].port_id_mac;
		memcpy(uf_tele.lldp[k].id, lldp_nb[n].port_id, UF_LLDP_ID_LEN);
		uf_tele.lldp[k].id[UF_LLDP_ID_LEN - 1] = 0;
		k++;
	}
}

/*
 * Clients from the address table: the entries learned on a reported port
 * other than the uplink, where everything upstream would show. Each lookup
 * asks the table for the next valid entry at or after an index, so the cost
 * is per client and not per table slot. The index is kept between reports.
 */
static __xdata uint16_t mac_next, m_first, m_ent;
static __xdata uint8_t m_guard, m_port, m_up;
static __xdata struct uf_tmac * __xdata m_e;

static void tele_macs(void)
{
	uf_tele.nmacs = 0;
	m_first = 0xffff;
	m_up = uh_uplink_report();
	for (m_guard = 0; m_guard < 4 * UF_MACS_MAX && uf_tele.nmacs < UF_MACS_MAX; m_guard++) {
		reg_read_m(RTL837x_TBL_DATA_0);
		sfr_data[2] |= 0xc0;		/* method: next valid entry */
		reg_write_m(RTL837x_TBL_DATA_0);
		sfr_data[0] = (uint8_t)(mac_next >> 8) & 0xf;
		sfr_data[1] = (uint8_t)mac_next;
		sfr_data[2] = TBL_L2_UNICAST;
		sfr_data[3] = TBL_EXECUTE;
		reg_write_m(RTL837X_TBL_CTRL);
		do {
			reg_read_m(RTL837X_TBL_CTRL);
		} while (sfr_data[3] & TBL_EXECUTE);
		reg_read_m(RTL837x_TBL_DATA_0);
		m_ent = sfr_data[2] & 0x0f;
		m_ent <<= 8;
		m_ent |= sfr_data[3];
		if (m_first == 0xffff)
			m_first = m_ent;
		else if (m_ent == m_first)
			break;			/* the whole table fitted in this report */
		mac_next = m_ent + 1;
		reg_read_m(RTL837x_L2_DATA_OUT_B);
		if (!(sfr_data[0] & 0x20))
			continue;		/* not valid */
		m_e = &uf_tele.mac[uf_tele.nmacs];
		m_e->mac[0] = sfr_data[2];
		m_e->mac[1] = sfr_data[3];
		m_port = (sfr_data[0] >> 6) & 3;
		m_e->vlan[0] = sfr_data[0] & 0x0f;
		m_e->vlan[1] = sfr_data[1];
		reg_read_m(RTL837x_L2_DATA_OUT_A);
		memcpy(m_e->mac + 2, sfr_data, 4);
		reg_read_m(RTL837x_L2_DATA_OUT_C);
		if (sfr_data[1] & 1)
			continue;		/* static: our own address */
		m_port |= (sfr_data[3] & 3) << 2;
		for (h_i = 1; h_i <= UF_NPORTS; h_i++)
			if (log_port(h_i) == m_port)
				break;
		if (h_i > UF_NPORTS || h_i == m_up)
			continue;
		m_e->port = h_i;
		uf_tele.nmacs++;
	}
}

void uh_telemetry(void) __banked
{
	__xdata struct uf_tport * __xdata t;
	__xdata uint8_t code;

#if UF_POE_PORTS
	uf_tele.poe_budget = poe_budget;
#endif
	for (h_i = 0; h_i < UF_NPORTS; h_i++) {
		t = &uf_tele.p[h_i];
		h_l = log_port(h_i + 1);
		t->enabled = uf_live.nv == 0xff || (uf_live.enable & UF_PBIT(h_i));
#if UF_POE_PORTS
		tele_poe();
#endif
		if (h_l == 0xff) {
			t->up = 0;
			t->speed = 0;
			t->full_duplex = 0;
			uf_tele.forced[h_i] = 0;
			memset(t->tx_pkts, 0, 8);
			memset(t->rx_pkts, 0, 8);
			memset(t->tx_bytes, 0, 8);
			memset(t->rx_bytes, 0, 8);
			t->tx_err = t->rx_err = 0;
			memset(uf_tele.cast[h_i], 0, sizeof(uf_tele.cast[0]));
			continue;
		}
		code = link_speed_code();
		t->up = code != 0xff;
		switch (code) {
		case 0: t->speed = 10; break;
		case 1: t->speed = 100; break;
		case 2: t->speed = 1000; break;
		case 4: t->speed = 10000; break;
		case 5: t->speed = 2500; break;
		case 6: t->speed = 5000; break;
		default: t->speed = 0; break;
		}
		/* 1G and above are full duplex only; 10/100 duplex is not read, so
		 * for a forced link the setting is reported */
		uf_tele.forced[h_i] = 0;
		t->full_duplex = t->up;
		if (uf_live.nv != 0xff && (uf_live.link[h_i] & UF_LK_MASK) != UF_LK_AUTO) {
			uf_tele.forced[h_i] = 1;
			if (!(uf_live.link[h_i] & UF_LK_FULL))
				t->full_duplex = 0;
		}
		STAT_GET(STAT_COUNTER_TX_PKTS, h_l);
		stat_be64(t->tx_pkts);
		STAT_GET(STAT_COUNTER_RX_PKTS, h_l);
		stat_be64(t->rx_pkts);
		STAT_GET(STAT_RX_OCTETS, h_l);
		stat_be64(t->rx_bytes);
		STAT_GET(STAT_TX_OCTETS, h_l);
		stat_be64(t->tx_bytes);
		STAT_GET(STAT_COUNTER_ERR_PKTS, h_l);
		t->tx_err = stat32(RTL837X_STAT_V_LOW);
		t->rx_err = stat32(RTL837X_STAT_V_HIGH);
		STAT_GET(STAT_RX_MCAST, h_l);
		stat_be64(uf_tele.cast[h_i][UF_TC_RX_MCAST]);
		STAT_GET(STAT_RX_BCAST, h_l);
		stat_be64(uf_tele.cast[h_i][UF_TC_RX_BCAST]);
		STAT_GET(STAT_TX_MCAST, h_l);
		stat_be64(uf_tele.cast[h_i][UF_TC_TX_MCAST]);
		STAT_GET(STAT_TX_BCAST, h_l);
		stat_be64(uf_tele.cast[h_i][UF_TC_TX_BCAST]);
	}
	tele_lldp();
	tele_macs();
	tele_sys();
#if UF_PORT_SFP
	tele_sfp();
#endif
}

/*
 * The port reported as the uplink is the one toward the default gateway, which
 * is what the controller's topology needs. It is not always the port the
 * controller is reached through (uh_uplink, the port the guard protects): a
 * controller that is not the gateway can be behind any port.
 */
uint8_t uh_uplink_report(void) __banked
{
	if (!uplink_forced && uf_gw_port != 0xff)
		for (h_i = 1; h_i <= UF_NPORTS; h_i++)
			if (log_port(h_i) == uf_gw_port)
				return h_i;
	return uh_uplink();
}

uint8_t uh_uplink(void) __banked
{
	if (uplink_forced)
		return uplink_forced;
	if (uplink_log == 0xff)
		return 0;
	for (h_i = 1; h_i <= UF_NPORTS; h_i++)
		if (log_port(h_i) == uplink_log)
			return h_i;
	return 0;
}

/* Membership of VLAN h_vid as logical-port masks, into h_mem/h_tag */
static void vlan_read(void)
{
	vlan_get(h_vid);
	h_m = ((uint32_t)sfr_data[0] << 24) | ((uint32_t)sfr_data[1] << 16) | ((uint16_t)sfr_data[2] << 8) | sfr_data[3];
	h_mem = (uint16_t)h_m & 0x3ff;
	h_tag = h_mem & ~((uint16_t)(h_m >> 10) & 0x3ff);
}

/* Logical mask of the ports the controller manages */
static uint16_t copper_mask(void)
{
	__xdata uint16_t m = 0;

	for (h_i = 1; h_i <= UF_NPORTS; h_i++) {
		h_b = log_port(h_i);
		if (h_b != 0xff)
			m |= (uint16_t)1 << h_b;
	}
	return m;
}

/* UniFi port mask to logical port mask */
static uint16_t to_logical(__xdata uf_pmask_t mask)
{
	__xdata uint16_t m = 0;

	for (h_i = 0; h_i < UF_NPORTS; h_i++) {
		h_b = log_port(h_i + 1);
		if ((mask & UF_PBIT(h_i)) && h_b != 0xff)
			m |= (uint16_t)1 << h_b;
	}
	return m;
}

/*
 * Writes VLAN h_vid with the managed ports' membership given in UniFi masks,
 * keeping every other port's current membership (CPU, unmanaged SFP+). An empty result deletes
 * the VLAN, except VLAN 1.
 */
static void vlan_write(__xdata uf_pmask_t member, __xdata uf_pmask_t tagged)
{
	__xdata uint16_t cu = copper_mask();

	vlan_read();
	h_keep_mem = h_mem & ~cu & ~((uint16_t)1 << CPU_LOGICAL_PORT);
	h_keep_tag = h_tag & ~cu & ~((uint16_t)1 << CPU_LOGICAL_PORT);
	vlan_settings.vlan = h_vid;
	vlan_settings.members = h_keep_mem | to_logical(member);
	vlan_settings.tagged = h_keep_tag | to_logical(tagged);
	if (!vlan_settings.members && h_vid != 1)
		vlan_delete(h_vid);
	else
		vlan_create();
}

static uint8_t vlan_check(__xdata uf_pmask_t member, __xdata uf_pmask_t tagged)
{
	__xdata uint16_t cu = copper_mask();

	vlan_read();
	return (h_mem & cu) == to_logical(member) && (h_tag & cu) == to_logical(tagged);
}

static uint8_t in_plan(void)
{
	for (h_b = 0; h_b < uf_plan.nv; h_b++)
		if (uf_plan.vid[h_b] == h_vid)
			return 1;
	return 0;
}

/* Largest frame without jumbo frames: 1518 bytes and room for two VLAN tags and more */
#define FRAME_STD	1536
#define FRAME_MAX	0x3fff
/* The frame length register, laid out as the "mtu" command writes it */
#define LEN_B0(l)	(((l) >> 10) & 0xf)
#define LEN_B1(l)	(((l) >> 2) & 0xff)
#define LEN_B2(l)	((((l) & 0x3) << 6) | (((l) >> 8) & 0x3f))
#define LEN_B3(l)	((l) & 0xff)

static __xdata uint8_t h_want, h_have, h_chg;

/* Settings that are not per VLAN or port. Only changes reach the hardware, so
 * what the startup configuration set up stays until the controller differs. */
static void apply_misc(void)
{
	static __xdata uint8_t first;

	first = uf_live.nv == 0xff;
	h_chg = first;
	if (uf_plan.m.jumbo != uf_live.m.jumbo)
		h_chg = 1;
	if (h_chg) {
		for (h_i = 0; h_i < UF_NPORTS; h_i++) {
			h_l = log_port(h_i + 1);
			if (h_l == 0xff)
				continue;
			if (uf_plan.m.jumbo) {
				sfr_data[0] = LEN_B0(FRAME_MAX);
				sfr_data[1] = LEN_B1(FRAME_MAX);
				sfr_data[2] = LEN_B2(FRAME_MAX);
				sfr_data[3] = LEN_B3(FRAME_MAX);
			} else {
				sfr_data[0] = LEN_B0(FRAME_STD);
				sfr_data[1] = LEN_B1(FRAME_STD);
				sfr_data[2] = LEN_B2(FRAME_STD);
				sfr_data[3] = LEN_B3(FRAME_STD);
			}
			reg_write_m(RTL8373_REG_MAC_L2_PORT_MAX_LEN + ((uint16_t)h_l << 8));
		}
	}
	h_chg = first;
	if (uf_plan.m.stp != uf_live.m.stp)
		h_chg = 1;
	if (uf_plan.m.stp_prio != uf_live.m.stp_prio)
		h_chg = 1;
	if (uf_plan.m.stp == UF_STP_UNSET)
		h_chg = 0;
	if (h_chg) {
		if (uf_plan.m.stp == UF_STP_OFF) {
			if (stp_enabled) {
				stp_off();
				stp_enabled = 0;
			}
		} else {
			stp_rstp = 0;
			if (uf_plan.m.stp == UF_STP_RSTP)
				stp_rstp = 1;
			stp_prio = uf_plan.m.stp_prio;
			if (stp_enabled) {
				stp_prio_apply();
			} else {
				stp_enabled = 1;
				stp_setup();
			}
		}
	}
	/* Ports taken out of the spanning tree forward as if it were off */
	for (h_i = 0; h_i < UF_NPORTS; h_i++) {
		h_l = log_port(h_i + 1);
		if (h_l == 0xff)
			continue;
		h_want = (uf_plan.stp_off & UF_PBIT(h_i)) ? 0 : STP_PF_ENABLED;
		if ((stp_pflags[h_l] & STP_PF_ENABLED) == h_want)
			continue;
		if (first && h_want)
			continue;	/* off by the startup configuration: not ours to turn on */
		stp_pflags[h_l] ^= STP_PF_ENABLED;
		stp_pflags[h_l] &= ~STP_PF_TRIPPED;
		if (stp_enabled)
			stp_port_admin(h_l);
	}
	if (uf_plan.m.syslog_on) {
		h_chg = first;
		if (!uf_live.m.syslog_on)
			h_chg = 1;
		if (memcmp(uf_plan.m.syslog_ip, uf_live.m.syslog_ip, 4))
			h_chg = 1;
		if (uf_plan.m.syslog_port != uf_live.m.syslog_port)
			h_chg = 1;
		if (h_chg) {
			if (syslog_state.enabled)
				syslog_stop();
			memcpy(syslog_state.server_ip, uf_plan.m.syslog_ip, 4);
			syslog_state.server_port = uf_plan.m.syslog_port;
			syslog_start();
		}
	} else if (!first) {
		if (uf_live.m.syslog_on)
			syslog_stop();
	}
	if (uf_plan.m.has_tz) {
		ntp_state.offset = uf_plan.m.tz_min;
		ntp_state.dst = uf_plan.m.tz_dst;
	}
	if (uf_plan.m.ntp[0]) {
		for (h_i = 0; uf_plan.m.ntp[h_i] && uf_plan.m.ntp[h_i] == uf_live.m.ntp[h_i]; h_i++)
			;
		h_chg = first;
		if (uf_plan.m.ntp[h_i] != uf_live.m.ntp[h_i])
			h_chg = 1;
		if (h_chg) {
			memcpy(ntp_state.server, uf_plan.m.ntp, UF_NTP_LEN);
			ntp_state.server[UF_NTP_LEN - 1] = 0;
			ntp_start();
		}
	} else if (!first) {
		if (uf_live.m.ntp[0])
			ntp_stop();
	}
}

/* BPDU guard and edge of each port, when the controller sent them. Only a
 * change reaches the spanning tree. Root guard is left as the startup
 * configuration has it. */
static void apply_stp_ports(void)
{
	for (h_i = 0; h_i < UF_NPORTS; h_i++) {
		h_l = log_port(h_i + 1);
		if (h_l == 0xff)
			continue;
		h_want = uf_plan.link[h_i] & UF_PS_MASK;
		if (!(h_want & UF_PS_SET))
			continue;
		if (uf_live.nv != 0xff) {
			h_have = uf_live.link[h_i] & UF_PS_MASK;
			if (h_have == h_want)
				continue;
		}
		h_have = stp_pflags[h_l] & ~(STP_PF_ADMEDGE | STP_PF_AUTOEDGE | STP_PF_OPEREDGE | STP_PF_BPDUGUARD);
		if (h_want & UF_PS_EDGE)
			h_have |= STP_PF_ADMEDGE | STP_PF_OPEREDGE;
		if (h_want & UF_PS_AUTOEDGE)
			h_have |= STP_PF_AUTOEDGE;
		h_chg = 0;
		if (h_want & UF_PS_BPDU_GUARD) {
			h_have |= STP_PF_BPDUGUARD;
		} else if (h_have & STP_PF_TRIPPED) {
			/* the guard had switched the port off: without it the port runs again */
			h_have &= ~STP_PF_TRIPPED;
			h_chg = 1;
		}
		stp_pflags[h_l] = h_have;
		if (h_chg && stp_enabled)
			stp_port_admin(h_l);
	}
}

static __xdata uint16_t h_iso, h_all, h_st;
/* A rate for the bandwidth and storm functions. Built and tested a byte at a
 * time (low byte first): 32-bit expressions cost internal RAM. */
static __xdata uint32_t h_rate;
#define RATE_B	((__xdata uint8_t *)&h_rate)
static __xdata uint8_t h_t, h_k, h_first;

/* One storm limit of logical port h_l: hardware type h_k, UF_ST_* value h_st */
static void storm_apply(void)
{
	if (!h_st) {
		storm_off(h_l, h_k);
		return;
	}
	RATE_B[0] = (uint8_t)h_st;
	RATE_B[1] = (uint8_t)(h_st >> 8);
	RATE_B[2] = RATE_B[3] = 0;
	if (h_st & UF_ST_BIG) {
		h_st &= 0x7fff;		/* the rate / 64 */
		RATE_B[0] = (uint8_t)(h_st << 6);
		RATE_B[1] = (uint8_t)(h_st >> 2);
		RATE_B[2] = (uint8_t)(h_st >> 10);
	}
	if (RATE_B[2] > 0x0f) {		/* a meter counts to 0xfffff */
		RATE_B[2] = 0x0f;
		RATE_B[1] = RATE_B[0] = 0xff;
	}
	storm_set(h_l, h_k, h_rate, 1);
}

/*
 * Isolation, egress limit and storm control. As in apply_misc() only changes
 * reach the hardware, and the first apply of a boot only sets what the
 * controller has switched on.
 */
static void apply_limits(void)
{
	h_first = uf_live.nv == 0xff;

	/* An isolated port reaches every port that is not isolated, and itself */
	h_chg = 0;
	if (h_first) {
		if (uf_plan.isolated)
			h_chg = 1;
	} else if (uf_plan.isolated != uf_live.isolated) {
		h_chg = 1;
	}
	if (h_chg) {
		h_iso = to_logical(uf_plan.isolated);
		h_all = PMASK_CPU;
		for (h_b = MACHINE_MIN_PORT; h_b <= MACHINE_MAX_PORT; h_b++)
			h_all |= (uint16_t)1 << h_b;
		for (h_t = 0; h_t < UF_NPORTS; h_t++) {
			h_l = log_port(h_t + 1);
			if (h_l == 0xff)
				continue;
			h_mem = h_all;
			if (uf_plan.isolated & UF_PBIT(h_t)) {
				h_mem &= ~h_iso;
				h_mem |= (uint16_t)1 << h_l;
			}
			port_isolate(h_l, h_mem);
		}
	}

	for (h_t = 0; h_t < UF_NPORTS; h_t++) {
		h_l = log_port(h_t + 1);
		if (h_l == 0xff)
			continue;
		RATE_B[0] = uf_plan.egress[h_t][2];
		RATE_B[1] = uf_plan.egress[h_t][1];
		RATE_B[2] = uf_plan.egress[h_t][0];
		RATE_B[3] = 0;
		h_k = RATE_B[0] | RATE_B[1] | RATE_B[2];	/* a limit is set */
		h_chg = 0;
		if (h_first) {
			if (h_k)
				h_chg = 1;
		} else if (memcmp(uf_plan.egress[h_t], uf_live.egress[h_t], 3)) {
			h_chg = 1;
		}
		if (h_chg) {
			if (h_k)
				bandwidth_egress_set(h_l, h_rate);
			else
				bandwidth_egress_disable(h_l);
		}
		/* UniFi's multicast limit covers the groups IGMP snooping knows
		 * (hardware type 1) and all other multicast (type 3) */
		for (h_i = 0; h_i < UF_ST_N; h_i++) {
			h_st = uf_plan.storm[h_t][h_i];
			h_chg = 0;
			if (h_first) {
				if (h_st)
					h_chg = 1;
			} else if (h_st != uf_live.storm[h_t][h_i]) {
				h_chg = 1;
			}
			if (!h_chg)
				continue;
			h_k = h_i;
			storm_apply();
			if (h_i == UF_ST_MCAST) {
				h_st = uf_plan.storm[h_t][h_i];	/* storm_apply() changes it */
				h_k = 3;
				storm_apply();
			}
		}
	}
}

/* Port mirroring. Like the other settings: only a change reaches the
 * hardware, and the first apply of a boot only sets what the controller has
 * switched on. A port without hardware on either side means no mirroring. */
static void apply_mirror(void)
{
	h_chg = 0;
	if (uf_live.nv == 0xff) {
		if (uf_plan.mirror_dst)
			h_chg = 1;
	} else if (uf_plan.mirror_dst != uf_live.mirror_dst || uf_plan.mirror_src != uf_live.mirror_src) {
		h_chg = 1;
	}
	if (!h_chg)
		return;
	h_l = h_b = 0xff;
	if (uf_plan.mirror_dst) {
		h_l = log_port(uf_plan.mirror_dst);
		h_b = log_port(uf_plan.mirror_src);
	}
	if (h_l == 0xff || h_b == 0xff) {
		port_mirror_del();
		return;
	}
	h_mem = (uint16_t)1 << h_b;
	port_mirror_set(h_l, h_mem, h_mem);
}

/* The loop variables of uh_apply(). File variables: as locals the compiler
 * keeps them in registers and saves them in internal RAM across the calls. */
static __xdata uint8_t ap_i;
static __xdata uf_pmask_t ap_bit;
static __xdata uint16_t ap_t0;

/*
 * The management VLAN and the address of the switch.
 *
 * VLAN 1 and DHCP in a plan mean "nothing set by the controller": the
 * startup configuration decides then. So what the firmware had is saved
 * when the controller first moves away from it, and put back when the plan
 * returns to VLAN 1 or to DHCP, also by a rollback or a forget. For a DHCP
 * client that is its static fallback address, which dhcp_start() would
 * otherwise take from the address the controller had set.
 *
 * Runs after the VLAN table is written and read back. After a change of
 * the management VLAN a DHCP lease is asked for again, in the new VLAN.
 */
static __xdata uint8_t nb_vlan_saved, nb_ip_saved, nb_dhcp;
static __xdata uint16_t nb_vlan;
static __xdata uint8_t nb_ip[4], nb_mask[4], nb_gw[4], nb_dns[8];

static void apply_net(void)
{
	static __xdata uint8_t moved;

	h_chg = 0;
	h_vid = management_vlan;
	if (uf_plan.mgmt_vlan != 1) {
		if (!nb_vlan_saved) {
			nb_vlan = management_vlan;
			nb_vlan_saved = 1;
		}
		h_vid = uf_plan.mgmt_vlan;
	} else if (nb_vlan_saved) {
		nb_vlan_saved = 0;
		h_vid = nb_vlan;
	}
	moved = 0;
	if (h_vid != management_vlan) {
		port_l2_static_mgmt(uip_ethaddr.addr, management_vlan, true);
		management_vlan = h_vid;
		port_l2_static_mgmt(uip_ethaddr.addr, management_vlan, false);
		moved = 1;
	}
	if (uf_plan.net.fixed) {
		/* uf_live has no address before the first apply of a boot */
		if (!memcmp(&uf_plan.net, &uf_live.net, sizeof(uf_plan.net)))
			return;
		if (!nb_ip_saved) {
			nb_ip_saved = 1;
			nb_dhcp = dhcp_state.state != DHCP_OFF;
			memset(nb_ip, 0, 4);
			memset(nb_mask, 0, 4);
			memset(nb_gw, 0, 4);
			if (!nb_dhcp) {
				memcpy(nb_ip, (__xdata void *)uip_hostaddr, 4);
				memcpy(nb_mask, (__xdata void *)uip_netmask, 4);
				memcpy(nb_gw, (__xdata void *)uip_draddr, 4);
			} else if (dhcp_state.fb_valid) {
				memcpy(nb_ip, dhcp_state.fb_ip, 4);
				memcpy(nb_mask, dhcp_state.fb_mask, 4);
				memcpy(nb_gw, dhcp_state.fb_gw, 4);
			}
			memcpy(nb_dns, dns_state.server, sizeof(nb_dns));
		}
		if (dhcp_state.state != DHCP_OFF)
			dhcp_stop();
		memcpy((__xdata void *)uip_hostaddr, uf_plan.net.ip, 4);
		memcpy((__xdata void *)uip_netmask, uf_plan.net.mask, 4);
		memcpy((__xdata void *)uip_draddr, uf_plan.net.gw, 4);
		memcpy(dns_state.server, uf_plan.net.dns, sizeof(uf_plan.net.dns));
		return;
	}
	if (nb_ip_saved) {
		nb_ip_saved = 0;
		memcpy((__xdata void *)uip_hostaddr, nb_ip, 4);
		memcpy((__xdata void *)uip_netmask, nb_mask, 4);
		memcpy((__xdata void *)uip_draddr, nb_gw, 4);
		memcpy(dns_state.server, nb_dns, sizeof(nb_dns));
		if (nb_dhcp)
			dhcp_start();
		return;
	}
	if (moved && dhcp_state.state != DHCP_OFF)
		dhcp_start();
}

uint8_t uh_apply(void) __banked
{
	ap_t0 = ticks16();

	/* 1. VLANs in the plan */
	for (ap_i = 0; ap_i < uf_plan.nv; ap_i++) {
		h_vid = uf_plan.vid[ap_i];
		vlan_write(uf_plan.member[ap_i], uf_plan.tagged[ap_i]);
	}
	/* 2. Copper membership of VLANs no longer in the plan. Before the first
	 * apply of a boot every VLAN is checked, later only the ones applied last. */
	if (uf_live.nv == 0xff) {
		for (h_vid = 1; h_vid < 4095; h_vid++) {
			if (in_plan())
				continue;
			vlan_read();
			if (h_mem & copper_mask())
				vlan_write(0, 0);
		}
	} else {
		for (ap_i = 0; ap_i < uf_live.nv; ap_i++) {
			h_vid = uf_live.vid[ap_i];
			if (!in_plan())
				vlan_write(0, 0);
		}
	}
	/* 3. Port settings */
	for (ap_i = 0; ap_i < UF_NPORTS; ap_i++) {
		ap_bit = UF_PBIT(ap_i);
		h_l = log_port(ap_i + 1);
		if (h_l == 0xff)
			continue;
		port_pvid_set(h_l, uf_plan.pvid[ap_i]);
		if (uf_plan.has_name & ap_bit) {
			memcpy(port_names[h_l], uf_plan.name[ap_i], PORT_NAME_SIZE);
			port_names[h_l][PORT_NAME_SIZE - 1] = 0;
		}
		/* An SFP+ port has no copper PHY to switch off */
		if (port_to_sds_usage(h_l) == SDS_SFP)
			continue;
		/* Only touch the PHY on a change: forcing autoneg again drops the link */
		h_want = uf_plan.link[ap_i] & UF_LK_MASK;
		if (!(uf_plan.enable & ap_bit))
			h_want = PHY_OFF;
		h_have = UF_LK_AUTO;
		if (uf_live.nv != 0xff) {
			h_have = uf_live.link[ap_i] & UF_LK_MASK;
			if (!(uf_live.enable & ap_bit))
				h_have = PHY_OFF;
		}
		if (h_want != h_have) {
			phy_settings.port = h_l;
			phy_settings.duplex = PHY_DUPLEX_BOTH;
			if (h_want == PHY_OFF) {
				phy_settings.speed = PHY_OFF;
			} else if (h_want == UF_LK_AUTO) {
				phy_settings.speed = PHY_SPEED_AUTO;
			} else {
				phy_settings.duplex = PHY_DUPLEX_HALF;
				if (h_want & UF_LK_FULL)
					phy_settings.duplex = PHY_DUPLEX_FULL;
				h_want &= ~UF_LK_FULL;
				phy_settings.speed = PHY_SPEED_1G;
				if (h_want == UF_LK_10)
					phy_settings.speed = PHY_SPEED_10M;
				else if (h_want == UF_LK_100)
					phy_settings.speed = PHY_SPEED_100M;
			}
			phy_set_speed();
		}
	}
	apply_misc();
	apply_stp_ports();
	apply_limits();
	apply_mirror();
#if UF_POE_PORTS && defined(POE_PRESENT)
	/* PoE: every port is on after boot; only changes go to the controller chip */
	for (ap_i = 0; ap_i < UF_POE_PORTS; ap_i++) {
		ap_bit = UF_PBIT(ap_i);
		h_mem = uf_plan.poe_off & ap_bit;
		h_tag = 0;
		if (uf_live.nv != 0xff)
			h_tag = uf_live.poe_off & ap_bit;
		if (h_mem != h_tag) {
			h_want = 1;
			if (h_mem)
				h_want = 0;
			poe_port_set(ap_i, h_want);
		}
	}
#endif
	/* 4. Read back */
	for (ap_i = 0; ap_i < uf_plan.nv; ap_i++) {
		h_vid = uf_plan.vid[ap_i];
		if (!vlan_check(uf_plan.member[ap_i], uf_plan.tagged[ap_i]))
			return UF_AE_VERIFY;
	}
	for (ap_i = 0; ap_i < UF_NPORTS; ap_i++) {
		h_l = log_port(ap_i + 1);
		if (h_l != 0xff && port_pvid_get(h_l) != uf_plan.pvid[ap_i])
			return UF_AE_VERIFY;
	}
	/* Last, and not at all when the read-back failed: this can move the
	 * switch out of reach, and only an applied plan is taken back */
	apply_net();
	ap_t0 = ticks16() - ap_t0;
	if (ap_t0 > uf_t_apply_max)
		uf_t_apply_max = ap_t0;
	return UF_AE_NONE;
}

void uh_reboot(void) __banked
{
	reboot_due = 1;
	reboot_t = ticks16();
}

/* All LED outputs are switched off and on again twice a second */
void uh_locate(__xdata uint8_t on) __banked
{
	if (on && !locating) {
		reg_read_m(RTL837X_REG_LED_GLB_IO_EN);
		memcpy(locate_reg, sfr_data, 4);
		locate_t = ticks16();
		locate_dark = 0;
	} else if (!on && locating) {
		memcpy(sfr_data, locate_reg, 4);
		reg_write_m(RTL837X_REG_LED_GLB_IO_EN);
	}
	locating = on;
}

void uh_poe_cycle(__xdata uint8_t p) __banked
{
#if UF_POE_PORTS && defined(POE_PRESENT)
	if (!p || p > UF_POE_PORTS || (uf_live.nv != 0xff && (uf_live.poe_off & UF_PBIT(p - 1))))
		return;
	poe_port_set(p - 1, 0);
	cycle_mask |= UF_PBIT(p - 1);
	cycle_t = ticks16();
#else
	p;
#endif
}

/* The delayed part of the controller commands */
static void cmd_poll(void)
{
	/* A second for the connection to close and the log line to leave */
	if (reboot_due && (uint16_t)(ticks16() - reboot_t) >= 200) {
		REG_SET(RTL837X_REG_RESET, 1);
		while (1)
			;
	}
	if (locating && (uint16_t)(ticks16() - locate_t) >= 100) {
		locate_t = ticks16();
		locate_dark = !locate_dark;
		if (locate_dark)
			sfr_data[0] = sfr_data[1] = sfr_data[2] = sfr_data[3] = 0;
		else
			memcpy(sfr_data, locate_reg, 4);
		reg_write_m(RTL837X_REG_LED_GLB_IO_EN);
	}
#if UF_POE_PORTS && defined(POE_PRESENT)
	if (cycle_mask && (uint16_t)(ticks16() - cycle_t) >= 600) {
		for (h_i = 0; h_i < UF_POE_PORTS; h_i++)
			if ((cycle_mask & UF_PBIT(h_i)) && !(uf_live.nv != 0xff && (uf_live.poe_off & UF_PBIT(h_i))))
				poe_port_set(h_i, 1);
		cycle_mask = 0;
	}
#endif
}

uint8_t uh_tcp_open(__xdata const uint8_t * __xdata ip, __xdata uint16_t port) __banked
{
	__xdata uip_ipaddr_t a;

	uip_ipaddr(&a, ip[0], ip[1], ip[2], ip[3]);
	uf_conn = uip_connect(&a, HTONS(port));
	return uf_conn != 0;
}

void uh_udp_discovery(void) __banked
{
	disc_pending = 1;
}

/* Called by the uIP dispatcher for every connection that is not httpd's */
static void send_next(void)
{
	__xdata uint16_t n = uf_xfer_next(uip_mss());

	if (n)
		uip_send(uf_xfer.buf + uf_xfer.acked, n);
}

static void finish(__xdata uint8_t result)
{
	__xdata uint16_t t0;

	uf_conn = 0;
	t0 = ticks16();
	uf_agent_done(result);
	t0 = ticks16() - t0;
	uf_t_last_open = t0;
	if (t0 > uf_t_open_max)
		uf_t_open_max = t0;
}

void uf_tcp_appcall(void) __banked
{
	__xdata uint8_t st;

	if (uip_conn != uf_conn || !uf_conn) {
		/* A connection we already finished with */
		if (!uip_closed() && !uip_aborted() && !uip_timedout())
			uip_abort();
		return;
	}
	if (uip_aborted() || uip_timedout()) {
		finish(UF_XR_ABORT);
		return;
	}
	if (uip_acked())
		uf_xfer_acked();
	if (uip_newdata()) {
		if (uf_rx_port < 10)
			uplink_log = uf_rx_port;
		st = uf_agent_rx(uip_appdata, uip_len);
		if (st == UF_RS_DONE || st == UF_RS_ERROR) {
			uip_close();
			finish(st == UF_RS_DONE ? UF_XR_OK : UF_XR_ABORT);
			return;
		}
	}
	if (uip_closed()) {
		st = uf_resp_closed();
		finish(st == UF_RS_DONE ? UF_XR_OK : UF_XR_ABORT);
		return;
	}
	if (uip_rexmit()) {
		st = 0;
		if (uf_xfer_rexmit())
			uip_send(uf_xfer.buf + uf_xfer.acked, uf_xfer_rexmit());
		return;
	}
	if (uip_poll() && uf_agent_expired()) {
		uip_abort();
		finish(UF_XR_ABORT);
		return;
	}
	if (uip_connected() || uip_acked() || uip_poll())
		send_next();
}

void uf_udp_appcall(void) __banked
{
	__xdata uint16_t n;

	if (uip_udp_conn != uf_udp || !uip_poll() || !disc_pending)
		return;
	disc_pending = 0;
	uf_self.disc_seq++;
	n = uf_disc_build(uip_appdata);
	uip_udp_send(n);
}

static void copy_hostname(void)
{
	for (h_i = 0; h_i < UF_NAME_LEN - 1 && h_i < 23 && hostname[h_i]; h_i++)
		uf_self.hostname[h_i] = hostname[h_i];
	uf_self.hostname[h_i] = 0;
}

static void start(void)
{
	__xdata uip_ipaddr_t bcast;

	if (!g_started) {
		uip_ipaddr(&bcast, 255, 255, 255, 255);
		uf_udp = uip_udp_new(&bcast, HTONS(DISC_PORT));
		if (uf_udp)
			uip_udp_bind(uf_udp, HTONS(DISC_PORT));
		uf_agent_init(uip_ethaddr.addr, ctrl_ip, ctrl_port);
		g_started = 1;
	}
	uf_agent.enabled = 1;
}

/* The startup configuration has run. A "unifi" line in it does not start
 * the agent: the stored plan must be applied after the last of its lines,
 * or a later "ip" or "vlan" line would undo the address the plan sets. */
static __xdata uint8_t g_booted;

static void cli_start(void)
{
	if (g_booted)
		start();
}

void uf_glue_autostart(void) __banked
{
	g_booted = 1;
	if (!g_started && !cfg_off)
		start();
}

uint8_t uf_is_adopted(void) __banked
{
	return g_started && (uf_state.flags & UF_SF_ADOPTED);
}

void uf_factory_reset(void) __banked
{
	uf_store_load();
	uf_state.flags = 0;
	memset(uf_state.authkey, 0, 16);
	memset(uf_state.ctrl_ip, 0, 4);
	uf_state.cfgversion[0] = 0;
	uf_state.fwver[0] = 0;
	print_string(uf_store_commit() ? "UniFi adoption cleared\n" : "UniFi adoption could not be cleared\n");
}

/* A controller address from DHCP option 43 of the current lease */
static uint8_t dhcp_ctrl(void)
{
	return dhcp_state.state == DHCP_LEASING
	       && (uf_dhcp_ctrl[0] | uf_dhcp_ctrl[1] | uf_dhcp_ctrl[2] | uf_dhcp_ctrl[3]);
}

/*
 * An adopted switch that lost its controller looks for it. The controller
 * moves a UniFi device with SSH, which this firmware does not have. Each
 * round tries these addresses, one inform each:
 *   0  who tried SSH on this switch meanwhile (the controller does, when it
 *      hears the discovery packets of a device that does not inform)
 *   1  DHCP option 43 of the lease
 *   2  the name "unifi"
 *   3  the address of a "unifi controller" line
 *   4  the default gateway
 * The agent keeps an address only after an authenticated answer.
 */
#define FIND_STEPS	5
#define FIND_PAUSE	60	/* seconds between rounds */
#define NTP_PHASE_IDLE	0	/* NTP_IDLE of ntp.c: NTP does not wait for the DNS client */

__xdata uint8_t uf_find_on;
__xdata uint8_t uf_ssh_ip[4];
static __xdata uint8_t find_step, find_dns, find_ip[4], find_ssh[4];
static __xdata uint32_t find_next;

static void find_ctrl(void)
{
	if (uf_agent.lost < UF_LOST_TRIES || !(uf_state.flags & UF_SF_ADOPTED)) {
		if (uf_find_on) {
			uf_find_on = 0;
			find_step = 0;
			find_dns = 0;
			memset(uf_ssh_ip, 0, 4);
			memset(find_ssh, 0, 4);
		}
		return;
	}
	uf_find_on = 1;
	/* a new address tried SSH: do not wait for the next round */
	if (memcmp(find_ssh, uf_ssh_ip, 4)) {
		memcpy(find_ssh, uf_ssh_ip, 4);
		find_step = 0;
		find_dns = 0;
		find_next = uh_uptime();
	}
	if (!uf_agent_lost() || (int32_t)(uh_uptime() - find_next) < 0)
		return;
	memset(find_ip, 0, 4);
	switch (find_step) {
	case 0:
		memcpy(find_ip, uf_ssh_ip, 4);
		break;
	case 1:
		if (dhcp_ctrl())
			memcpy(find_ip, uf_dhcp_ctrl, 4);
		break;
	case 2:
		if (dns_state.status == DNS_PENDING)
			return;
		if (!find_dns) {
			if (ntp_state.phase != NTP_PHASE_IDLE)
				return;
			strcpy(dns_state.name, "unifi");
			dns_state.verbose = 0;
			dns_lookup();
			find_dns = 1;
			return;
		}
		find_dns = 0;
		/* another lookup can have come between: then the name is not ours */
		if (dns_state.status == DNS_DONE && !strcmp(dns_state.name, "unifi"))
			memcpy(find_ip, dns_state.addr, 4);
		break;
	case 3:
		if (!ctrl_auto)
			memcpy(find_ip, ctrl_ip, 4);
		break;
	default:
		memcpy(find_ip, (__xdata void *)uip_draddr, 4);
		break;
	}
	if (++find_step >= FIND_STEPS) {
		find_step = 0;
		find_next = uh_uptime() + FIND_PAUSE;
	}
	uf_agent_try(find_ip);
}

void uf_glue_poll(void) __banked
{
	__xdata uint16_t t0;

	cmd_poll();
	if (!g_started || !uf_agent.enabled)
		return;
	copy_hostname();
	if (ctrl_auto && !(uf_state.flags & UF_SF_ADOPTED)) {
		if (dhcp_ctrl())
			memcpy(uf_state.ctrl_ip, uf_dhcp_ctrl, 4);
		else
			memcpy(uf_state.ctrl_ip, (__xdata void *)uip_draddr, 4);
		uf_state.ctrl_port = 8080;
	}
	find_ctrl();
	t0 = ticks16();
	uf_agent_poll();
	t0 = ticks16() - t0;
	if (t0 > uf_t_build_max)
		uf_t_build_max = t0;
}

/* ---- CLI: unifi [status|controller <ip> [port]|on|off|forget|uplink <port|auto>] ---- */

static uint8_t word_is(__xdata uint8_t w, __code const char * __xdata s)
{
	__xdata uint8_t * __xdata p;

	if (w >= cmd_words_len)
		return 0;
	p = cmd_buffer + cmd_words_b[w];
	while (*s && *p == (uint8_t)*s) {
		p++;
		s++;
	}
	return !*s && (*p == 0 || *p == ' ');
}

/* Decimal at word w, 0xffff when missing or bad */
static uint16_t word_num(__xdata uint8_t w)
{
	__xdata uint8_t * __xdata p;
	__xdata uint16_t v = 0;

	if (w >= cmd_words_len)
		return 0xffff;
	p = cmd_buffer + cmd_words_b[w];
	if (*p < '0' || *p > '9')
		return 0xffff;
	while (*p >= '0' && *p <= '9') {
		if (v > 6553)
			return 0xffff;
		v = v * 10 + (*p++ - '0');
	}
	return v;
}

static uint8_t word_ip(__xdata uint8_t w, __xdata uint8_t * __xdata ip)
{
	__xdata uint8_t * __xdata p;
	__xdata uint16_t v;

	if (w >= cmd_words_len)
		return 0;
	p = cmd_buffer + cmd_words_b[w];
	for (h_i = 0; h_i < 4; h_i++) {
		v = 0;
		if (*p < '0' || *p > '9')
			return 0;
		while (*p >= '0' && *p <= '9' && v < 256)
			v = v * 10 + (*p++ - '0');
		if (v > 255 || (h_i < 3 && *p++ != '.'))
			return 0;
		ip[h_i] = (uint8_t)v;
	}
	return *p == 0 || *p == ' ';
}

static void print_ip4(__xdata const uint8_t * __xdata ip)
{
	for (h_i = 0; h_i < 4; h_i++) {
		if (h_i)
			write_char('.');
		itoa(ip[h_i]);
	}
}

static void status(void)
{
	print_string("UniFi agent: ");
	print_string(!g_started ? "not configured" : (uf_agent.enabled ? "on" : "off"));
	print_string("\n Controller: ");
	print_ip4(g_started ? uf_state.ctrl_ip : ctrl_ip);
	write_char(':');
	itoa_short(g_started ? uf_state.ctrl_port : ctrl_port);
	if (ctrl_auto && !(uf_state.flags & UF_SF_ADOPTED))
		print_string(dhcp_ctrl() ? " (DHCP option 43)" : " (gateway)");
	print_string("\n Adopted: ");
	print_string(uf_state.flags & UF_SF_ADOPTED ? "yes" : "no");
	print_string(uf_state.flags & UF_SF_GCM ? " (AES-GCM)" : "");
	print_string("\n cfgversion: ");
	if (uf_self.cfgversion[0])
		print_string_x(uf_self.cfgversion);
	else
		write_char('?');
	print_string("\n Uplink port: ");
	itoa(uh_uplink_report());
	print_string(uplink_forced ? " (set)" : (uf_gw_port != 0xff ? " (gateway)" : " (controller)"));
#if UF_POE_PORTS
	print_string("\n PoE budget reported: ");
	itoa_short(poe_budget);
	print_string(" W");
#endif
	print_string("\n Guarded port: ");
	itoa(uh_uplink());
	print_string("\n Informs/ok/fail: ");
	itoa_short(uf_agent.n_inform); write_char('/');
	itoa_short(uf_agent.n_ok); write_char('/');
	itoa_short(uf_agent.n_fail);
	print_string("\n Auth failures: ");
	itoa_short(uf_agent.n_auth_fail);
	print_string(" last reason ");
	itoa(uf_agent.last_terr);
	print_string("\n Last HTTP status: ");
	itoa_short(uf_agent.last_status);
	print_string(" interval: ");
	itoa_short(uf_agent.interval);
	print_string("\n Largest response: ");
	itoa_short(uf_agent.max_resp);
	print_string(" of ");
	itoa_short(UF_RX_SIZE);
	print_string(", oversize: ");
	itoa_short(uf_agent.n_oversize);
	print_string("\n Config on trial: ");
	print_string(uf_agent.trial ? "yes" : "no");
	print_string(", went back to the earlier config: ");
	itoa(uf_agent.n_rollback);
	print_string("\n Controller lost: ");
	print_string(uf_find_on ? "yes, SSH tried from " : "no");
	if (uf_find_on)
		print_ip4(uf_ssh_ip);
	print_string(", found at another address: ");
	itoa(uf_agent.n_found);
	print_string("\n Config error: ");
	itoa(uf_agent.last_cfg_err);
	print_string(" apply error: ");
	itoa(uf_agent.last_apply_err);
	print_string("\n Unhandled keys:");
	for (h_i = 0; h_i < uf_sys.n_unknown; h_i++) {
		write_char(' ');
		print_string_x(uf_sys.unknown[h_i]);
	}
	print_string("\n Store slot: ");
	itoa(uf_store_slot);
	print_string(" seq ");
	print_long(uf_state.seq);
	print_string(uf_store_foreign ? " WRITES DISABLED (foreign data)" : "");
	print_string("\n Max ticks (5 ms) inform cycle/response/apply: ");
	itoa_short(uf_t_build_max); write_char('/');
	itoa_short(uf_t_open_max); write_char('/');
	itoa_short(uf_t_apply_max);
	write_char('\n');
}

/*
 * GET /unifi.json for the dashboard card. A polled status that does not touch
 * the command history, which is why the "unifi status" command is not used.
 * {"agent":"on|off|none","adopted":b,"gcm":b,"controller":"ip:port","cfg":"..",
 *  "inform":{"n","ok","fail"},"auth_fail","http","interval","trial":b,"rollbacks"}
 */
extern __xdata uint8_t outbuf[];	/* the HTTP response under construction */
extern __xdata uint16_t slen;

/* Local copies: itoa16_html and json_char_to_html live in the httpd bank, and a
 * call from this bank must not reach them without a bank switch */
static void u16_json(uint16_t v)
{
	__xdata uint8_t d[5], n = 0;

	do {
		d[n++] = '0' + v % 10;
		v /= 10;
	} while (v);
	while (n)
		char_to_html(d[--n]);
}

static void json_ip4(__xdata const uint8_t * __xdata ip)
{
	for (h_i = 0; h_i < 4; h_i++) {
		if (h_i)
			char_to_html('.');
		itoa_html(ip[h_i]);
	}
}

void uf_send_json(void) __banked
{
	__xdata uint8_t adopted = g_started && (uf_state.flags & UF_SF_ADOPTED);

	slen = strtox(outbuf, HTTP_RESPONSE_JSON);
	str_code_to_html("{\"agent\":\"");
	str_code_to_html(!g_started ? "none" : (uf_agent.enabled ? "on" : "off"));
	str_code_to_html("\",\"adopted\":");
	bool_to_json(adopted);
	str_code_to_html(",\"gcm\":");
	bool_to_json(adopted && (uf_state.flags & UF_SF_GCM));
	str_code_to_html(",\"controller\":\"");
	json_ip4(g_started ? uf_state.ctrl_ip : ctrl_ip);
	char_to_html(':');
	u16_json(g_started ? uf_state.ctrl_port : ctrl_port);
	str_code_to_html("\",\"cfg\":\"");
	for (h_i = 0; h_i < UF_CFGVER_LEN && uf_self.cfgversion[h_i]; h_i++)
		char_to_html(uf_self.cfgversion[h_i] >= 0x20 && uf_self.cfgversion[h_i] < 0x7f
		    && uf_self.cfgversion[h_i] != '"' && uf_self.cfgversion[h_i] != '\\' ? uf_self.cfgversion[h_i] : '.');
	str_code_to_html("\",\"inform\":{\"n\":");
	u16_json(uf_agent.n_inform);
	str_code_to_html(",\"ok\":");
	u16_json(uf_agent.n_ok);
	str_code_to_html(",\"fail\":");
	u16_json(uf_agent.n_fail);
	str_code_to_html("},\"auth_fail\":");
	u16_json(uf_agent.n_auth_fail);
	str_code_to_html(",\"http\":");
	u16_json(uf_agent.last_status);
	str_code_to_html(",\"interval\":");
	u16_json(uf_agent.interval);
	str_code_to_html(",\"trial\":");
	bool_to_json(uf_agent.trial);
	str_code_to_html(",\"rollbacks\":");
	itoa_html(uf_agent.n_rollback);
	char_to_html('}');
}

void uf_cli(void) __banked
{
	__xdata uint16_t v;
	__xdata uint8_t ip[4];

	if (cmd_words_len < 2 || word_is(1, "status")) {
		status();
	} else if (word_is(1, "controller") && word_ip(2, ip)) {
		v = cmd_words_len > 3 ? word_num(3) : 8080;
		if (!v || v == 0xffff) {
			print_string("Invalid port\n");
			return;
		}
		memcpy(ctrl_ip, ip, 4);
		ctrl_port = v;
		ctrl_auto = 0;
		/* In the startup configuration the agent has not started, and an
		 * adopted switch then keeps the controller that adopted it. Given
		 * later, the command also moves an adopted switch. */
		if (g_started && !uf_agent_ctrl(ip, v))
			print_string("The address could not be stored\n");
		cli_start();
	} else if (word_is(1, "on")) {
		cfg_off = 0;
		cli_start();
	} else if (word_is(1, "controller") && word_is(2, "auto")) {
		ctrl_auto = 1;
		cli_start();
	} else if (word_is(1, "off")) {
		cfg_off = 1;
		uf_agent.enabled = 0;
	} else if (word_is(1, "discovery")) {
		uf_agent.discovery = word_is(2, "on");
	} else if (word_is(1, "forget")) {
		if (g_started)
			uf_agent_forget();
#if UF_POE_PORTS
	} else if (word_is(1, "budget")) {
		v = word_num(2);
		if (v <= 1000)
			poe_budget = v;
		else
			print_string("unifi budget <watts, 0 = not reported>\n");
#endif
	} else if (word_is(1, "locate")) {
		uh_locate(word_is(2, "on"));
	} else if (word_is(1, "uplink")) {
		v = word_num(2);
		if (word_is(2, "auto"))
			uplink_forced = 0;
		else if (v >= 1 && v <= UF_NPORTS && v != UF_PORT_DUMMY)
			uplink_forced = (uint8_t)v;
		else
			print_string("unifi uplink <port|auto>\n");
	} else {
		print_string("unifi [status|controller <ip> [port]|controller auto|on|off|forget|uplink <port|auto>|discovery on|off|budget <watts>|locate on|off]\n");
	}
}
