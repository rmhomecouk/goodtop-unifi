/*
 * UniFi discovery TLVs and the inform JSON document
 *
 * Discovery follows unifi-stubd: version 2, type 6, big-endian TLVs for
 * MAC+IP, MAC, uptime, hostname, firmware, model, serial, sequence and the
 * factory-default flag. The serial is the MAC in upper-case hex.
 */
#include "uf_msg.h"
#include "uf_ident.h"

#ifdef __SDCC
#pragma codeseg BANK5
#pragma constseg BANK5
#endif

UF_X struct uf_tele uf_tele;
UF_X struct uf_self uf_self;

static UF_C const char hexd[] = "0123456789ABCDEF";
static UF_C const char hexl[] = "0123456789abcdef";

/* Output cursor shared by the writers; w_ok drops to 0 once max is reached */
static UF_X uint8_t * UF_X w_buf;
static UF_X uint16_t w_len, w_max;
static UF_X uint8_t w_ok;
static UF_X uint8_t w_dig[21];
static UF_X uint8_t w_num[8];

static void put(UF_X uint8_t c)
{
	if (w_len < w_max)
		w_buf[w_len++] = c;
	else
		w_ok = 0;
}

static void lit(UF_C const char * UF_X s)
{
	while (*s)
		put((uint8_t)*s++);
}

/* JSON string body with escaping */
static void xstr(UF_X const char * UF_X s)
{
	UF_X uint8_t c;

	while ((c = (uint8_t)*s++)) {
		if (c == '"' || c == '\\') {
			put('\\');
			put(c);
		} else if (c < 0x20 || c >= 0x7f) {
			put('?');
		} else {
			put(c);
		}
	}
}

static void cstr(UF_C const char * UF_X s)
{
	put('"');
	lit(s);
	put('"');
}

static UF_X uint8_t w_nd;

/* Decimal digits of the big-endian unsigned integer in w_num[8 - n .. 8) into
 * w_dig[0 .. w_nd), least significant first */
static void digits(UF_X uint8_t n)
{
	UF_X uint8_t i, nz;
	UF_X uint16_t r;

	w_nd = 0;
	do {
		r = 0;
		nz = 0;
		for (i = 8 - n; i < 8; i++) {
			r = (r << 8) | w_num[i];
			w_num[i] = (uint8_t)(r / 10);
			r %= 10;
			nz |= w_num[i];
		}
		w_dig[w_nd++] = (uint8_t)('0' + r);
	} while (nz);
}

static void num_be(UF_X uint8_t n)
{
	digits(n);
	while (w_nd)
		put(w_dig[--w_nd]);
}

static void u32(UF_X uint32_t v)
{
	w_num[4] = (uint8_t)(v >> 24); w_num[5] = (uint8_t)(v >> 16);
	w_num[6] = (uint8_t)(v >> 8); w_num[7] = (uint8_t)v;
	num_be(4);
}

static void u64(UF_X const uint8_t * UF_X be)
{
	uf_memcpy(w_num, be, 8);
	num_be(8);
}

static void ip_raw(UF_X const uint8_t * UF_X a)
{
	UF_X uint8_t i;

	for (i = 0; i < 4; i++) {
		if (i)
			put('.');
		u32(a[i]);
	}
}

static void ip(UF_X const uint8_t * UF_X a)
{
	put('"');
	ip_raw(a);
	put('"');
}

static UF_X uint8_t w_first;
static UF_X const uint8_t * UF_X w_mac;
static UF_X uint8_t w_sep, w_i, w_b;

static void mac(UF_X const uint8_t * UF_X m, UF_X uint8_t sep)
{
	w_mac = m;
	w_sep = sep;
	for (w_i = 0; w_i < 6; w_i++) {
		if (w_i && w_sep)
			put(':');
		w_b = w_mac[w_i];
		put((uint8_t)(w_sep ? hexl[w_b >> 4] : hexd[w_b >> 4]));
		w_b = w_mac[w_i];
		put((uint8_t)(w_sep ? hexl[w_b & 15] : hexd[w_b & 15]));
	}
}

static void key(UF_C const char * UF_X k)
{
	put(',');
	cstr(k);
	put(':');
}

static void bool_(UF_X uint8_t b)
{
	lit(b ? "true" : "false");
}

/* Discovery TLV header: type, 16-bit length */
static void tlv(UF_X uint8_t type, UF_X uint8_t len)
{
	put(type);
	put(0);
	put(len);
}

static void tlv_c(UF_X uint8_t type, UF_C const char * UF_X s)
{
	UF_X uint8_t n = 0;

	while (s[n])
		n++;
	tlv(type, n);
	lit(s);
}

static void be32(UF_X uint32_t v)
{
	put((uint8_t)(v >> 24)); put((uint8_t)(v >> 16)); put((uint8_t)(v >> 8)); put((uint8_t)v);
}

uint16_t uf_disc_build(UF_X uint8_t * UF_X buf) UF_BANKED
{
	UF_X uint8_t i, n;

	w_buf = buf;
	w_len = 4;
	w_max = 256;
	w_ok = 1;
	tlv(0x02, 10);
	for (i = 0; i < 6; i++)
		put(uf_self.mac[i]);
	for (i = 0; i < 4; i++)
		put(uf_self.ip[i]);
	tlv(0x01, 6);
	for (i = 0; i < 6; i++)
		put(uf_self.mac[i]);
	tlv(0x0a, 4);
	be32(uf_self.uptime);
	for (n = 0; uf_self.hostname[n] && n < UF_NAME_LEN; n++)
		;
	if (n) {
		tlv(0x0b, n);
		for (i = 0; i < n; i++)
			put((uint8_t)uf_self.hostname[i]);
	}
	for (n = 0; uf_self.version[n] && n < UF_FWVER_LEN; n++)
		;
	tlv(0x16, n);
	for (i = 0; i < n; i++)
		put((uint8_t)uf_self.version[i]);
	tlv_c(0x15, UNIFI_MODEL);
	tlv(0x13, 12);
	mac(uf_self.mac, 0);
	tlv(0x12, 4);
	be32(uf_self.disc_seq);
	tlv(0x17, 1);
	put(uf_self.adopted ? 0 : 1);
	buf[0] = 0x02;
	buf[1] = 0x06;
	buf[2] = (uint8_t)((w_len - 4) >> 8);
	buf[3] = (uint8_t)(w_len - 4);
	return w_len;
}

#if UF_POE_PORTS
static UF_X uint16_t w_pv, w_pma;
static UF_X uint32_t w_pmw;

/* v / 1000 with two decimals, as a JSON string. Built on the digit loop of
 * num_be: internal RAM has no room for the 32-bit division helpers. */
static void milli(UF_X uint32_t v)
{
	UF_X uint8_t i;

	w_num[4] = (uint8_t)(v >> 24); w_num[5] = (uint8_t)(v >> 16);
	w_num[6] = (uint8_t)(v >> 8); w_num[7] = (uint8_t)v;
	digits(4);
	put('"');
	if (w_nd <= 3)
		put('0');
	else
		for (i = w_nd; i > 3; i--)
			put(w_dig[i - 1]);
	put('.');
	put(w_nd > 2 ? w_dig[2] : '0');
	put(w_nd > 1 ? w_dig[1] : '0');
	put('"');
}

/* Whole number with ".00" */
static void whole(UF_X uint16_t v)
{
	put('"');
	u32(v);
	lit(".00\"");
}
#endif

/* Ends a port entry. Not in port_entry(): one more use of its argument there
 * costs a byte of internal RAM, and there is none to spare. */
static void autoneg(UF_X uint8_t i)
{
	if (uf_tele.forced[i])
		lit(",\"autoneg\":false");
	else
		lit(",\"autoneg\":true");
}

/* The clients of this report that are on UniFi port index i. Like autoneg()
 * outside port_entry(), for the same reason. */
static void macs(UF_X uint8_t i)
{
	static UF_X uint8_t k;
	static UF_X struct uf_tmac * UF_X e;

	lit(",\"mac_table\":[");
	w_first = 1;
	for (k = 0; k < UF_MACS_MAX && k < uf_tele.nmacs; k++) {
		e = &uf_tele.mac[k];
		if (e->port != i + 1)
			continue;
		if (!w_first)
			put(',');
		w_first = 0;
		lit("{\"mac\":\"");
		mac(e->mac, 1);
		lit("\",\"vlan\":");
		u32(((uint16_t)e->vlan[0] << 8) | e->vlan[1]);
		put('}');
	}
	put(']');
}

/* Operation mode and the multicast and broadcast counters of a port entry.
 * Outside port_entry() for the same reason as autoneg(). An aggregate is
 * reported as what the port does: it switches. */
static void more(UF_X uint8_t i)
{
	if (uf_live.nv != 0xff && uf_live.mirror_dst == i + 1) {
		lit(",\"op_mode\":\"mirror\",\"mirror_port_idx\":");
		u32(uf_live.mirror_src);
	} else {
		lit(",\"op_mode\":\"switch\"");
	}
	key("rx_multicast"); u64(uf_tele.cast[i][UF_TC_RX_MCAST]);
	key("rx_broadcast"); u64(uf_tele.cast[i][UF_TC_RX_BCAST]);
	key("tx_multicast"); u64(uf_tele.cast[i][UF_TC_TX_MCAST]);
	key("tx_broadcast"); u64(uf_tele.cast[i][UF_TC_TX_BCAST]);
}

#if UF_PORT_SFP
static UF_C const char * UF_X w_comp;

/* 1000 * log10(1 + n / 32) */
static UF_C const uint16_t log_tab[33] = {
	0, 13, 26, 39, 51, 63, 75, 86, 97, 108, 118, 128, 138, 148, 158, 167, 176,
	185, 194, 202, 211, 219, 227, 235, 243, 251, 258, 266, 273, 280, 287, 294, 301
};

/* 10 * log10(raw / 10000) without floating point: the position of the highest
 * bit gives 3.01 dB each, the table and a straight line give the rest */
int16_t uf_dbm100(UF_X uint16_t raw)
{
	static UF_X uint8_t e, n;
	static UF_X uint16_t d;

	if (!raw)
		return -4000;
	for (e = 15; !(raw & 0x8000); e--)
		raw <<= 1;
	n = (uint8_t)(raw >> 10) & 31;
	d = (uint16_t)(log_tab[n + 1] - log_tab[n]);
	d = (uint16_t)(d * (uint8_t)(raw >> 2)) >> 8;
	return (int16_t)((uint16_t)(e * 301u) + log_tab[n] + d) - 4000;
}

static UF_X uint8_t w_neg;
static UF_X uint16_t w_val;

/* w_val hundredths, negative when w_neg, as a JSON string with two decimals */
static void hundredths(void)
{
	static UF_X uint8_t i;

	w_num[4] = 0; w_num[5] = 0;
	w_num[6] = (uint8_t)(w_val >> 8); w_num[7] = (uint8_t)w_val;
	digits(4);
	put('"');
	if (w_neg && w_val)
		put('-');
	if (w_nd <= 2)
		put('0');
	else
		for (i = w_nd; i > 2; i--)
			put(w_dig[i - 1]);
	put('.');
	put(w_nd > 1 ? w_dig[1] : '0');
	put(w_dig[0]);
	put('"');
	w_neg = 0;
}

static uint16_t diag(UF_X uint8_t i)
{
	return ((uint16_t)uf_tele.sfp_diag[i] << 8) | uf_tele.sfp_diag[i + 1];
}

static void power(UF_X uint8_t i)
{
	static UF_X int16_t p;

	p = uf_dbm100(diag(i));
	w_neg = p < 0;
	w_val = (uint16_t)(w_neg ? -p : p);
	hundredths();
}

static void sfp_readings(void)
{
	w_val = diag(0);	/* signed, 1/256 degree */
	w_neg = (w_val & 0x8000) != 0;
	if (w_neg)
		w_val = (uint16_t)(0 - w_val);
	w_val = (uint16_t)((w_val >> 8) * 100u + (((w_val & 0xff) * 100u) >> 8));
	key("sfp_temperature"); hundredths();
	w_val = diag(2) / 100;	/* 100 uV, as volts */
	key("sfp_voltage"); hundredths();
	w_val = diag(4) / 5;	/* 2 uA, as milliamperes */
	key("sfp_current"); hundredths();
	key("sfp_txpower"); power(6);
	key("sfp_rxpower"); power(8);
}

/* The module in the SFP+ cage. Outside port_entry() for the same reason as
 * autoneg(). */
static void sfp_module(void)
{
	key("sfp_found"); bool_(uf_tele.sfp_found);
	if (!uf_tele.sfp_found)
		return;
	key("sfp_vendor"); put('"'); xstr(uf_tele.sfp_vendor); put('"');
	key("sfp_part"); put('"'); xstr(uf_tele.sfp_part); put('"');
	key("sfp_serial"); put('"'); xstr(uf_tele.sfp_serial); put('"');
	/* The first standard that the module names, the fastest first. A module
	 * that names none gets no entry, and UniFi shows "-". Copper 10G has the
	 * extended code, or at least an RJ45 connector and the rate. */
	w_comp = 0;
	if (uf_tele.sfp_id[3] == 0x16 || uf_tele.sfp_id[3] == 0x1c
	    || (uf_tele.sfp_id[4] == 0x22 && uf_tele.sfp_id[5] >= 0x64))
		w_comp = "10GBASE-T";
	else if (uf_tele.sfp_id[0] & 0x10)
		w_comp = "10GBASE-SR";
	else if (uf_tele.sfp_id[0] & 0x20)
		w_comp = "10GBASE-LR";
	else if (uf_tele.sfp_id[0] & 0x40)
		w_comp = "10GBASE-LRM";
	else if (uf_tele.sfp_id[0] & 0x80)
		w_comp = "10GBASE-ER";
	else if (uf_tele.sfp_id[2] & 0x04)
		w_comp = "DAC";
	else if (uf_tele.sfp_id[2] & 0x08)
		w_comp = "Active cable";
	else if (uf_tele.sfp_id[1] & 0x01)
		w_comp = "1000BASE-SX";
	else if (uf_tele.sfp_id[1] & 0x02)
		w_comp = "1000BASE-LX";
	else if (uf_tele.sfp_id[1] & 0x04)
		w_comp = "1000BASE-CX";
	else if (uf_tele.sfp_id[1] & 0x08)
		w_comp = "1000BASE-T";
	else if (uf_tele.sfp_id[1] & 0x10)
		w_comp = "100BASE-LX";
	else if (uf_tele.sfp_id[1] & 0x20)
		w_comp = "100BASE-FX";
	if (w_comp) {
		key("sfp_compliance"); cstr(w_comp);
	}
	if (uf_tele.sfp_ddm)
		sfp_readings();
}
#endif

static void port_entry(UF_X uint8_t i)
{
	UF_X struct uf_tport * UF_X p = &uf_tele.p[i];

	lit("{\"port_idx\":");
	u32(i + 1);
	key("name");
	put('"');
	if (uf_live.nv != 0xff && (uf_live.has_name & UF_PBIT(i))) {
		xstr(uf_live.name[i]);
	} else {
		lit("Port ");
		u32(i + 1);
	}
	put('"');
	key("enable"); bool_(p->enabled);
	key("up"); bool_(p->up);
	key("is_uplink"); bool_(uf_self.uplink == i + 1);
	lit(",\"flowctrl_rx\":false,\"flowctrl_tx\":false");
#if UF_PORT_SFP
	if (i + 1 == UF_PORT_SFP) {
		lit(",\"media\":\"SFP+\",\"max_speed\":10000,\"speed_caps\":[1000,2500,10000]");
		sfp_module();
	} else
#endif
#if UF_PORT_DUMMY
	if (i + 1 == UF_PORT_DUMMY)
		lit(",\"media\":\"GE\",\"max_speed\":10000,\"speed_caps\":[100,1000,2500,5000,10000]");
	else
#endif
		lit(",\"media\":\"GE\",\"max_speed\":2500,\"speed_caps\":[10,100,1000,2500]");
#if UF_POE_PORTS
	if (i < UF_POE_PORTS) {
		lit(",\"port_poe\":true,\"poe_caps\":3");
		key("poe_mode"); cstr(p->poe_admin ? "auto" : "off");
		key("poe_enable"); bool_(p->poe_on);
		key("poe_good"); bool_(p->poe_on);
		key("poe_class");
		if (p->poe_on && p->poe_class <= 8) {
			lit("\"Class ");
			u32(p->poe_class);
			put('"');
		} else {
			cstr("Unknown");
		}
		/* Operands in XDATA first: SDCC would spill them to internal RAM */
		w_pv = w_pma = 0;
		if (p->poe_on) {
			w_pv = p->poe_volt;
			w_pma = p->poe_ma;
		}
		w_pmw = w_pv;
		w_pmw *= w_pma;
		key("poe_power"); milli(w_pmw);
		key("poe_voltage"); whole(w_pv);
		/* mA, as UniFi switches report it */
		key("poe_current"); whole(w_pma);
	} else
#endif
		lit(",\"port_poe\":false,\"poe_caps\":0");
	lit(",\"stp_pathcost\":20000,\"satisfaction\":100,\"rx_dropped\":0,\"tx_dropped\":0");
	key("rx_bytes"); u64(p->rx_bytes);
	key("tx_bytes"); u64(p->tx_bytes);
	key("stp_state"); cstr(p->up ? "forwarding" : "disabled");
	key("full_duplex"); bool_(p->up && p->full_duplex);
	key("speed"); u32(p->up ? p->speed : 0);
	key("rx_packets"); u64(p->rx_pkts);
	key("tx_packets"); u64(p->tx_pkts);
	key("rx_errors"); u32(p->rx_err);
	key("tx_errors"); u32(p->tx_err);
}

uint16_t uf_inform_build(UF_X uint8_t * UF_X buf, UF_X uint16_t max) UF_BANKED
{
	UF_X uint8_t i;
	UF_X uint16_t speed = 0;

	w_buf = buf;
	w_len = 0;
	w_max = max;
	w_ok = 1;

	for (i = 0; i < UF_NPORTS; i++)
		if (uf_self.uplink == i + 1 && uf_tele.p[i].up)
			speed = uf_tele.p[i].speed;

	lit("{\"mac\":\""); mac(uf_self.mac, 1); put('"');
	key("ip"); ip(uf_self.ip);
	key("hostname"); put('"'); xstr(uf_self.hostname); put('"');
	key("model"); cstr(UNIFI_MODEL);
	key("model_display"); cstr(UNIFI_MODEL_DISPLAY);
	lit(",\"type\":\"usw\"");
	key("version"); put('"'); xstr(uf_self.version); put('"');
	key("serial"); put('"'); mac(uf_self.mac, 0); put('"');
	key("num_port"); u32(UF_NPORTS);
#if UF_POE_PORTS
	if (uf_tele.poe_budget) {
		key("total_max_power"); u32(uf_tele.poe_budget);
	}
#endif
	/* vlan_caps 7 is what the controller assumes without switch_caps */
	lit(",\"switch_caps\":{\"feature_caps\":");
	u32(UF_FEATURE_CAPS);
	lit(",\"stp_caps\":");
	u32(UF_STP_CAPS);
	lit(",\"max_mirror_sessions\":1,\"vlan_caps\":7}");
	key("locating"); bool_(uf_tele.locating);
	if (uf_tele.temp) {
		lit(",\"has_temperature\":true");
		key("general_temperature"); u32(uf_tele.temp);
		key("overheating"); bool_(uf_tele.overheat);
	}
	key("state"); u32(uf_self.adopted ? 2 : 1);
	key("adopted"); bool_(uf_self.adopted);
	key("default"); bool_(!uf_self.adopted);
	lit(",\"discovery_response\":true");
	key("required_version"); cstr(UNIFI_REQUIRED_VERSION);
	key("cfgversion"); put('"');
	if (uf_self.cfgversion[0])
		xstr(uf_self.cfgversion);
	else
		put('?');
	put('"');
	key("uptime"); u32(uf_self.uptime);
	if (uf_self.time) {
		key("time"); u32(uf_self.time);
	}
	key("inform_url"); lit("\"http://"); ip_raw(uf_self.inform_ip);
	put(':'); u32(uf_self.inform_port); lit("/inform\"");
	key("inform_ip"); ip(uf_self.inform_ip);
	lit(",\"sys_stats\":{\"loadavg_1\":0.1,\"loadavg_5\":0.1,\"loadavg_15\":0.1,"
	    "\"mem_buffer\":0");
	key("mem_total"); u32(uf_tele.mem_total);
	key("mem_used"); u32(uf_tele.mem_used);
	key("uptime"); u32(uf_self.uptime);
	lit("},\"system-stats\":{\"cpu\":"); u32(uf_tele.cpu);
	key("mem"); u32(uf_tele.mem);
	key("uptime"); u32(uf_self.uptime);
	lit("},\"if_table\":[{\"name\":\"eth0\",\"mac\":\""); mac(uf_self.mac, 1); put('"');
	key("ip"); ip(uf_self.ip);
	key("num_port"); u32(UF_NPORTS);
	key("up"); bool_(speed != 0);
	key("speed"); u32(speed);
	lit(",\"full_duplex\":true}],\"ethernet_table\":[{\"name\":\"eth0\",\"mac\":\"");
	mac(uf_self.mac, 1);
	lit("\",\"num_port\":"); u32(UF_NPORTS);
	lit("}],\"port_table\":[");
	for (i = 0; i < UF_NPORTS; i++) {
		if (i)
			put(',');
		port_entry(i);
		more(i);
		autoneg(i);
		macs(i);
		put('}');
	}
	lit("],\"lldp_table\":[");
	w_first = 1;
	for (i = 0; i < UF_LLDP_MAX; i++) {
		if (!uf_tele.lldp[i].port)
			continue;
		if (!w_first)
			put(',');
		w_first = 0;
		lit("{\"chassis_id\":\""); mac(uf_tele.lldp[i].chassis, 1);
		lit("\",\"chassis_id_subtype\":\"mac\",\"is_wired\":true");
		key("local_port_idx"); u32(uf_tele.lldp[i].port);
		key("local_port_name"); lit("\"Port "); u32(uf_tele.lldp[i].port); put('"');
		key("port_id"); put('"');
		if (uf_tele.lldp[i].id_is_mac)
			mac((UF_X const uint8_t *)uf_tele.lldp[i].id, 1);
		else
			xstr(uf_tele.lldp[i].id);
		lit("\"}");
	}
	lit("]}");
	return w_ok ? w_len : 0;
}
