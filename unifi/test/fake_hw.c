/* Host fakes for uf_hw.h */
#include "fake_hw.h"
#include "../uf_msg.h"
#include "../uf_cfg.h"

uint8_t fk_flash[FK_FLASH_SIZE];
long fk_write_budget = -1;
int fk_erase_fail;
int fk_erases, fk_writes;
uint32_t fk_uptime;
uint8_t fk_ip[4] = { 192, 0, 2, 20 };
int fk_ip_ready = 1;
uint8_t fk_uplink = 1;
uint8_t fk_uplink_report;
uint8_t fk_apply_result;
int fk_apply_count;
struct uf_plan fk_applied;
int fk_tcp_ok = 1;
int fk_tcp_opens;
uint8_t fk_tcp_ip[4];
uint16_t fk_tcp_port;
int fk_disc_requests;
uint8_t fk_rand;
char fk_log[8192];
int fk_reboots;
uint8_t fk_locate, fk_cycle_port;
int fk_fw_ok = 1;
int fk_fw_opens, fk_fw_commits;

void fk_reset_flash(void)
{
	memset(fk_flash, 0xff, sizeof(fk_flash));
	fk_write_budget = -1;
	fk_erase_fail = 0;
	fk_erases = fk_writes = 0;
}

uint8_t uh_flash_read(uint32_t addr, uint8_t *buf, uint16_t len)
{
	if (addr + len > FK_FLASH_SIZE)
		return 0;
	memcpy(buf, fk_flash + addr, len);
	return 1;
}

uint8_t uh_flash_erase(uint32_t addr)
{
	fk_erases++;
	if (addr & 0xfff || addr >= FK_FLASH_SIZE)
		return 0;
	if (fk_erase_fail) {
		/* power lost half way through: half the sector is erased */
		memset(fk_flash + addr, 0xff, 0x800);
		return 0;
	}
	memset(fk_flash + addr, 0xff, 0x1000);
	return 1;
}

/* NOR programming only clears bits. fk_write_budget simulates power loss */
uint8_t uh_flash_write(uint32_t addr, const uint8_t *buf, uint16_t len)
{
	fk_writes++;
	if (addr + len > FK_FLASH_SIZE)
		return 0;
	for (uint16_t i = 0; i < len; i++) {
		if (fk_write_budget == 0)
			return 0;
		if (fk_write_budget > 0)
			fk_write_budget--;
		fk_flash[addr + i] &= buf[i];
	}
	return 1;
}

uint32_t uh_uptime(void) { return fk_uptime; }

void uh_random(uint8_t *buf, uint8_t len)
{
	while (len--)
		*buf++ = (uint8_t)(fk_rand++ * 37 + 11);
}

void uh_log(const char *msg, uint16_t val)
{
	size_t n = strlen(fk_log);
	snprintf(fk_log + n, sizeof(fk_log) - n, "%s%u\n", msg, val);
	if (getenv("UT_VERBOSE"))
		fprintf(stderr, "LOG %s%u\n", msg, val);
	if (strlen(fk_log) > sizeof(fk_log) - 512)
		fk_log[0] = 0;
}

void uh_log_x(const char *msg, const char *s)
{
	size_t n = strlen(fk_log);
	snprintf(fk_log + n, sizeof(fk_log) - n, "%s%s\n", msg, s);
	if (getenv("UT_VERBOSE"))
		fprintf(stderr, "LOG %s%s\n", msg, s);
	if (strlen(fk_log) > sizeof(fk_log) - 512)
		fk_log[0] = 0;
}

uint8_t uh_ip(uint8_t *ip)
{
	memcpy(ip, fk_ip, 4);
	return (uint8_t)fk_ip_ready;
}

void uh_telemetry(void)
{
#if UF_PORT_SFP
	uf_tele.sfp_found = 1;
	strcpy(uf_tele.sfp_vendor, "D-LINK");
	strcpy(uf_tele.sfp_part, "DEM-311GT");
	strcpy(uf_tele.sfp_serial, "E60\"R28");	/* the quote must be escaped */
	uf_tele.sfp_id[1] = 0x01;
#endif
	memset(uf_tele.lldp, 0, sizeof(uf_tele.lldp));
	uf_tele.cpu = 37;
	uf_tele.mem = 85;
	uf_tele.mem_total = 49151;
	uf_tele.mem_used = 41709;
	uf_tele.temp = 41;
	/* two clients on port 3 and one on port 6, not in port order */
	uf_tele.nmacs = 3;
	uf_tele.mac[0].port = 3; memcpy(uf_tele.mac[0].mac, "\x02\xc1\x03\x00\x00\x01", 6); uf_tele.mac[0].vlan[0] = 0; uf_tele.mac[0].vlan[1] = 1;
	uf_tele.mac[1].port = UF_NPORTS > 5 ? 6 : 5; memcpy(uf_tele.mac[1].mac, "\xa8\x20\x66\x35\x07\x5c", 6); uf_tele.mac[1].vlan[0] = 0x0f; uf_tele.mac[1].vlan[1] = 0xfe;
	uf_tele.mac[2].port = 3; memcpy(uf_tele.mac[2].mac, "\x02\xc1\x03\x00\x00\x02", 6); uf_tele.mac[2].vlan[0] = 0; uf_tele.mac[2].vlan[1] = 20;
	uf_tele.locating = fk_locate;
	uf_tele.lldp[0].port = 1;
	memcpy(uf_tele.lldp[0].chassis, "\x02\xaa\xbb\xcc\xdd\xee", 6);
	strcpy(uf_tele.lldp[0].id, "Port 7");
	uf_tele.lldp[2].port = 3;
	memcpy(uf_tele.lldp[2].chassis, "\x02\x01\x02\x03\x04\x05", 6);
	uf_tele.lldp[2].id_is_mac = 1;
	memcpy(uf_tele.lldp[2].id, "\x02\x01\x02\x03\x04\x06", 6);
	for (int i = 0; i < UF_NPORTS; i++) {
		struct uf_tport *p = &uf_tele.p[i];
		memset(p, 0, sizeof(*p));
		p->enabled = 1;
		p->up = (i == 0 || i == 2);
		p->speed = i == 0 ? 2500 : 1000;
		p->full_duplex = 1;
		uf_tele.forced[i] = i == 4;
		p->rx_pkts[7] = (uint8_t)(10 + i);
		p->rx_bytes[6] = 0x01;	/* 256 + i */
		p->rx_bytes[7] = (uint8_t)i;
		p->tx_bytes[7] = (uint8_t)(100 + i);
		p->tx_pkts[0] = (i == 2) ? 0x01 : 0;	/* > 2^56, exercises 64-bit decimal */
		p->rx_err = (uint32_t)i;
		p->macs = (uint16_t)i;
#if UF_POE_PORTS
		p->poe_admin = i != 3;
		p->poe_on = i == 1;
		p->poe_class = i == 1 ? 4 : 0xff;
		p->poe_volt = 52;
		p->poe_ma = 74;
		uf_tele.poe_budget = 120;
#endif
	}
}

void uh_reboot(void) { fk_reboots++; }
void uh_locate(uint8_t on) { fk_locate = on; }
void uh_poe_cycle(uint8_t p) { fk_cycle_port = p; }
uint8_t uh_uplink(void) { return fk_uplink; }
uint8_t uh_uplink_report(void) { return fk_uplink_report ? fk_uplink_report : fk_uplink; }

uint8_t uh_apply(void)
{
	fk_apply_count++;
	if (!fk_apply_result)
		fk_applied = uf_plan;
	return fk_apply_result;
}

uint8_t uh_tcp_open(const uint8_t *ip, uint16_t port)
{
	fk_tcp_opens++;
	memcpy(fk_tcp_ip, ip, 4);
	fk_tcp_port = port;
	return (uint8_t)fk_tcp_ok;
}

void uh_udp_discovery(void) { fk_disc_requests++; }

uint8_t uh_fw_open(void)
{
	if (!fk_fw_ok)
		return 0;
	fk_fw_opens++;
	memset(fk_flash + FK_FW_START, 0xff, 0x1000);
	return 1;
}

/* Erases a sector when a write starts in its first byte, as the firmware does */
uint8_t uh_fw_write(uint32_t off, const uint8_t *buf, uint16_t len)
{
	if (off + len > FK_FW_START)
		return 0;
	for (uint16_t i = 0; i < len; i++) {
		if (!((off + i) & 0xfff))
			memset(fk_flash + FK_FW_START + off + i, 0xff, 0x1000);
		fk_flash[FK_FW_START + off + i] &= buf[i];
	}
	return 1;
}

uint8_t uh_fw_commit(void)
{
	fk_fw_commits++;
	fk_flash[FK_FW_START] &= 0x00;
	fk_flash[FK_FW_START + 1] &= 0x40;
	return 1;
}
