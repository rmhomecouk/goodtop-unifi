/*
 * Agent scenarios against a scripted controller: discovery, pending adoption,
 * CBC adoption, GCM provisioning, reboot, forget, tampering, oversize
 * responses, flash faults and nonce uniqueness.
 */
#include <math.h>
#include <stddef.h>
#include "fake_hw.h"
#include "../uf_agent.h"
#include "../uf_crypto.h"
#include "../uf_tnbu.h"
#include "../uf_json.h"
#include "../uf_msg.h"
#include "../uf_store.h"
#include "../uf_http.h"
#include "../uf_upg.h"

static const uint8_t MAC[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const uint8_t CTRL[4] = { 192, 0, 2, 1 };
static uint8_t defkey[16];
static uint8_t authkey[16];
static const char *AUTHKEY_HEX = "0f1e2d3c4b5a69788796a5b4c3d2e1f0";

static uint8_t req[UF_BUF_SIZE + 1];	/* a whole request and the end */
static char plain[UF_BUF_SIZE + 1];
static uint8_t last_iv[16];
static int last_flags;

/* Decodes the request currently in the send window with key k */
static int take_request(const uint8_t *k)
{
	uint16_t n = uf_xfer.len;
	char *hdr_end;
	uint16_t off, pn;

	memcpy(req, uf_xfer.buf, n);
	req[n] = 0;
	static const char start[] = "POST /inform HTTP/1.1\r\nHost: 192.0.2.1:8080\r\n"
		"User-Agent: AirControl Agent v1.0\r\nAccept: application/x-binary\r\n"
		"Content-Type: application/x-binary\r\nContent-Length: ";
	if (strncmp((char *)req, start, sizeof(start) - 1))
		return -1;
	hdr_end = strstr((char *)req, "\r\n\r\n");
	if (!hdr_end)
		return -1;
	off = (uint16_t)(hdr_end + 4 - (char *)req);
	{
		char *cl = strstr((char *)req, "Content-Length: ");
		if (!cl || (uint16_t)atoi(cl + 16) != n - off)
			return -1;
	}
	memcpy(last_iv, req + off + 16, 16);
	last_flags = req[off + 15];
	uf_aes_setkey(k);
	pn = uf_tnbu_open(req + off, n - off, MAC, 0);
	if (pn == UF_TNBU_BAD)
		return -1;
	memcpy(plain, req + off + 40, pn);
	plain[pn] = 0;
	return pn;
}

/* Sends an HTTP response in odd-sized pieces, then ends the exchange */
static void deliver(const uint8_t *http, size_t n)
{
	size_t off = 0, step = 7;

	while (off < n && uf_resp.state < UF_RS_DONE) {
		size_t k = n - off < step ? n - off : step;
		uf_agent_rx(http + off, (uint16_t)k);
		off += k;
		step = step * 3 % 1400 + 1;
	}
	uf_agent_done(UF_XR_OK);
}

static uint8_t frame[16384], http[17000];

/* mode: 0 CBC default key, 1 CBC authkey, 2 GCM authkey */
static void respond(const char *json, int mode)
{
	uint8_t iv[16];
	uint16_t n = (uint16_t)strlen(json), len;
	int h;

	for (int i = 0; i < 16; i++)
		iv[i] = (uint8_t)(0xa0 + i + n);
	uf_aes_setkey(mode ? authkey : defkey);
	memcpy(frame + 40, json, n);
	len = uf_tnbu_seal(frame, MAC, iv, n, mode == 2);
	h = snprintf((char *)http, sizeof(http), "HTTP/1.1 200 OK\r\nContent-Type: application/x-binary\r\nContent-Length: %u\r\n\r\n", len);
	memcpy(http + h, frame, len);
	deliver(http, (size_t)h + len);
}

static void respond_status(int status)
{
	char s[128];
	int n = snprintf(s, sizeof(s), "HTTP/1.1 %d Not Found\r\nContent-Length: 0\r\n\r\n", status);
	deliver((uint8_t *)s, (size_t)n);
}

/* Runs the clock until the agent starts an exchange (or gives up) */
static int run_until_busy(int max_secs)
{
	for (int i = 0; i < max_secs * 10 && uf_agent.phase != UF_AP_BUSY; i++) {
		if (i % 10 == 0)
			fk_uptime++;
		uf_agent_poll();
	}
	return uf_agent.phase == UF_AP_BUSY;
}

static void boot(void)
{
	uf_agent_init(MAC, CTRL, 8080);
	uf_agent.discovery = 1;
}

static void lose_controller(void);

static char setparam_adopt[4096];
static char setparam_cfg[8192];

static void build_messages(void)
{
	FILE *f = fopen("setparam_golden.json", "r");
	size_t n = f ? fread(setparam_cfg, 1, sizeof(setparam_cfg) - 1, f) : 0;
	if (f)
		fclose(f);
	setparam_cfg[n] = 0;
	/* the fixture carries a placeholder authkey; use the one this device was adopted with */
	{
		char *k = strstr(setparam_cfg, "authkey=00112233445566778899aabbccddeeff");
		if (k)
			memcpy(k + 8, AUTHKEY_HEX, 32);
	}
	/* adoption push: mgmt_cfg with the authkey plus a system_cfg that must be ignored (CBC) */
	snprintf(setparam_adopt, sizeof(setparam_adopt),
		 "{\"_type\":\"setparam\",\"cfgversion\":\"0000000000000001\",\"mgmt_cfg\":\"capability=notif\\n"
		 "cfgversion=0000000000000001\\nuse_aes_gcm=true\\nmgmt_url=https://192.0.2.1:8443/manage/site/default\\n"
		 "authkey=%s\\n\",\"system_cfg\":\"switch.vlan.1.id=1\\nswitch.vlan.1.mode=untagged\\n\","
		 "\"server_time_in_utc\":\"1792158536051\"}", AUTHKEY_HEX);
}

static int log_has(const char *s)
{
	return strstr(fk_log, s) != NULL;
}

/* The next inform gets through: a configuration on trial is confirmed and stored */
static void confirm_cfg(void)
{
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK(!uf_agent.trial);
}

#if UF_PORT_SFP
/* An empty cage reports that and no module data */
static void inform_sfp_empty(void)
{
	static uint8_t out[UF_TX_SIZE];
	uint16_t n;

	memset(&uf_tele, 0, sizeof(uf_tele));
	strcpy(uf_tele.sfp_vendor, "STALE");
	n = uf_inform_build(out, sizeof(out) - 1);
	CHECK(n > 0);
	out[n] = 0;
	CHECK(strstr((char *)out, "\"speed_caps\":[1000,2500,10000],\"sfp_found\":false,"));
	CHECK(!strstr((char *)out, "sfp_vendor"));
	memset(&uf_tele, 0, sizeof(uf_tele));
}

static void sfp_raw(uint16_t t, uint16_t v, uint16_t i, uint16_t tx, uint16_t rx)
{
	const uint16_t w[5] = { t, v, i, tx, rx };

	for (int k = 0; k < 5; k++) {
		uf_tele.sfp_diag[2 * k] = (uint8_t)(w[k] >> 8);
		uf_tele.sfp_diag[2 * k + 1] = (uint8_t)w[k];
	}
}

/* The measured values of the module, as text with two decimals; nothing for a
 * module that does not measure */
static void inform_sfp_readings(void)
{
	static const struct { uint16_t raw[5]; const char *want; } c[] = {
		/* read from a 10GBASE-T module */
		{ { 0x3240, 0x83bd, 0x0bb8, 0x1390, 0x18a0 },
		  "\"sfp_temperature\":\"50.25\",\"sfp_voltage\":\"3.37\",\"sfp_current\":\"6.00\","
		  "\"sfp_txpower\":\"-3.01\",\"sfp_rxpower\":\"-2.01\"," },
		/* below zero, no light, and more than 1 mW */
		{ { 0xf580, 0x0000, 0x0001, 0x0000, 0x4e20 },
		  "\"sfp_temperature\":\"-10.50\",\"sfp_voltage\":\"0.00\",\"sfp_current\":\"0.00\","
		  "\"sfp_txpower\":\"-40.00\",\"sfp_rxpower\":\"3.00\"," },
	};
	static uint8_t out[UF_TX_SIZE];
	uint16_t n;

	for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
		memset(&uf_tele, 0, sizeof(uf_tele));
		uf_tele.sfp_found = 1;
		uf_tele.sfp_ddm = 1;
		sfp_raw(c[i].raw[0], c[i].raw[1], c[i].raw[2], c[i].raw[3], c[i].raw[4]);
		n = uf_inform_build(out, sizeof(out) - 1);
		CHECK(n > 0);
		out[n] = 0;
		CHECK(strstr((char *)out, c[i].want));
		uf_tele.sfp_ddm = 0;
		n = uf_inform_build(out, sizeof(out) - 1);
		CHECK(n > 0);
		out[n] = 0;
		CHECK(!strstr((char *)out, "sfp_temperature"));
		CHECK(!strstr((char *)out, "sfp_rxpower"));
	}
	/* dBm without floating point, against the real logarithm, for every value */
	int worst = 0;
	for (uint32_t raw = 1; raw <= 0xffff; raw++) {
		int want = (int)lround(1000.0 * log10((double)raw)) - 4000;
		int d = abs(uf_dbm100((uint16_t)raw) - want);
		if (d > worst)
			worst = d;
	}
	CHECK(worst <= 2);	/* 0.02 dB */
	CHECK(uf_dbm100(0) == -4000);
	memset(&uf_tele, 0, sizeof(uf_tele));
}

/* The transceiver codes give the text for UniFi: the 10G codes first, then
 * the cable, then Ethernet. A module without a known code gets no entry. */
static void inform_sfp_compliance(void)
{
	static const struct { uint8_t id[6]; const char *text; } c[] = {
		{ { 0x10, 0x01, 0x00 }, "10GBASE-SR" },
		{ { 0x20, 0x00, 0x00 }, "10GBASE-LR" },
		{ { 0x40, 0x00, 0x00 }, "10GBASE-LRM" },
		{ { 0x80, 0x00, 0x00 }, "10GBASE-ER" },
		{ { 0x00, 0x00, 0x04 }, "DAC" },
		{ { 0x00, 0x01, 0x08 }, "Active cable" },
		{ { 0x00, 0x01, 0x00 }, "1000BASE-SX" },
		{ { 0x00, 0x02, 0x00 }, "1000BASE-LX" },
		{ { 0x00, 0x04, 0x00 }, "1000BASE-CX" },
		{ { 0x00, 0x08, 0x00 }, "1000BASE-T" },
		{ { 0x00, 0x10, 0x00 }, "100BASE-LX" },
		{ { 0x00, 0x20, 0x00 }, "100BASE-FX" },
		/* copper 10G: the extended code, or an RJ45 connector at 10G */
		{ { 0x00, 0x08, 0x00, 0x16 }, "10GBASE-T" },
		{ { 0x10, 0x00, 0x00, 0x1c }, "10GBASE-T" },
		{ { 0x00, 0x00, 0x00, 0x00, 0x22, 0x67 }, "10GBASE-T" },
		{ { 0x00, 0x08, 0x00, 0x00, 0x22, 0x0d }, "1000BASE-T" },
		{ { 0x00, 0x00, 0x04, 0x00, 0x21, 0x67 }, "DAC" },
		{ { 0x00, 0x00, 0x00 }, NULL },
		{ { 0x0f, 0xc0, 0xf3 }, NULL },	/* bits with another meaning */
	};
	static uint8_t out[UF_TX_SIZE];
	char want[64];
	uint16_t n;

	for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
		memset(&uf_tele, 0, sizeof(uf_tele));
		uf_tele.sfp_found = 1;
		memcpy(uf_tele.sfp_id, c[i].id, sizeof(uf_tele.sfp_id));
		n = uf_inform_build(out, sizeof(out) - 1);
		CHECK(n > 0);
		out[n] = 0;
		if (c[i].text) {
			snprintf(want, sizeof(want), "\"sfp_serial\":\"\",\"sfp_compliance\":\"%s\",", c[i].text);
			CHECK(strstr((char *)out, want));
		} else {
			CHECK(!strstr((char *)out, "sfp_compliance"));
		}
	}
	memset(&uf_tele, 0, sizeof(uf_tele));
}
#endif

/* Every port named to the limit and every counter at its maximum still has
 * to fit the transmit buffer, or the device would stop informing */
static void inform_worst_case(void)
{
	static uint8_t big[UF_TX_SIZE];
	uint16_t n;

	memset(&uf_self, 0xff, sizeof(uf_self));
	memset(uf_self.cfgversion, 'c', UF_CFGVER_LEN - 1);
	uf_self.cfgversion[UF_CFGVER_LEN - 1] = 0;
	memset(uf_self.hostname, 'h', UF_NAME_LEN - 1);
	uf_self.hostname[UF_NAME_LEN - 1] = 0;
	memset(uf_self.version, '9', UF_FWVER_LEN - 1);
	uf_self.version[UF_FWVER_LEN - 1] = 0;
	uf_self.uplink = 1;
	memset(&uf_tele, 0xff, sizeof(uf_tele));
	for (int i = 0; i < UF_MACS_MAX; i++)	/* nmacs is 0xff: more than there is room for */
		uf_tele.mac[i].port = UF_NPORTS;
	for (int i = 0; i < UF_LLDP_MAX; i++) {
		uf_tele.lldp[i].port = UF_NPORTS;
		uf_tele.lldp[i].id_is_mac = 0;
		memset(uf_tele.lldp[i].id, '"', UF_LLDP_ID_LEN - 1);
		uf_tele.lldp[i].id[UF_LLDP_ID_LEN - 1] = 0;
	}
	memset(&uf_live, 0, sizeof(uf_live));
	uf_live.has_name = UF_PALL;
	for (int i = 0; i < UF_NPORTS; i++) {
		uf_tele.p[i].speed = 10000;
#if UF_POE_PORTS
		uf_tele.p[i].poe_class = 8;
#endif
		memset(uf_live.name[i], '"', UF_NAME_LEN - 1);	/* escaped: two bytes each */
	}
#if UF_PORT_SFP
	memset(uf_tele.sfp_vendor, '"', UF_SFP_STR_LEN - 1);
	uf_tele.sfp_vendor[UF_SFP_STR_LEN - 1] = 0;
	memcpy(uf_tele.sfp_part, uf_tele.sfp_vendor, UF_SFP_STR_LEN);
	memcpy(uf_tele.sfp_serial, uf_tele.sfp_vendor, UF_SFP_STR_LEN);
	uf_tele.sfp_id[0] = 0;
	uf_tele.sfp_id[2] = 0x08;	/* the longest text */
	uf_tele.sfp_ddm = 1;
	sfp_raw(0x8080, 0xfffe, 0xffff, 0, 0);	/* the longest numbers */
#endif
	/* what uf_agent leaves for the JSON: HTTP header, TNBU header, GCM tag */
	n = uf_inform_build(big, UF_TX_SIZE - UF_HTTP_HDR_MAX - UF_TNBU_HDR - 16);
	CHECK(n > 0);
	printf("worst-case inform: %u of %u bytes\n", n, (unsigned)(UF_TX_SIZE - UF_HTTP_HDR_MAX - UF_TNBU_HDR - 16));
	memset(&uf_live, 0, sizeof(uf_live));
	memset(&uf_tele, 0, sizeof(uf_tele));
	memset(&uf_self, 0, sizeof(uf_self));
}

static void discovery_golden(void)
{
	FILE *f = fopen("disc_stubd.txt", "r");
	char hex[1024] = { 0 };
	uint8_t exp[512], got[512];
	size_t en;
	uint16_t gn;

	CHECK(f && fgets(hex, sizeof(hex), f));
	if (f)
		fclose(f);
	en = ut_unhex(hex, exp, sizeof(exp));
	memset(&uf_self, 0, sizeof(uf_self));
	memcpy(uf_self.mac, MAC, 6);
	memcpy(uf_self.ip, (uint8_t[]){ 192, 0, 2, 20 }, 4);
	strcpy(uf_self.hostname, "hc-swtgw215as");
	strcpy(uf_self.version, "2.1.8.971");
	uf_self.uptime = 1234;
	uf_self.disc_seq = 7;
	gn = uf_disc_build(got);
	CHECK_EQ(gn, en);
	CHECK(!memcmp(got, exp, en));
}

static void pending_and_adoption(void)
{
	uint8_t nonce0;
	fk_reset_flash();
	fk_uptime = 100;
	fk_log[0] = 0;
	boot();
	CHECK(!uf_self.adopted);
	/* discovery is off unless enabled */
	fk_disc_requests = 0;
	uf_agent_init(MAC, CTRL, 8080);
	CHECK(run_until_busy(5));
	CHECK_EQ(fk_disc_requests, 0);
	uf_agent_done(UF_XR_ABORT);
	boot();
	CHECK(run_until_busy(5));
	CHECK(fk_disc_requests > 0);
	CHECK(!memcmp(fk_tcp_ip, CTRL, 4) && fk_tcp_port == 8080);
	/* unadopted inform: CBC, default key, state 1 */
	CHECK(take_request(defkey) > 0);
	CHECK_EQ(last_flags, 0x01);
	CHECK(strstr(plain, "\"model\":\"USWED35\""));
	CHECK(strstr(plain, "\"state\":1"));
	CHECK(strstr(plain, "\"default\":true"));
	CHECK(strstr(plain, "\"cfgversion\":\"?\""));
	CHECK(strstr(plain, "\"mac\":\"02:11:22:33:44:55\""));
	CHECK(strstr(plain, "\"serial\":\"021122334455\""));
	CHECK(strstr(plain, "\"mem_total\":49151,\"mem_used\":41709,"));
	CHECK(strstr(plain, "\"system-stats\":{\"cpu\":37,\"mem\":85,"));
	CHECK(strstr(plain, "\"rx_bytes\":256,\"tx_bytes\":100,"));
	/* clients go to their port, and a port without any has an empty table */
	CHECK(strstr(plain, "\"autoneg\":true,\"mac_table\":[{\"mac\":\"02:c1:03:00:00:01\",\"vlan\":1},"
			    "{\"mac\":\"02:c1:03:00:00:02\",\"vlan\":20}]},{\"port_idx\":4,"));
	CHECK(strstr(plain, "\"mac_table\":[{\"mac\":\"a8:20:66:35:07:5c\",\"vlan\":4094}]}"));
	CHECK(strstr(plain, "\"autoneg\":true,\"mac_table\":[]},{\"port_idx\":2,"));
	CHECK(strstr(plain, ",\"switch_caps\":{\"feature_caps\":108,\"stp_caps\":3,\"max_mirror_sessions\":1,\"vlan_caps\":7},\"locating\":false,\"has_temperature\":true"));
	CHECK(strstr(plain, ",\"has_temperature\":true,\"general_temperature\":41,\"overheating\":false,\"state\":"));
	/* port 5 has a forced link, the others autonegotiate */
	CHECK(strstr(plain, "\"port_idx\":5,") && strstr(strstr(plain, "\"port_idx\":5,"), "\"autoneg\":")
	      == strstr(strstr(plain, "\"port_idx\":5,"), "\"autoneg\":false,\"mac_table\""));
	CHECK(strstr(strstr(plain, "\"port_idx\":4,"), "\"autoneg\":") == strstr(strstr(plain, "\"port_idx\":4,"), "\"autoneg\":true,\"mac_table\""));
	CHECK(strstr(plain, "\"num_port\":" NPORTS_STR ","));
	CHECK(strstr(plain, "\"port_poe\":false"));
#if UF_PORT_SFP
	/* the module in the cage is reported with the SFP+ port, and only there */
	CHECK(strstr(plain, "\"media\":\"SFP+\",\"max_speed\":10000,\"speed_caps\":[1000,2500,10000],"
			    "\"sfp_found\":true,\"sfp_vendor\":\"D-LINK\",\"sfp_part\":\"DEM-311GT\","
			    "\"sfp_serial\":\"E60\\\"R28\",\"sfp_compliance\":\"1000BASE-SX\","));
	CHECK(!strstr(strstr(plain, "\"sfp_found\"") + 1, "\"sfp_found\""));
#else
	CHECK(!strstr(plain, "sfp_found"));
#endif
#if UF_POE_PORTS
	CHECK(strstr(plain, "\"port_idx\":1,\"name\":\"Port 1\""));
	CHECK(strstr(plain, "\"port_poe\":true,\"poe_caps\":3"));
	CHECK(strstr(plain, "\"num_port\":" NPORTS_STR ",\"total_max_power\":120,"));
	/* port 2 powers a class 4 device at 52 V, 74 mA; PoE is off on port 4 */
	CHECK(strstr(plain, "\"poe_mode\":\"auto\",\"poe_enable\":true,\"poe_good\":true,\"poe_class\":\"Class 4\""
			    ",\"poe_power\":\"3.84\",\"poe_voltage\":\"52.00\",\"poe_current\":\"74.00\""));
	CHECK(strstr(plain, "\"poe_mode\":\"off\",\"poe_enable\":false,\"poe_good\":false,\"poe_class\":\"Unknown\""
			    ",\"poe_power\":\"0.00\""));
#else
	CHECK(!strstr(plain, "\"port_poe\":true"));
#endif
#if UF_PORT_SFP
	CHECK(strstr(plain, "\"media\":\"SFP+\""));
#endif
	CHECK(strstr(plain, "\"port_idx\":" NPORTS_STR ","));
	CHECK(!strstr(plain, "\"port_idx\":" NPORTS_NEXT_STR ","));
	CHECK(strstr(plain, "\"tx_packets\":72057594037927936"));	/* 2^56 */
	/* two LLDP neighbours: a text port ID on port 1, a MAC address one on port 3 */
	CHECK(strstr(plain, "\"lldp_table\":[{\"chassis_id\":\"02:aa:bb:cc:dd:ee\",\"chassis_id_subtype\":\"mac\""
			    ",\"is_wired\":true,\"local_port_idx\":1,\"local_port_name\":\"Port 1\",\"port_id\":\"Port 7\"},"));
	CHECK(strstr(plain, "\"local_port_idx\":3,\"local_port_name\":\"Port 3\",\"port_id\":\"02:01:02:03:04:06\"}]}"));
	{
		FILE *f = fopen("inform_sample.json", "w");
		if (f) {
			fputs(plain, f);
			fclose(f);
		}
	}
	/* pending adoption: the controller answers 404 */
	respond_status(404);
	CHECK_EQ(uf_agent.phase, UF_AP_IDLE);
	CHECK_EQ(uf_agent.backoff, 0);
	CHECK(!uf_self.adopted);

	/* adoption push arrives under the default key */
	CHECK(run_until_busy(15));
	CHECK(take_request(defkey) > 0);
	fk_apply_count = 0;
	respond(setparam_adopt, 0);
	CHECK(uf_self.adopted);
	CHECK(uf_state.flags == (UF_SF_ADOPTED | UF_SF_GCM));
	CHECK(!memcmp(uf_state.authkey, authkey, 16));
	CHECK_EQ(fk_apply_count, 0);	/* CBC system_cfg is never applied */
	CHECK(log_has("system_cfg ignored"));
	CHECK(uf_store_slot != 0xff);
	CHECK(uf_agent.time_base != 0);
	CHECK_EQ(uf_state.epoch[7], 1);

	/* next inform is GCM under the authkey with nonce epoch 1, counter 0 */
	CHECK(run_until_busy(3));
	CHECK(take_request(authkey) > 0);
	CHECK_EQ(last_flags, 0x09);
	CHECK_EQ(last_iv[7], 1);
	CHECK_EQ(last_iv[15], 0);
	CHECK(strstr(plain, "\"state\":2"));
	CHECK(strstr(plain, "\"cfgversion\":\"?\""));
	CHECK(strstr(plain, "\"time\":"));
	/* The first configuration is on trial too: if the controller is not
	 * heard after it, the switch goes back to having none, and flash never
	 * had it */
	fk_uplink = 1;
	respond(setparam_cfg, 2);
	CHECK(uf_agent.trial);
	CHECK(!(uf_state.flags & UF_SF_PLAN));
	lose_controller();
	CHECK(!uf_agent.trial);
	CHECK_EQ(fk_applied.nv, 1);
	CHECK_EQ(fk_applied.member[0], UF_PALL);
	CHECK_EQ(uf_self.cfgversion[0], 0);
	CHECK(!(uf_state.flags & UF_SF_PLAN));
	CHECK(uf_self.adopted);
	CHECK(run_until_busy(40));
	CHECK(take_request(authkey) > 0);
	fk_apply_count = 0;
	nonce0 = last_iv[15];
	/* full provisioning under GCM */
	respond(setparam_cfg, 2);
	CHECK_EQ(fk_apply_count, 1);
	CHECK_EQ(fk_applied.nv, 2);
	CHECK_EQ(fk_applied.member[1], 0x17 | HI);
	CHECK_EQ(uf_agent.last_cfg_err, 0);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	/* the cfgversion is reported back, with the second nonce */
	CHECK(run_until_busy(3));
	CHECK(take_request(authkey) > 0);
	CHECK(strstr(plain, "\"cfgversion\":\"7066c2ce192f33b9\""));
	CHECK_EQ(last_iv[15], nonce0 + 1);
	respond("{\"_type\":\"noop\",\"interval\":30,\"server_time_in_utc\":\"1792158600000\"}", 2);
	CHECK(!uf_agent.trial);
	CHECK(uf_state.flags & UF_SF_PLAN);
	CHECK_EQ(uf_agent.interval, 30);
	CHECK_EQ(uf_agent.next_inform, fk_uptime + 30);
}

static void tamper_and_policy(void)
{
	/* The reported uplink (toward the gateway) is port 3 here; the guard still
	 * protects port 1, where the controller is */
	fk_uplink_report = 3;
	/* continues from an adopted GCM device */
	int applied = fk_apply_count;
	char bad[8192];

	CHECK(run_until_busy(40));
	take_request(authkey);
	/* tampered GCM response: rejected before parsing, nothing applied */
	{
		uint8_t iv[16] = { 1 };
		uint16_t n = (uint16_t)strlen(setparam_cfg), len;
		int h;
		uf_aes_setkey(authkey);
		memcpy(frame + 40, setparam_cfg, n);
		len = uf_tnbu_seal(frame, MAC, iv, n, 1);
		frame[40 + 100] ^= 0x20;
		h = snprintf((char *)http, sizeof(http), "HTTP/1.1 200 OK\r\nContent-Length: %u\r\n\r\n", len);
		memcpy(http + h, frame, len);
		deliver(http, (size_t)h + len);
	}
	CHECK_EQ(fk_apply_count, applied);
	CHECK_EQ(uf_tnbu_err, UF_TERR_AUTH);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");

	/* a CBC response under the default key is refused once on GCM */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond(setparam_adopt, 0);
	CHECK_EQ(uf_tnbu_err, UF_TERR_NEED_GCM);
	CHECK(!memcmp(uf_state.authkey, authkey, 16));

	/* config that cuts the uplink (port 1) off VLAN 1 is rejected whole */
	CHECK(run_until_busy(40));
	take_request(authkey);
	snprintf(bad, sizeof(bad), "{\"_type\":\"setparam\",\"cfgversion\":\"bad1\",\"system_cfg\":\""
		 "switch.vlan.1.id=1\\nswitch.vlan.1.mode=untagged\\nswitch.vlan.1.port.1.mode=exclude\\n"
		 "switch.vlan.2.id=2\\nswitch.vlan.2.mode=untagged\\n\"}");
	respond(bad, 2);
	CHECK_EQ(fk_apply_count, applied);
	CHECK_EQ(uf_agent.last_cfg_err, UF_CE_PROTECT_VLAN);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");

	/* hardware apply failure: cfgversion is not acknowledged */
	CHECK(run_until_busy(40));
	take_request(authkey);
	fk_apply_result = UF_AE_VERIFY;
	snprintf(bad, sizeof(bad), "{\"_type\":\"setparam\",\"cfgversion\":\"hwfail\",\"system_cfg\":\""
		 "switch.vlan.1.id=1\\nswitch.vlan.1.mode=untagged\\n\"}");
	respond(bad, 2);
	fk_apply_result = 0;
	CHECK_EQ(uf_agent.last_apply_err, UF_AE_VERIFY);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");

	/* firmware upgrade: nothing installed, the requested version is reported from now on */
	CHECK(run_until_busy(40));
	take_request(authkey);
	CHECK(strstr(plain, "\"version\":\"2.1.8.971\""));
	fk_log[0] = 0;
	respond("{\"_type\":\"upgrade\",\"url\":\"http://x/fw.bin\",\"version\":\"2.1.9.100\",\"md5sum\":\"00\"}", 2);
	CHECK(log_has("upgrade request accepted, nothing installed, now reporting 2.1.9.100"));
	CHECK(uf_self.adopted);
	CHECK_STR(uf_state.fwver, "2.1.9.100");
	CHECK(run_until_busy(3));
	take_request(authkey);
	CHECK(strstr(plain, "\"version\":\"2.1.9.100\""));
	/* malformed version: ignored */
	fk_log[0] = 0;
	respond("{\"_type\":\"upgrade\",\"url\":\"http://x/fw.bin\",\"version\":\"2.1.9; rm\"}", 2);
	CHECK(log_has("firmware upgrade request ignored"));
	CHECK_STR(uf_self.version, "2.1.9.100");
	/* unknown types and commands are logged and ignored */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"cmd\",\"cmd\":\"cable-test\"}", 2);
	CHECK(log_has("command ignored: cable-test"));
	/* locate, PoE power cycle and restart, as Network 10.6.109 sends them */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"cmd\",\"cmd\":\"set-locate\",\"device_id\":\"6b0b\",\"time\":1795889287556}", 2);
	CHECK_EQ(fk_locate, 1);
	/* reported, so that the controller offers to stop it */
	CHECK(run_until_busy(40));
	take_request(authkey);
	CHECK(strstr(plain, ",\"locating\":true,"));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"cmd\",\"cmd\":\"unset-locate\"}", 2);
	CHECK_EQ(fk_locate, 0);
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"cmd\",\"cmd\":\"power-cycle\",\"port\":2,\"device_id\":\"6b0b\"}", 2);
#if UF_POE_PORTS
	CHECK_EQ(fk_cycle_port, 2);
	CHECK(run_until_busy(40));
	take_request(authkey);
	fk_cycle_port = 0;
	respond("{\"_type\":\"cmd\",\"cmd\":\"power-cycle\",\"port\":9}", 2);
	CHECK_EQ(fk_cycle_port, 0);		/* not a PoE port */
#else
	CHECK(log_has("command ignored: power-cycle"));
#endif
	/* not authenticated: no command and no restart */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"cmd\",\"cmd\":\"set-locate\"}", 1);
	CHECK_EQ(fk_locate, 0);
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"reboot\",\"reboot_type\":\"soft\"}", 1);
	CHECK_EQ(fk_reboots, 0);
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"reboot\",\"reboot_type\":\"soft\"}", 2);
	CHECK_EQ(fk_reboots, 1);
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"brand-new\"}", 2);
	CHECK(log_has("unknown response type ignored: brand-new"));
	CHECK(uf_self.adopted);
	fk_uplink_report = 0;
}

static void oversize(void)
{
	static char big[UF_RX_SIZE + 3000];
	int o;

	CHECK(run_until_busy(40));
	take_request(authkey);
	o = snprintf(big, sizeof(big), "{\"_type\":\"setparam\",\"cfgversion\":\"huge\",\"system_cfg\":\"");
	while (o < UF_RX_SIZE + 800)
		o += snprintf(big + o, sizeof(big) - o, "switch.port.1.name=Port 1\\n");
	snprintf(big + o, sizeof(big) - o, "\"}");
	int before = fk_apply_count;
	fk_log[0] = 0;
	respond(big, 2);
	CHECK_EQ(uf_agent.n_oversize, 1);
	CHECK(uf_agent.last_oversize > UF_RX_SIZE);
	CHECK(log_has("response larger than buffer"));
	CHECK_EQ(fk_apply_count, before);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK(uf_self.adopted);
}

/* Network 10.6.109 answered a stale cfgversion with a full push whose
 * top-level cfgversion was "?"; the version comes from mgmt_cfg */
static void stale_cfgversion_push(void)
{
	char msg[1024];

	CHECK(run_until_busy(40));
	take_request(authkey);
	snprintf(msg, sizeof(msg), "{\"_type\":\"setparam\",\"cfgversion\":\"?\",\"mgmt_cfg\":\"cfgversion=7066c2ce192f33b9\\n"
		 "use_aes_gcm=true\\n\",\"system_cfg\":\"switch.vlan.1.id=1\\nswitch.vlan.1.mode=untagged\\n"
		 "switch.vlan.2.id=2\\nswitch.vlan.2.mode=exclude\\nswitch.port.2.pvid=2\\nswitch.vlan.1.port.2.mode=exclude\\n"
		 "switch.vlan.2.port.2.mode=untagged\\nswitch.port.3.pvid=2\\nswitch.vlan.1.port.3.mode=tagged\\n"
		 "switch.vlan.2.port.3.mode=untagged\\nswitch.vlan.2.port.5.mode=untagged\\nswitch.vlan.1.port.5.mode=tagged\\n"
		 "switch.port.5.pvid=2\\nswitch.vlan.2.port.1.mode=tagged\\n\"}");
	respond(msg, 2);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	confirm_cfg();
	CHECK_STR(uf_state.cfgversion, "7066c2ce192f33b9");
	/* without any usable version nothing is claimed */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"setparam\",\"cfgversion\":\"?\",\"system_cfg\":\"switch.vlan.1.id=1\\n"
		"switch.vlan.1.mode=untagged\\nswitch.vlan.2.id=2\\nswitch.vlan.2.mode=exclude\\nswitch.port.2.pvid=2\\n"
		"switch.vlan.1.port.2.mode=exclude\\nswitch.vlan.2.port.2.mode=untagged\\nswitch.port.3.pvid=2\\n"
		"switch.vlan.1.port.3.mode=tagged\\nswitch.vlan.2.port.3.mode=untagged\\nswitch.vlan.2.port.5.mode=untagged\\n"
		"switch.vlan.1.port.5.mode=tagged\\nswitch.port.5.pvid=2\\nswitch.vlan.2.port.1.mode=tagged\\n\"}", 2);
	CHECK_EQ(uf_self.cfgversion[0], 0);
	/* restore the golden config for the reboot test */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond(setparam_cfg, 2);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	confirm_cfg();
}

#define CFG_B_BODY "switch.vlan.1.id=1\\nswitch.vlan.1.mode=untagged\\nswitch.port.2.name=trial\\n"

/* Pushes a small configuration with the given version in the response to the next inform */
static void push_cfg(const char *ver, const char *extra)
{
	char msg[1024];

	CHECK(run_until_busy(40));
	take_request(authkey);
	snprintf(msg, sizeof(msg), "{\"_type\":\"setparam\",\"cfgversion\":\"%s\",\"mgmt_cfg\":\"cfgversion=%s\\n"
		 "use_aes_gcm=true\\n\",\"system_cfg\":\"" CFG_B_BODY "%s\"}", ver, ver, extra);
	respond(msg, 2);
}

/* No inform gets through for as long as a trial lasts */
static void lose_controller(void)
{
	uint32_t until = fk_uptime + UF_TRIAL_SECS + 2 * UF_TRIAL_RETRY + UF_XFER_TIMEOUT;

	while (fk_uptime < until) {
		if (run_until_busy(1))
			uf_agent_done(UF_XR_CONNECT);
	}
}

/*
 * A configuration that replaces another one is on trial until an inform gets
 * through. Until then flash keeps the earlier one, and without an inform the
 * earlier one is applied again.
 */
static void trial_and_rollback(void)
{
	int applies;
	uint8_t rb = uf_agent.n_rollback;

	/* confirmed by the next answer of the controller */
	push_cfg("bbbbbbbbbbbbbbb1", "");
	CHECK(uf_agent.trial);
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb1");
	CHECK_STR(uf_state.cfgversion, "7066c2ce192f33b9");
	CHECK_EQ(fk_applied.nv, 1);
	fk_log[0] = 0;
	confirm_cfg();
	CHECK(log_has("config confirmed"));
	CHECK_STR(uf_state.cfgversion, "bbbbbbbbbbbbbbb1");
	CHECK_EQ(uf_agent.n_rollback, rb + 0);

	/* the controller is gone after the next one: back to the one before */
	push_cfg("bbbbbbbbbbbbbbb2", "switch.vlan.2.id=2\\nswitch.vlan.2.mode=tagged\\n");
	CHECK(uf_agent.trial);
	CHECK_EQ(fk_applied.nv, 2);
	fk_log[0] = 0;
	lose_controller();
	CHECK(!uf_agent.trial);
	CHECK_EQ(uf_agent.n_rollback, rb + 1);
	CHECK(log_has("no contact with the controller since config bbbbbbbbbbbbbbb2"));
	CHECK(log_has("earlier config applied again, cfgversion bbbbbbbbbbbbbbb1"));
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb1");
	CHECK_STR(uf_state.cfgversion, "bbbbbbbbbbbbbbb1");
	CHECK_EQ(fk_applied.nv, 1);
	/* it reports the earlier version, so the controller sends the same again:
	 * tried a second time, then refused */
	push_cfg("bbbbbbbbbbbbbbb2", "switch.vlan.2.id=2\\nswitch.vlan.2.mode=tagged\\n");
	CHECK(strstr(plain, "\"cfgversion\":\"bbbbbbbbbbbbbbb1\""));
	CHECK(uf_agent.trial);
	lose_controller();
	CHECK_EQ(uf_agent.n_rollback, rb + 2);
	CHECK_EQ(fk_applied.nv, 1);
	applies = fk_apply_count;
	fk_log[0] = 0;
	push_cfg("bbbbbbbbbbbbbbb2", "switch.vlan.2.id=2\\nswitch.vlan.2.mode=tagged\\n");
	CHECK(!uf_agent.trial);
	CHECK_EQ(fk_apply_count, applies);
	CHECK_EQ(uf_agent.last_cfg_err, UF_CE_ROLLED_BACK);
	CHECK(log_has("config refused, it cut off the controller before: bbbbbbbbbbbbbbb2"));
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb1");
	/* said once, not with every answer */
	fk_log[0] = 0;
	push_cfg("bbbbbbbbbbbbbbb2", "switch.vlan.2.id=2\\nswitch.vlan.2.mode=tagged\\n");
	CHECK(!log_has("config refused"));
	CHECK_EQ(fk_apply_count, applies);

	/* a changed configuration is taken; this one mirrors port 4 to port 3
	 * and has two ports in an aggregate, which is accepted and not applied */
	fk_log[0] = 0;
	push_cfg("bbbbbbbbbbbbbbb3", "switch.port.3.opmode=mirror\\nswitch.port.3.mirror_port=4\\n"
		 "switch.port.1.opmode=aggregate\\nswitch.port.1.lag=1\\nswitch.port.5.opmode=aggregate\\nswitch.port.5.lag=1\\n");
	CHECK_EQ(fk_apply_count, applies + 1);
	CHECK(uf_agent.trial);
	CHECK_EQ(fk_applied.mirror_dst, 3);
	CHECK_EQ(fk_applied.mirror_src, 4);
	CHECK(log_has("link aggregation is not supported, ports that stay separate: 2"));
	confirm_cfg();
	CHECK_STR(uf_state.cfgversion, "bbbbbbbbbbbbbbb3");
	CHECK(run_until_busy(40));
	take_request(authkey);
	CHECK(strstr(plain, "\"port_idx\":3,") && strstr(strstr(plain, "\"port_idx\":3,"), "\"op_mode\":")
	      == strstr(strstr(plain, "\"port_idx\":3,"), "\"op_mode\":\"mirror\",\"mirror_port_idx\":4,\"rx_multicast\":"));
	CHECK(strstr(strstr(plain, "\"port_idx\":4,"), "\"op_mode\":") == strstr(strstr(plain, "\"port_idx\":4,"), "\"op_mode\":\"switch\""));
	CHECK(strstr(strstr(plain, "\"port_idx\":1,"), "\"op_mode\":") == strstr(strstr(plain, "\"port_idx\":1,"), "\"op_mode\":\"switch\""));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);

	/* a rejected configuration names its line */
	fk_log[0] = 0;
	push_cfg("bbbbbbbbbbbbbbb4", "switch.port.2.opmode=routed\\n");
	CHECK_EQ(uf_agent.last_cfg_err, UF_CE_OPMODE);
	CHECK(log_has("rejected line: switch.port.2.opmode=routed"));
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb3");

	/* a restart during a trial comes up with the confirmed configuration */
	push_cfg("bbbbbbbbbbbbbbb5", "");
	CHECK(uf_agent.trial);
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb5");
	boot();
	CHECK(!uf_agent.trial);
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb3");
	CHECK_EQ(fk_applied.mirror_dst, 3);

	/* a static address that does not reach the controller: back to DHCP, and
	 * flash never had it */
	confirm_cfg();
	push_cfg("bbbbbbbbbbbbbbb6", "netconf.1.ip=192.0.2.77\\nnetconf.1.netmask=255.255.255.0\\n"
		 "route.1.gateway=192.0.2.1\\nresolv.nameserver.1.ip=192.0.2.1\\n");
	CHECK(uf_agent.trial);
	CHECK_EQ(fk_applied.net.fixed, 1);
	CHECK(!memcmp(fk_applied.net.ip, "\xc0\x00\x02\x4d", 4));
	fk_ip_ready = 0;	/* and with it the address is gone for good */
	lose_controller();
	fk_ip_ready = 1;
	CHECK(!uf_agent.trial);
	CHECK_EQ(fk_applied.net.fixed, 0);
	CHECK_STR(uf_self.cfgversion, "bbbbbbbbbbbbbbb3");
	boot();
	CHECK_EQ(fk_applied.net.fixed, 0);
	/* one that does is kept across a restart, with the management VLAN */
	push_cfg("bbbbbbbbbbbbbbb7", "netconf.1.ip=192.0.2.77\\nnetconf.1.netmask=255.255.255.0\\n"
		 "switch.managementvlan=20\\nswitch.vlan.2.id=20\\nswitch.vlan.2.mode=tagged\\n");
	CHECK_EQ(uf_agent.last_cfg_err, 0);
	confirm_cfg();
	memset(&fk_applied, 0, sizeof(fk_applied));
	boot();
	CHECK_EQ(fk_applied.net.fixed, 1);
	CHECK(!memcmp(fk_applied.net.mask, "\xff\xff\xff\x00", 4));
	CHECK_EQ(fk_applied.mgmt_vlan, 20);

	/* restore the golden config for the reboot test */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond(setparam_cfg, 2);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK_EQ(fk_applied.mirror_dst, 0);
	CHECK_EQ(fk_applied.net.fixed, 0);
	CHECK_EQ(fk_applied.mgmt_vlan, 1);
	confirm_cfg();
}

static void reboot_resumes(void)
{
	uint8_t epoch_before = uf_state.epoch[7];
	int applies = fk_apply_count;

	fk_uptime = 5;
	memset(&fk_applied, 0, sizeof(fk_applied));
	boot();
	CHECK(uf_self.adopted);
	/* the stored plan is applied at boot and its cfgversion reported, since the
	 * controller answers a rebooted device's "?" with noop */
	CHECK_EQ(fk_apply_count, applies + 1);
	CHECK_EQ(fk_applied.nv, 2);
	CHECK_EQ(fk_applied.member[1], 0x17 | HI);
	CHECK_EQ(fk_applied.pvid[1], 2);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK(run_until_busy(5));
	CHECK(take_request(authkey) > 0);
	CHECK_EQ(last_flags, 0x09);
	CHECK_EQ(last_iv[7], epoch_before + 1);
	CHECK_EQ(last_iv[15], 0);
	CHECK(strstr(plain, "\"cfgversion\":\"7066c2ce192f33b9\""));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK_EQ(fk_apply_count, applies + 1);
}

/* A record written before forced links and the global settings existed keeps its plan */
static void old_plan_kept(void)
{
	static uint8_t rec[UF_REC_LEN];
	uint16_t old = (uint16_t)offsetof(struct uf_plan, link);
	uint16_t old2 = (uint16_t)offsetof(struct uf_plan, isolated);
	uint32_t crc;

	/* the layout before isolation and the rate limits */
	uf_live.link[2] = UF_LK_100;
	uf_live.isolated = 0x04;
	uf_store_encode(rec);
	rec[6] = (uint8_t)(old2 >> 8);
	rec[7] = (uint8_t)old2;
	memset(rec + 96 + old2, 0, sizeof(struct uf_plan) - old2);
	crc = uf_crc32(rec, UF_REC_LEN - 4);
	rec[UF_REC_LEN - 4] = (uint8_t)(crc >> 24); rec[UF_REC_LEN - 3] = (uint8_t)(crc >> 16);
	rec[UF_REC_LEN - 2] = (uint8_t)(crc >> 8); rec[UF_REC_LEN - 1] = (uint8_t)crc;
	memset(&uf_plan, 0xee, sizeof(uf_plan));
	CHECK(uf_store_decode(rec));
	CHECK(uf_state.flags & UF_SF_PLAN);
	CHECK(uf_store_old_plan);
	CHECK_EQ(uf_plan.link[2], UF_LK_100);
	CHECK_EQ(uf_plan.isolated, 0);
	CHECK_EQ(uf_plan.storm[2][0], 0);
	uf_live.isolated = 0;

	uf_live.link[2] = UF_LK_100;
	uf_live.m.jumbo = 1;
	uf_store_encode(rec);
	rec[6] = (uint8_t)(old >> 8);
	rec[7] = (uint8_t)old;
	memset(rec + 96 + old, 0, sizeof(struct uf_plan) - old);
	crc = uf_crc32(rec, UF_REC_LEN - 4);
	rec[UF_REC_LEN - 4] = (uint8_t)(crc >> 24); rec[UF_REC_LEN - 3] = (uint8_t)(crc >> 16);
	rec[UF_REC_LEN - 2] = (uint8_t)(crc >> 8); rec[UF_REC_LEN - 1] = (uint8_t)crc;
	memset(&uf_plan, 0xee, sizeof(uf_plan));
	CHECK(uf_store_decode(rec));
	CHECK(uf_state.flags & UF_SF_PLAN);
	CHECK_EQ(uf_plan.nv, 2);
	CHECK_EQ(uf_plan.pvid[1], 2);
	CHECK_EQ(uf_plan.link[2], UF_LK_AUTO);
	CHECK_EQ(uf_plan.m.jumbo, 0);
	CHECK_EQ(uf_plan.m.stp, UF_STP_UNSET);
	CHECK_EQ(uf_plan.m.syslog_port, 514);
	CHECK(uf_store_old_plan);
	/* booted from it, the device reports a version the controller does not know,
	 * which makes the controller send its configuration again */
	fk_reset_flash();
	uh_flash_write(UF_STORE_SLOT_A, rec, UF_REC_LEN);
	boot();
	CHECK(uf_self.adopted);
	CHECK_EQ(fk_applied.pvid[1], 2);
	CHECK_STR(uf_self.cfgversion, "up");
	CHECK(run_until_busy(5));
	take_request(authkey);
	CHECK(strstr(plain, "\"cfgversion\":\"up\""));
	respond(setparam_cfg, 2);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK(run_until_busy(5));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	/* the record written by that apply has the current layout */
	boot();
	CHECK(!uf_store_old_plan);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK(run_until_busy(5));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	uf_store_encode(rec);
	rec[6] = (uint8_t)(old >> 8);
	rec[7] = (uint8_t)old;
	/* any other length is still dropped */
	rec[7]--;
	crc = uf_crc32(rec, UF_REC_LEN - 4);
	rec[UF_REC_LEN - 4] = (uint8_t)(crc >> 24); rec[UF_REC_LEN - 3] = (uint8_t)(crc >> 16);
	rec[UF_REC_LEN - 2] = (uint8_t)(crc >> 8); rec[UF_REC_LEN - 1] = (uint8_t)crc;
	CHECK(uf_store_decode(rec));
	CHECK(!(uf_state.flags & UF_SF_PLAN));
	/* back to the stored state */
	uf_live.link[2] = UF_LK_AUTO;
	uf_live.m.jumbo = 0;
	uf_store_load();
	CHECK(uf_state.flags & UF_SF_PLAN);
}

#if UF_NPORTS <= 5
/* Up to the build without a static address the record of the five-port
 * shape was 512 bytes. Such a record is still read, plan included. */
static void short_record_kept(void)
{
	static uint8_t rec[UF_REC_LEN];
	uint16_t old = (uint16_t)offsetof(struct uf_plan, net);
	uint32_t crc;

	uf_store_encode(rec);
	rec[6] = (uint8_t)(old >> 8);
	rec[7] = (uint8_t)old;
	memset(rec + 96 + old, 0, 508 - 96 - old);
	crc = uf_crc32(rec, 508);
	rec[508] = (uint8_t)(crc >> 24); rec[509] = (uint8_t)(crc >> 16);
	rec[510] = (uint8_t)(crc >> 8); rec[511] = (uint8_t)crc;
	memset(rec + 512, 0xff, UF_REC_LEN - 512);
	fk_reset_flash();
	uh_flash_write(UF_STORE_SLOT_B, rec, UF_REC_LEN);
	memset(&fk_applied, 0xee, sizeof(fk_applied));
	boot();
	CHECK(uf_self.adopted);
	CHECK_EQ(uf_store_slot, 1);
	CHECK(uf_store_old_plan);
	CHECK_EQ(fk_applied.nv, 2);
	CHECK_EQ(fk_applied.pvid[1], 2);
	CHECK_EQ(fk_applied.net.fixed, 0);
	/* the controller sends its configuration again; the records written
	 * from here on have the current size */
	CHECK(run_until_busy(5));
	take_request(authkey);
	respond(setparam_cfg, 2);
	CHECK(run_until_busy(5));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK(fk_flash[UF_STORE_SLOT_A + UF_REC_LEN - 1] != 0xff || fk_flash[UF_STORE_SLOT_A + UF_REC_LEN - 2] != 0xff);
	CHECK(fk_flash[UF_STORE_SLOT_B + UF_REC_LEN - 1] != 0xff || fk_flash[UF_STORE_SLOT_B + UF_REC_LEN - 2] != 0xff);
	boot();
	CHECK(!uf_store_old_plan);
	CHECK_STR(uf_self.cfgversion, "7066c2ce192f33b9");
	CHECK(run_until_busy(5));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
}
#endif

/* The checksum of the firmware image, bit by bit */
static uint16_t crc16_bits(uint16_t crc, const uint8_t *p, size_t n)
{
	while (n--) {
		crc ^= *p++;
		for (int i = 0; i < 8; i++)
			crc = crc & 1 ? (crc >> 1) ^ 0xa001 : crc >> 1;
	}
	return crc;
}

static uint8_t image[UF_UPG_SIZE];

/* A 512 KiB image as the build makes one: it starts with 00 40 and its
 * checksum is 0xb001. An image for this board has the marker of this build. */
static void make_image(int marker)
{
	uint32_t x = 12345;
	uint16_t crc;

	for (size_t i = 0; i < sizeof(image); i++) {
		x = x * 1103515245u + 12345u;
		image[i] = (uint8_t)(x >> 16);
	}
	image[0] = 0x00;
	image[1] = 0x40;
	if (marker)
		memcpy(image + 0x31ff0, uf_upg_marker, strlen(uf_upg_marker));
	crc = crc16_bits(0, image, sizeof(image) - 2);
	for (uint32_t v = 0; v < 0x10000; v++) {
		image[sizeof(image) - 2] = (uint8_t)v;
		image[sizeof(image) - 1] = (uint8_t)(v >> 8);
		if (crc16_bits(crc, image + sizeof(image) - 2, 2) == 0xb001)
			return;
	}
	CHECK(0);
}

/* The web server answers the download: the header, then the first cut bytes
 * of the body in odd pieces. With cut short of n the connection is lost. */
static void serve(const char *hdr, const uint8_t *body, size_t n, size_t cut)
{
	size_t off = 0, step = 7;
	uint8_t st = uf_agent_rx((const uint8_t *)hdr, (uint16_t)strlen(hdr));

	while (off < cut && st < UF_RS_DONE) {
		size_t k = cut - off < step ? cut - off : step;
		st = uf_agent_rx(body + off, (uint16_t)k);
		off += k;
		step = step * 3 % 1400 + 1;
	}
	uf_agent_done(st == UF_RS_DONE ? UF_XR_OK : UF_XR_ABORT);
	(void)n;
}

#define HDR_IMAGE "HTTP/1.1 200 OK\r\nServer: test\r\nContent-Type: application/octet-stream\r\nContent-Length: 524288\r\n\r\n"

/* The controller names a URL, the reply to which is the next thing received */
static void ask_upgrade(const char *fields)
{
	char msg[512];

	CHECK(run_until_busy(40));
	take_request(authkey);
	snprintf(msg, sizeof(msg), "{\"_type\":\"upgrade\",%s}", fields);
	fk_log[0] = 0;
	respond(msg, 2);
}

static int staged(void)
{
	return fk_flash[FK_FW_START] == 0x00 && fk_flash[FK_FW_START + 1] == 0x40;
}

/*
 * An upgrade request with a plain http URL to an address: the image is
 * downloaded into the staging area, where the boot code finds it only when
 * it is complete, intact and built for this board.
 */
static void firmware_upgrade(void)
{
	int opens, reboots = fk_reboots;
	static const char want[] = "GET /dl/fw.bin?x=1 HTTP/1.1\r\nHost: 192.0.2.9:8080\r\nConnection: close\r\n\r\n";

	CHECK_STR(uf_state.fwver, "2.1.9.100");		/* from the upgrade that installed nothing */
	make_image(1);
	opens = fk_tcp_opens;
	/* as the controller sends it for "upgrade-external"; JSON may escape the slashes */
	ask_upgrade("\"version\":\"unknown\",\"url\":\"http:\\/\\/192.0.2.9:8080\\/dl\\/fw.bin?x=1\"");
	CHECK_EQ(fk_tcp_opens, opens + 1);	/* the inform; the download starts from the main loop */
	CHECK(run_until_busy(2));
	CHECK_EQ(fk_tcp_opens, opens + 2);
	CHECK(!memcmp(fk_tcp_ip, "\xc0\x00\x02\x09", 4));
	CHECK_EQ(fk_tcp_port, 8080);
	CHECK_EQ(uf_xfer.len, sizeof(want) - 1);
	CHECK(!memcmp(uf_xfer.buf, want, sizeof(want) - 1));
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image));
	CHECK_EQ(fk_fw_commits, 1);
	CHECK(!memcmp(fk_flash + FK_FW_START, image, sizeof(image)));
	CHECK_EQ(fk_reboots, reboots + 1);
	CHECK(log_has("firmware image stored, restarting to install it"));
	/* the new firmware reports its own version */
	CHECK_STR(uf_state.fwver, "");
	boot();
	CHECK_STR(uf_self.version, "2.1.8.971");

	/* an image without the marker of this board: not for us */
	make_image(0);
	ask_upgrade("\"version\":\"unknown\",\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	CHECK_EQ(fk_tcp_port, 80);
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image));
	CHECK_EQ(fk_fw_commits, 1);
	CHECK(!staged());
	CHECK_EQ(fk_reboots, reboots + 1);
	CHECK(log_has("firmware download failed, reason 6"));
	/* informs go on */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);

	/* one damaged byte */
	make_image(1);
	image[0x40000] ^= 0x10;
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image));
	CHECK(!staged());
	CHECK(log_has("firmware download failed, reason 5"));

	/* the connection is lost half way */
	make_image(1);
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image) / 2);
	CHECK(!staged());
	CHECK(log_has("firmware download failed, reason 4"));
	CHECK_EQ(fk_fw_commits, 1);

	/* the server has no such file */
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	opens = fk_fw_opens;
	serve("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\n", (const uint8_t *)"not found", 9, 9);
	CHECK(log_has("firmware download failed, reason 7"));
	CHECK_EQ(fk_fw_opens, opens);
	/* with a version in the request that is the controller's own firmware,
	 * which is an upgrade in name whether or not the file can be had */
	ask_upgrade("\"version\":\"7.1.25\",\"url\":\"http://192.0.2.1:8080/dl/gone.bin\"");
	CHECK(run_until_busy(2));
	serve("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\n", (const uint8_t *)"not found", 9, 9);
	CHECK_STR(uf_state.fwver, "7.1.25");
	/* the connection is refused after the attempt started */
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	uf_agent_done(UF_XR_ABORT);
	CHECK(log_has("firmware download failed, reason 8"));

	/* no web server there */
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	fk_tcp_ok = 0;
	CHECK(!run_until_busy(2));
	fk_tcp_ok = 1;
	CHECK(log_has("firmware download failed, reason 8"));

	/* firmware of the real device, from the controller's own cache: given up
	 * at its first bytes, and its version is reported as before so the
	 * controller does not send it every night */
	memcpy(image, "UBNT", 4);
	ask_upgrade("\"version\":\"7.1.26\",\"url\":\"http://192.0.2.1:8080/dl/firmware/USWED37/7.1.26/fw.bin\"");
	CHECK(run_until_busy(2));
	opens = fk_fw_opens;
	serve("HTTP/1.1 200 OK\r\nContent-Length: 20971520\r\n\r\n", image, sizeof(image), 3000);
	CHECK_EQ(fk_fw_opens, opens);
	CHECK(!staged());
	CHECK(log_has("upgrade request accepted, nothing installed, now reporting 7.1.26"));
	CHECK_STR(uf_state.fwver, "7.1.26");
	/* the right length, and still not one of ours */
	ask_upgrade("\"version\":\"7.1.27\",\"url\":\"http://192.0.2.1:8080/fw.bin\"");
	CHECK(run_until_busy(2));
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image));
	CHECK(!staged());
	CHECK_STR(uf_state.fwver, "7.1.27");

	/* a URL that cannot be fetched and no version to report: nothing happens */
	opens = fk_tcp_opens;
	ask_upgrade("\"version\":\"unknown\",\"url\":\"https://192.0.2.9/fw.bin\"");
	CHECK(log_has("firmware upgrade request ignored"));
	ask_upgrade("\"url\":\"http://fw.example.org/fw.bin\"");
	CHECK(log_has("firmware upgrade request ignored"));
	ask_upgrade("\"url\":\"http://192.0.2.9\"");
	CHECK(log_has("firmware upgrade request ignored"));
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK_EQ(fk_tcp_opens, opens + 4);	/* informs only */

	/* a switch without a staging area */
	make_image(1);
	fk_fw_ok = 0;
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(run_until_busy(2));
	serve(HDR_IMAGE, image, sizeof(image), sizeof(image));
	fk_fw_ok = 1;
	CHECK(!staged());
	CHECK(log_has("firmware download failed, reason 3"));

	/* an upgrade request is an answer of the controller like any other: it
	 * confirms a configuration on trial, so no trial runs during a download */
	push_cfg("cccccccccccccc01", "");
	CHECK(uf_agent.trial);
	ask_upgrade("\"url\":\"http://192.0.2.9/fw.bin\"");
	CHECK(!uf_agent.trial);
	CHECK(run_until_busy(2));
	serve("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", image, 0, 0);
	CHECK_STR(uf_self.cfgversion, "cccccccccccccc01");

	/* back to the golden configuration, the version of the earlier tests and
	 * an empty staging area */
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond(setparam_cfg, 2);
	confirm_cfg();
	ask_upgrade("\"version\":\"2.1.9.100\",\"url\":\"http://x/fw.bin\"");
	CHECK_STR(uf_state.fwver, "2.1.9.100");
	memset(fk_flash + FK_FW_START, 0xff, UF_UPG_SIZE);
}

/* The controller got another address. The operator gives it, and the adopted
 * device informs there with its key, also after a restart. */
static void controller_moved(void)
{
	static const uint8_t moved[4] = { 192, 0, 2, 77 };

	CHECK(uf_self.adopted);
	CHECK(run_until_busy(40));
	CHECK(!memcmp(fk_tcp_ip, CTRL, 4));
	uf_agent_done(UF_XR_ABORT);	/* nobody there any more */
	CHECK(uf_agent_ctrl(moved, 8081));
	CHECK(uf_self.adopted);
	CHECK(run_until_busy(40));
	CHECK(!memcmp(fk_tcp_ip, moved, 4) && fk_tcp_port == 8081);
	CHECK(strstr((char *)uf_xfer.buf, "\r\nHost: 192.0.2.77:8081\r\n"));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	boot();		/* started with the old address, as the glue does */
	CHECK(uf_self.adopted);
	CHECK(run_until_busy(5));
	CHECK(!memcmp(fk_tcp_ip, moved, 4) && fk_tcp_port == 8081);
	CHECK(strstr((char *)uf_xfer.buf, "\r\nHost: 192.0.2.77:8081\r\n"));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	/* and back, for the tests that follow */
	CHECK(uf_agent_ctrl(CTRL, 8080));
}

/* An adopted device that gets no answer looks for its controller: it sends
 * discovery packets and tries the addresses that the glue finds. Only an
 * authenticated answer makes an address the new one. */
static void controller_lost(void)
{
	static const uint8_t wrong[4] = { 192, 0, 2, 50 }, moved[4] = { 192, 0, 2, 78 };
	static const uint8_t none[4] = { 0, 0, 0, 0 };

	CHECK(uf_self.adopted);
	uf_agent.discovery = 0;
	fk_disc_requests = 0;
	for (int i = 0; i < UF_LOST_TRIES; i++) {
		CHECK(!uf_agent_lost());
		uf_agent_try(moved);	/* not lost: no effect */
		CHECK(run_until_busy(200));
		CHECK(!memcmp(fk_tcp_ip, CTRL, 4));
		uf_agent_done(UF_XR_ABORT);
	}
	CHECK_EQ(fk_disc_requests, 0);
	CHECK(uf_agent_lost());
	/* no address, or the one it has: nothing to try */
	uf_agent_try(none);
	uf_agent_try(CTRL);
	CHECK(uf_agent_lost());
	/* nobody at the address */
	uf_agent_try(wrong);
	CHECK(!uf_agent_lost());
	CHECK(run_until_busy(2));
	CHECK(!memcmp(fk_tcp_ip, wrong, 4));
	CHECK(fk_disc_requests > 0);	/* lost: discovery packets go out */
	uf_agent_done(UF_XR_ABORT);
	CHECK(!memcmp(uf_state.ctrl_ip, CTRL, 4));
	CHECK(uf_agent_lost());
	/* somebody without the key */
	uf_agent_try(wrong);
	CHECK(run_until_busy(2));
	respond("{\"_type\":\"noop\",\"interval\":10}", 0);
	CHECK(!memcmp(uf_state.ctrl_ip, CTRL, 4));
	CHECK(uf_agent_lost());
	uf_agent_try(wrong);
	CHECK(run_until_busy(2));
	respond_status(200);
	CHECK(!memcmp(uf_state.ctrl_ip, CTRL, 4));
	CHECK(uf_agent_lost());
	/* the controller */
	uf_agent_try(moved);
	CHECK(run_until_busy(2));
	CHECK(!memcmp(fk_tcp_ip, moved, 4));
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK(!memcmp(uf_state.ctrl_ip, moved, 4));
	CHECK(!uf_agent_lost());
	CHECK_EQ(uf_agent.lost, 0);
	CHECK(uf_self.adopted);
	fk_disc_requests = 0;
	boot();		/* the new address is in the flash */
	uf_agent.discovery = 0;
	CHECK(run_until_busy(5));
	CHECK(!memcmp(fk_tcp_ip, moved, 4));
	CHECK_EQ(fk_disc_requests, 0);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	/* back, for the tests that follow */
	CHECK(uf_agent_ctrl(CTRL, 8080));
	uf_agent.discovery = 1;
}

static void forget(void)
{
	uint8_t epoch[8];

	/* an authenticated reset clears the adoption */
	CHECK(run_until_busy(40));
	take_request(authkey);
	memcpy(epoch, uf_state.epoch, 8);
	CHECK_STR(uf_self.version, "2.1.9.100");	/* survived the reboot */
	respond("{\"_type\":\"setdefault\"}", 2);
	CHECK(!uf_self.adopted);
	CHECK_EQ(uf_state.flags, 0);
	CHECK_STR(uf_self.version, "2.1.8.971");	/* back to the built-in version */
	/* ports are back to VLAN 1 untagged, PVID 1, enabled */
	CHECK_EQ(fk_applied.nv, 1);
	CHECK_EQ(fk_applied.vid[0], 1);
	CHECK_EQ(fk_applied.member[0], UF_PALL);
	CHECK_EQ(fk_applied.tagged[0], 0);
	CHECK_EQ(fk_applied.pvid[2], 1);
	CHECK_EQ(fk_applied.enable, UF_PALL);
	CHECK_EQ(uf_state.cfgversion[0], 0);
	CHECK(!memcmp(uf_state.epoch, epoch, 8));
	/* survives a reboot as unadopted, with the epoch kept */
	boot();
	CHECK(!uf_self.adopted);
	CHECK(!memcmp(uf_state.epoch, epoch, 8));
	CHECK(run_until_busy(5));
	CHECK(take_request(defkey) > 0);
	CHECK_EQ(last_flags, 0x01);
	/* an unauthenticated reset while adopted does nothing */
	respond(setparam_adopt, 0);
	CHECK(uf_self.adopted);
	CHECK(run_until_busy(5));
	take_request(authkey);
	/* an upgrade under CBC (not authenticated) is ignored */
	respond("{\"_type\":\"upgrade\",\"version\":\"3.0.0\"}", 1);
	CHECK_STR(uf_self.version, "2.1.8.971");
	CHECK(run_until_busy(40));
	take_request(authkey);
	respond("{\"_type\":\"setdefault\"}", 1);	/* CBC under the authkey: refused, GCM required */
	CHECK(uf_self.adopted);
}

static void backoff(void)
{
	uint16_t seen[6];

	fk_tcp_ok = 0;
	for (int i = 0; i < 6; i++) {
		uint16_t fails = uf_agent.n_fail;
		for (int t = 0; t < 2000 && uf_agent.n_fail == fails; t++) {
			if (t % 10 == 0)
				fk_uptime++;
			uf_agent_poll();
		}
		seen[i] = (uint16_t)(uf_agent.next_inform - fk_uptime);
	}
	fk_tcp_ok = 1;
	CHECK_EQ(seen[0], 10);
	CHECK_EQ(seen[1], 20);
	CHECK_EQ(seen[2], 40);
	CHECK_EQ(seen[3], 80);
	CHECK_EQ(seen[4], 120);
	CHECK_EQ(seen[5], 120);
	/* the exchange timeout aborts a hung transfer */
	CHECK(run_until_busy(200));
	CHECK(!uf_agent_expired());
	fk_uptime += UF_XFER_TIMEOUT + 1;
	CHECK(uf_agent_expired());
	uf_agent_done(UF_XR_ABORT);
	CHECK_EQ(uf_agent.phase, UF_AP_IDLE);
	/* a success resets the backoff */
	CHECK(run_until_busy(200));
	take_request(authkey);
	respond("{\"_type\":\"noop\",\"interval\":10}", 2);
	CHECK_EQ(uf_agent.backoff, 0);
}

static void store_faults(void)
{
	uint8_t epoch[8];
	uint32_t seq;

	/* torn record write: the previous slot still loads */
	memcpy(epoch, uf_state.epoch, 8);
	seq = uf_state.seq;
	fk_write_budget = 20;
	CHECK(!uf_store_commit());
	fk_write_budget = -1;
	uf_store_load();
	CHECK_EQ(uf_state.seq, seq);
	CHECK(!memcmp(uf_state.epoch, epoch, 8));
	/* interrupted erase: same */
	fk_erase_fail = 1;
	CHECK(!uf_store_commit());
	fk_erase_fail = 0;
	uf_store_load();
	CHECK_EQ(uf_state.seq, seq);
	/* and the torn sector is reused afterwards */
	CHECK(uf_store_commit());
	uf_store_load();
	CHECK_EQ(uf_state.seq, seq + 1);
	/* foreign data in the target sector blocks every write */
	{
		uint8_t target = uf_store_slot ? 0 : 1;
		uint32_t a = target ? UF_STORE_SLOT_B : UF_STORE_SLOT_A;
		fk_flash[a + 0x800] = 0x12;
		CHECK(!uf_store_commit());
		CHECK(uf_store_foreign);
		CHECK_EQ(fk_flash[a + 0x800], 0x12);
		uf_store_foreign = 0;
		fk_flash[a + 0x800] = 0xff;
	}
	/* CRC catches a flipped bit */
	{
		uint8_t r[UF_REC_LEN];
		uf_store_encode(r);
		CHECK(uf_store_decode(r));
		r[25] ^= 4;
		CHECK(!uf_store_decode(r));
	}
	/* CRC-32 check value */
	CHECK_EQ(uf_crc32((const uint8_t *)"123456789", 9), 0xcbf43926UL);
	/* nothing outside the two slots was ever touched */
	for (uint32_t a = 0; a < FK_FLASH_SIZE; a += 0x1000) {
		if (a == UF_STORE_SLOT_A || a == UF_STORE_SLOT_B)
			continue;
		int blank = 1;
		for (int i = 0; i < 0x1000 && blank; i++)
			blank = fk_flash[a + i] == 0xff;
		if (!blank) {
			CHECK(blank);
			break;
		}
	}
}

/*
 * Nonce uniqueness: many boots with power lost at random points of the epoch
 * write. Every (key, nonce) pair the device sends must be new.
 */
#define MAX_NONCES 20000
static uint8_t nonces[MAX_NONCES][32];
static int n_nonces;

static void nonce_uniqueness(void)
{
	unsigned seed = 12345;
	int dup = 0, gcm_msgs = 0;

	fk_reset_flash();
	n_nonces = 0;
	fk_uptime = 1;
	boot();
	CHECK(run_until_busy(5));
	take_request(defkey);
	respond(setparam_adopt, 0);
	CHECK(uf_self.adopted);
	for (int b = 0; b < 300; b++) {
		seed = seed * 1103515245 + 12345;
		/* power loss during this boot's epoch write in a third of the boots */
		if ((seed >> 16) % 3 == 0)
			fk_write_budget = (long)((seed >> 8) % UF_REC_LEN);
		fk_uptime = 1;
		boot();
		for (int m = 0; m < 4; m++) {
			if (!run_until_busy(60))
				break;
			if (take_request(authkey) < 0) {
				uf_agent_done(UF_XR_ABORT);
				continue;
			}
			if (last_flags & UF_TNBU_GCM) {
				gcm_msgs++;
				memcpy(nonces[n_nonces], authkey, 16);
				memcpy(nonces[n_nonces] + 16, last_iv, 16);
				for (int k = 0; k < n_nonces && !dup; k++)
					dup = !memcmp(nonces[k], nonces[n_nonces], 32);
				if (n_nonces < MAX_NONCES - 1)
					n_nonces++;
			}
			respond("{\"_type\":\"noop\",\"interval\":10}", 2);
		}
		/* power comes back for the next boot */
		fk_write_budget = -1;
	}
	CHECK(!dup);
	if (gcm_msgs <= 300)
		fprintf(stderr, "gcm_msgs=%d n_nonces=%d\n", gcm_msgs, n_nonces);
	CHECK(gcm_msgs > 300);
}

static void request_header(void)
{
	/* the longest Host value must still produce a complete header */
	static uint8_t b[UF_HTTP_HDR_MAX + 64];
	const uint8_t ip[4] = { 255, 255, 255, 255 };
	uint16_t s = uf_http_request(b, UF_HTTP_HDR_MAX, 65535, ip, 65534);
	char h[UF_HTTP_HDR_MAX + 1];

	CHECK(s != 0xffff);
	if (s == 0xffff)
		return;
	memcpy(h, b + s, UF_HTTP_HDR_MAX - s);
	h[UF_HTTP_HDR_MAX - s] = 0;
	CHECK(strstr(h, "Host: 255.255.255.255:65534\r\n") != NULL);
	CHECK(strstr(h, "Content-Length: 65535\r\n\r\n") != NULL);
	CHECK(!strncmp(h + strlen(h) - 4, "\r\n\r\n", 4));
	/* too little room in front of the body is reported, not truncated */
	CHECK_EQ(uf_http_request(b, 100, 10, ip, 80), 0xffff);
}

static void xfer_and_resp(void)
{
	uint8_t buf[3000];
	uint16_t n;

	/* send window: chunks of MSS, advance only on ACK, rexmit repeats the chunk */
	uf_xfer_start(buf, 3000);
	n = uf_xfer_next(1460);
	CHECK_EQ(n, 1460);
	CHECK_EQ(uf_xfer_next(1460), 0);		/* nothing new while in flight */
	CHECK_EQ(uf_xfer_rexmit(), 1460);
	CHECK_EQ(uf_xfer.acked, 0);
	uf_xfer_acked();
	CHECK_EQ(uf_xfer.acked, 1460);
	CHECK_EQ(uf_xfer_next(1460), 1460);
	CHECK_EQ(uf_xfer_rexmit(), 1460);
	uf_xfer_acked();
	CHECK(!uf_xfer_done());
	CHECK_EQ(uf_xfer_next(536), 80);
	uf_xfer_acked();
	CHECK(uf_xfer_done());
	CHECK_EQ(uf_xfer_next(1460), 0);
	uf_xfer_acked();				/* a duplicate ACK changes nothing */
	CHECK_EQ(uf_xfer.acked, 3000);

	/* The response body goes where the request was sent from. A peer that
	 * answers before it has the whole request ends the sending: nothing of
	 * the overwritten request is offered or sent again. */
	{
		static uint8_t shared[256];
		const char *r = "HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\n\r\n";

		memset(shared, 'q', sizeof(shared));
		uf_xfer_start(shared, 200);
		uf_resp_start(shared, sizeof(shared));
		CHECK_EQ(uf_xfer_next(100), 100);
		uf_xfer_acked();
		CHECK_EQ(uf_xfer_next(100), 100);	/* in flight, not acknowledged */
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, 10), UF_RS_STATUS);
		CHECK(uf_xfer_done());
		CHECK_EQ(uf_xfer_rexmit(), 0);
		CHECK_EQ(uf_xfer_next(100), 0);
		uf_xfer_acked();			/* the late ACK of the chunk changes nothing */
		CHECK_EQ(uf_xfer.acked, 100);
		CHECK_EQ(uf_resp_feed((const uint8_t *)r + 10, (uint16_t)strlen(r) - 10), UF_RS_BODY);
		CHECK_EQ(uf_resp_feed((const uint8_t *)"gone", 4), UF_RS_DONE);
		CHECK_EQ(uf_resp.status, 404);
		CHECK(!memcmp(shared, "goneqqqq", 8));
	}

	/* response parser */
	{
		static uint8_t body[64];
		const char *r = "HTTP/1.1 200 OK\r\ncontent-LENGTH:  5\r\nX-Long: "
			"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
			"\r\n\r\nhelloEXTRA";
		uf_resp_start(body, sizeof(body));
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_DONE);
		CHECK_EQ(uf_resp.status, 200);
		CHECK_EQ(uf_resp.body, 5);
		CHECK(!memcmp(body, "hello", 5));

		uf_resp_start(body, sizeof(body));
		r = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n";
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_ERROR);
		CHECK_EQ(uf_resp.err, UF_RE_CHUNKED);

		uf_resp_start(body, sizeof(body));
		r = "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nabc";
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_BODY);
		CHECK_EQ(uf_resp_closed(), UF_RS_ERROR);
		CHECK_EQ(uf_resp.err, UF_RE_TRUNCATED);

		uf_resp_start(body, sizeof(body));
		r = "HTTP/1.0 200 OK\r\n\r\nno length";
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_BODY);
		CHECK_EQ(uf_resp_closed(), UF_RS_DONE);
		CHECK_EQ(uf_resp.body, 9);

		uf_resp_start(body, 8);
		r = "HTTP/1.1 200 OK\r\nContent-Length: 20\r\n\r\n01234567890123456789";
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_DONE);
		CHECK(uf_resp.oversize);
		CHECK_EQ(uf_resp.seen, 20);
		CHECK_EQ(uf_resp.body, 0);

		uf_resp_start(body, sizeof(body));
		r = "SSH-2.0-x\r\n";
		CHECK_EQ(uf_resp_feed((const uint8_t *)r, (uint16_t)strlen(r)), UF_RS_ERROR);
		CHECK_EQ(uf_resp.err, UF_RE_STATUS);
	}
}

void test_agent(void)
{
	ut_unhex("ba86f2bbe107c7c57eb5f2690775c712", defkey, 16);
	ut_unhex(AUTHKEY_HEX, authkey, 16);
	build_messages();
#if UF_PORT_SFP
	inform_sfp_empty();
	inform_sfp_compliance();
	inform_sfp_readings();
#endif
	inform_worst_case();
	discovery_golden();
	request_header();
	xfer_and_resp();
	pending_and_adoption();
	tamper_and_policy();
	oversize();
	stale_cfgversion_push();
	trial_and_rollback();
	reboot_resumes();
	old_plan_kept();
#if UF_NPORTS <= 5
	short_record_kept();
#endif
	firmware_upgrade();
	controller_moved();
	controller_lost();
	forget();
	backoff();
	store_faults();
	nonce_uniqueness();
}
