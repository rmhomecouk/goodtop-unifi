/*
 * UniFi device agent
 *
 * Unadopted, the device announces itself over UDP and informs with AES-CBC
 * under the public default key MD5("ubnt"). Adoption arrives as a setparam
 * whose mgmt_cfg carries the device authkey and use_aes_gcm; it is stored
 * before the device switches keys. From then on informs use AES-GCM and
 * switch configuration (system_cfg) is only applied from responses whose
 * GCM tag verified under that key.
 *
 * GCM nonces are a persistent 64-bit epoch followed by a 64-bit counter. The
 * epoch is incremented and written to flash before the first GCM message of
 * each boot (and with a new key), and the counter only lives in RAM, so a
 * nonce never repeats under one key, including across power loss: an epoch
 * is only used after the record holding it was written and read back.
 */
#include "uf_agent.h"
#include "uf_crypto.h"
#include "uf_tnbu.h"
#include "uf_json.h"
#include "uf_cfg.h"
#include "uf_msg.h"
#include "uf_store.h"
#include "uf_http.h"
#include "uf_hw.h"
#include "uf_ident.h"
#include "uf_upg.h"

#ifdef __SDCC
#pragma codeseg BANK5
#pragma constseg BANK5
#endif

/* Request layout in uf_tx: HTTP header | TNBU header | payload | pad or tag.
 * The response body then takes the same buffer from its start (uf_rx). */
#define TX_FRAME	UF_HTTP_HDR_MAX
#define TX_PLAIN	(TX_FRAME + UF_TNBU_HDR)

#define MODE_CBC_DEFAULT	0
#define MODE_CBC_AUTHKEY	1
#define MODE_GCM		2

#define DISC_INTERVAL		10

UF_X struct uf_agent uf_agent;
UF_X uint8_t uf_buf[UF_BUF_SIZE];

/* MD5("ubnt") */
static UF_C const uint8_t default_key[16] = {
	0xba, 0x86, 0xf2, 0xbb, 0xe1, 0x07, 0xc7, 0xc5, 0x7e, 0xb5, 0xf2, 0x69, 0x07, 0x75, 0xc7, 0x12
};

static UF_X uint8_t a_key[16];
static UF_X uint8_t a_iv[16];
static UF_X uint8_t a_mode;
static UF_X uint16_t a_n;
static UF_X uint32_t a_now;
static UF_X uint8_t * UF_X a_p;		/* response plaintext */
static UF_X uint8_t a_auth;		/* response GCM tag verified */
static UF_X uint8_t a_heard;		/* this inform got an authenticated answer */
static UF_X uint8_t a_trying;		/* this inform goes to an address from uf_agent_try */
static UF_X uint8_t a_home[4];		/* the address to go back to */

static UF_C const char build_version[] = UNIFI_VERSION;

/* Trial of a new configuration: what was live before it, the version being
 * applied, and the version that last cut off the controller */
static UF_X struct uf_plan a_prev;
static UF_X char a_prev_ver[UF_CFGVER_LEN];
static UF_X char a_new_ver[UF_CFGVER_LEN];
static UF_X char a_bad_ver[UF_CFGVER_LEN];
static UF_X uint8_t a_bad_n, a_bad_said;

/* Firmware download: one is due, one is the exchange in progress, and the
 * version the request named, "" when it is none we could report. No
 * configuration is on trial meanwhile: the request confirmed it. */
static UF_X uint8_t a_dl_due, a_dl;
static UF_X char a_up_ver[UF_FWVER_LEN];

static uint8_t ver_eq(UF_X const char * UF_X a, UF_X const char * UF_X b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

/* A version string the controller may give us: digits and dots, starting with a digit */
static uint8_t version_ok(UF_X const char * UF_X v)
{
	UF_X uint8_t i;

	if (!v || v[0] < '0' || v[0] > '9')
		return 0;
	for (i = 0; v[i]; i++)
		if (i >= UF_FWVER_LEN - 1 || ((v[i] < '0' || v[i] > '9') && v[i] != '.'))
			return 0;
	return 1;
}

/* The version reported: one accepted from an upgrade request, else the built-in one */
static void set_version(void)
{
	UF_X uint8_t i;

	if (version_ok(uf_state.fwver)) {
		uf_memcpy((UF_X uint8_t *)uf_self.version, (UF_X uint8_t *)uf_state.fwver, UF_FWVER_LEN);
		return;
	}
	for (i = 0; build_version[i] && i < UF_FWVER_LEN - 1; i++)
		uf_self.version[i] = build_version[i];
	uf_self.version[i] = 0;
}

static uint8_t adopted(void)
{
	return (uf_state.flags & UF_SF_ADOPTED) != 0;
}

static uint8_t mode_now(void)
{
	if (!adopted())
		return MODE_CBC_DEFAULT;
	return (uf_state.flags & UF_SF_GCM) ? MODE_GCM : MODE_CBC_AUTHKEY;
}

static void use_key(UF_X uint8_t mode)
{
	UF_X uint8_t i;

	for (i = 0; i < 16; i++)
		a_key[i] = mode == MODE_CBC_DEFAULT ? default_key[i] : uf_state.authkey[i];
	uf_aes_setkey(a_key);
}

static void be_inc(UF_X uint8_t * UF_X p)
{
	UF_X uint8_t i = 8;

	while (i--)
		if (++p[i])
			break;
}

/* Moves to a fresh nonce epoch and stores it. Returns 1 once it is on flash */
static uint8_t new_epoch(void)
{
	be_inc(uf_state.epoch);
	if (!uf_store_commit()) {
		uh_log("unifi: could not store nonce epoch, GCM paused", 0);
		uf_agent.epoch_ok = 0;
		return 0;
	}
	uf_memset(uf_agent.nonce_ctr, 0, 8);
	uf_agent.epoch_ok = 1;
	return 1;
}

static void schedule(UF_X uint16_t secs)
{
	uf_agent.next_inform = a_now + secs;
}

static void succeeded(void)
{
	uf_agent.n_ok++;
	uf_agent.backoff = 0;
	schedule(uf_agent.interval);
}

static void failed(void)
{
	uf_agent.n_fail++;
	if (!uf_agent.backoff)
		uf_agent.backoff = uf_agent.interval;
	else if (uf_agent.backoff < UF_BACKOFF_MAX)
		uf_agent.backoff <<= 1;
	if (uf_agent.backoff > UF_BACKOFF_MAX)
		uf_agent.backoff = UF_BACKOFF_MAX;
	/* On trial there is little time to find out that the controller is gone */
	if (uf_agent.trial && uf_agent.backoff > UF_TRIAL_RETRY)
		uf_agent.backoff = UF_TRIAL_RETRY;
	schedule(uf_agent.backoff);
}

void uf_agent_init(UF_X const uint8_t * UF_X mac, UF_X const uint8_t * UF_X ctrl_ip, UF_X uint16_t ctrl_port) UF_BANKED
{
	uf_memset((UF_X uint8_t *)&uf_agent, 0, sizeof(uf_agent));
	uf_memset((UF_X uint8_t *)&uf_self, 0, sizeof(uf_self));
	uf_memset((UF_X uint8_t *)&uf_live, 0, sizeof(uf_live));
	uf_live.nv = 0xff;
	uf_memcpy(uf_self.mac, mac, 6);
	uf_store_load();
	set_version();
	/* An adopted device keeps the controller it was adopted by */
	if (!adopted() || !(uf_state.ctrl_ip[0] | uf_state.ctrl_ip[1] | uf_state.ctrl_ip[2] | uf_state.ctrl_ip[3])) {
		uf_memcpy(uf_state.ctrl_ip, ctrl_ip, 4);
		uf_state.ctrl_port = ctrl_port;
	}
	uf_self.adopted = adopted();
	/* Re-apply the configuration this device last had from the controller,
	 * and report its cfgversion: the controller does not re-provision a
	 * device that rebooted (it answers "?" with noop). */
	if (adopted() && (uf_state.flags & UF_SF_PLAN)) {
		if (uh_apply() == UF_AE_NONE) {
			uf_memcpy((UF_X uint8_t *)&uf_live, (UF_X uint8_t *)&uf_plan, sizeof(uf_plan));
			uf_memcpy((UF_X uint8_t *)uf_self.cfgversion, (UF_X uint8_t *)uf_state.cfgversion, UF_CFGVER_LEN);
			/* A plan from an older build has none of the newer settings. The
			 * controller sends its configuration again to a device that reports
			 * a version it does not know, but not to one that reports "?". */
			if (uf_store_old_plan) {
				uf_self.cfgversion[0] = 'u';
				uf_self.cfgversion[1] = 'p';
				uf_self.cfgversion[2] = 0;
			}
			uf_agent.applied = 1;
			uh_log_x("unifi: stored config applied, cfgversion ", uf_self.cfgversion);
		} else {
			uh_log("unifi: stored config could not be applied", 0);
		}
	}
	uf_agent.interval = 10;
	uf_agent.enabled = 1;
	uf_agent.phase = UF_AP_IDLE;
	a_now = uh_uptime();
	uf_agent.next_inform = a_now + 2;
	uf_agent.next_disc = a_now;
}

uint8_t uf_agent_rx(UF_X const uint8_t * UF_X p, UF_X uint16_t n) UF_BANKED
{
	if (!a_dl)
		return uf_resp_feed(p, n);
	/* A download lasts longer than an inform; it has to keep moving */
	if (n)
		uf_agent.busy_since = uh_uptime();
	return uf_upg_rx(p, n);
}

uint8_t uf_agent_expired(void) UF_BANKED
{
	return uf_agent.phase == UF_AP_BUSY && uh_uptime() - uf_agent.busy_since > UF_XFER_TIMEOUT;
}

static void start_inform(void)
{
	UF_X uint16_t len, start;

	if (!(uf_state.ctrl_ip[0] | uf_state.ctrl_ip[1] | uf_state.ctrl_ip[2] | uf_state.ctrl_ip[3])) {
		schedule(60);
		return;
	}
	a_heard = 0;
	a_mode = mode_now();
	if (a_mode == MODE_GCM && !uf_agent.epoch_ok && !new_epoch()) {
		schedule(30);
		return;
	}
	uf_self.uptime = a_now;
	uf_self.time = uf_agent.time_base ? uf_agent.time_base + a_now : 0;
	uf_self.uplink = uh_uplink_report();
	uf_memcpy(uf_self.inform_ip, uf_state.ctrl_ip, 4);
	uf_self.inform_port = uf_state.ctrl_port;
	uf_self.adopted = adopted();
	uh_telemetry();
	a_n = uf_inform_build(uf_tx + TX_PLAIN, UF_TX_SIZE - TX_PLAIN - 16);
	if (!a_n) {
		uh_log("unifi: inform document too large", 0);
		schedule(uf_agent.interval);
		return;
	}
	if (a_mode == MODE_GCM) {
		uf_memcpy(a_iv, uf_state.epoch, 8);
		uf_memcpy(a_iv + 8, uf_agent.nonce_ctr, 8);
		be_inc(uf_agent.nonce_ctr);
	} else {
		uh_random(a_iv, 16);
	}
	use_key(a_mode);
	len = uf_tnbu_seal(uf_tx + TX_FRAME, uf_self.mac, a_iv, a_n, a_mode == MODE_GCM);
	start = uf_http_request(uf_tx, TX_FRAME, len, uf_state.ctrl_ip, uf_state.ctrl_port);
	if (start == 0xffff) {
		uh_log("unifi: request header too long", 0);
		schedule(uf_agent.interval);
		return;
	}
	uf_xfer_start(uf_tx + start, TX_FRAME + len - start);
	uf_resp_start(uf_rx, UF_RX_SIZE);
	uf_agent.n_inform++;
	uf_agent.phase = UF_AP_BUSY;
	uf_agent.busy_since = a_now;
	if (!uh_tcp_open(uf_state.ctrl_ip, uf_state.ctrl_port))
		uf_agent_done(UF_XR_CONNECT);
}

/* The controller answered with the configuration on trial: it stays, and goes to flash */
static void confirm(void)
{
	uf_agent.trial = 0;
	uf_memcpy((UF_X uint8_t *)uf_state.cfgversion, (UF_X uint8_t *)uf_self.cfgversion, UF_CFGVER_LEN);
	uf_state.flags |= UF_SF_PLAN;
	if (!uf_store_commit())
		uh_log("unifi: could not store the applied config", 0);
	a_bad_n = 0;
	a_bad_ver[0] = 0;
	uh_log_x("unifi: config confirmed by the controller, cfgversion ", uf_self.cfgversion);
}

/* No inform got through with the configuration on trial: back to the one before */
static void rollback(void)
{
	uf_agent.trial = 0;
	uf_agent.n_rollback++;
	if (a_bad_n && ver_eq(uf_self.cfgversion, a_bad_ver)) {
		a_bad_n++;
	} else {
		uf_memcpy((UF_X uint8_t *)a_bad_ver, (UF_X uint8_t *)uf_self.cfgversion, UF_CFGVER_LEN);
		a_bad_n = 1;
	}
	a_bad_said = 0;
	uh_log_x("unifi: no contact with the controller since config ", uf_self.cfgversion);
	uf_memcpy((UF_X uint8_t *)&uf_plan, (UF_X uint8_t *)&a_prev, sizeof(uf_plan));
	if (uh_apply() != UF_AE_NONE) {
		uh_log("unifi: the earlier config could not be applied again", 0);
		return;
	}
	uf_memcpy((UF_X uint8_t *)&uf_live, (UF_X uint8_t *)&uf_plan, sizeof(uf_plan));
	uf_memcpy((UF_X uint8_t *)uf_self.cfgversion, (UF_X uint8_t *)a_prev_ver, UF_CFGVER_LEN);
	/* Flash still has this configuration unless something else was stored
	 * during the trial; storing it again makes sure */
	uf_memcpy((UF_X uint8_t *)uf_state.cfgversion, (UF_X uint8_t *)a_prev_ver, UF_CFGVER_LEN);
	if (!uf_store_commit())
		uh_log("unifi: could not store the earlier config", 0);
	uh_log_x("unifi: earlier config applied again, cfgversion ", uf_self.cfgversion);
	uf_agent.backoff = 0;
	schedule(1);
}

/* The request for the image is in uf_buf since the upgrade request */
static void start_download(void)
{
	a_dl_due = 0;
	a_dl = 1;
	uf_xfer_start(uf_buf, uf_upg.req_len);
	uf_resp_start(0, 0);
	uf_agent.phase = UF_AP_BUSY;
	uf_agent.busy_since = a_now;
	if (!uh_tcp_open(uf_upg.ip, uf_upg.port))
		uf_agent_done(UF_XR_CONNECT);
}

void uf_agent_poll(void) UF_BANKED
{
	if (!uf_agent.enabled || uf_agent.phase != UF_AP_IDLE)
		return;
	a_now = uh_uptime();
	/* Before the address check: the new configuration may have cost the address */
	if (uf_agent.trial && a_now - uf_agent.trial_since >= UF_TRIAL_SECS)
		rollback();
	if (!uh_ip(uf_self.ip))
		return;
	if (a_dl_due) {
		start_download();
		return;
	}
	/* A device that lost its controller sends them too: a controller with a
	 * new address then tries SSH, and the glue learns the address from that */
	if (((uf_agent.discovery && !adopted()) || uf_agent.lost >= UF_LOST_TRIES)
	    && (int32_t)(a_now - uf_agent.next_disc) >= 0) {
		uf_self.uptime = a_now;
		uf_self.adopted = adopted();
		uh_udp_discovery();
		uf_agent.next_disc = a_now + DISC_INTERVAL;
	}
	if ((int32_t)(a_now - uf_agent.next_inform) >= 0)
		start_inform();
}

uint8_t uf_agent_ctrl(UF_X const uint8_t * UF_X ip, UF_X uint16_t port) UF_BANKED
{
	a_trying = 0;
	uf_agent.lost = 0;
	uf_memcpy(uf_state.ctrl_ip, ip, 4);
	uf_state.ctrl_port = port;
	/* Not adopted: the glue gives the address again at each start. On trial:
	 * the end of the trial stores the state, with this address. */
	if (!adopted() || uf_agent.trial)
		return 1;
	uh_log("unifi: controller address set by the operator, port ", port);
	return uf_store_commit();
}

uint8_t uf_agent_lost(void) UF_BANKED
{
	return adopted() && !uf_agent.trial && !a_trying && uf_agent.phase == UF_AP_IDLE
	       && uf_agent.lost >= UF_LOST_TRIES;
}

void uf_agent_try(UF_X const uint8_t * UF_X ip) UF_BANKED
{
	if (!uf_agent_lost() || !(ip[0] | ip[1] | ip[2] | ip[3]) || uf_memeq_ct(ip, uf_state.ctrl_ip, 4))
		return;
	uf_memcpy(a_home, uf_state.ctrl_ip, 4);
	uf_memcpy(uf_state.ctrl_ip, ip, 4);
	a_trying = 1;
	uf_agent.next_inform = uh_uptime();
}

uint8_t uf_agent_forget(void) UF_BANKED
{
	UF_X uint8_t ok;

	uf_state.flags = 0;
	uf_memset(uf_state.authkey, 0, 16);
	uf_state.cfgversion[0] = 0;
	uf_state.fwver[0] = 0;
	ok = uf_store_commit();	/* the epoch is kept: it must never go back */
	set_version();
	/* Back to plain switching on the five ports */
	uf_plan_default();
	if (uh_apply() == UF_AE_NONE)
		uf_memcpy((UF_X uint8_t *)&uf_live, (UF_X uint8_t *)&uf_plan, sizeof(uf_plan));
	uf_self.adopted = 0;
	uf_self.cfgversion[0] = 0;
	uf_agent.applied = 0;
	uf_agent.trial = 0;
	a_bad_n = 0;
	uf_agent.interval = 10;
	uf_agent.next_disc = uh_uptime();
	uf_agent.next_inform = uf_agent.next_disc + 1;
	uh_log("unifi: adoption cleared, stored: ", ok);
	return ok;
}

static uint8_t type_is(UF_C const char * UF_X s)
{
	UF_X const char * UF_X t = (UF_X const char *)a_p + uf_jv[UF_JK_TYPE].off;

	if (uf_jv[UF_JK_TYPE].type != UF_JT_STRING)
		return 0;
	while (*s && *s == *t) {
		s++;
		t++;
	}
	return !*s && !*t;
}

static UF_X const char *jstr(UF_X uint8_t k)
{
	return uf_jv[k].type == UF_JT_STRING ? (UF_X const char *)a_p + uf_jv[k].off : 0;
}

static void adopt(void)
{
	UF_X uint8_t was = adopted();

	uf_memcpy(uf_state.authkey, uf_mgmt.authkey, 16);
	uf_state.flags = UF_SF_ADOPTED | (uf_mgmt.use_gcm ? UF_SF_GCM : 0) | (was ? uf_state.flags & UF_SF_PLAN : 0);
	/* A new key gets a new epoch; commit stores key and epoch together */
	be_inc(uf_state.epoch);
	if (!uf_store_commit()) {
		uh_log("unifi: could not store adoption, staying as before", 0);
		uf_store_load();
		uf_agent.epoch_ok = 0;
		return;
	}
	uf_memset(uf_agent.nonce_ctr, 0, 8);
	uf_agent.epoch_ok = 1;
	uf_self.adopted = 1;
	if (!was)
		uf_self.cfgversion[0] = 0;
	uh_log("unifi: adopted, GCM: ", uf_mgmt.use_gcm);
	schedule(1);
}

static void apply_system(void)
{
	UF_X uint8_t err, i, had;
	UF_X const char * UF_X ver;

	/* mgmt_cfg carries the real version; the top-level field can be "?"
	 * (seen when the device reported a stale cfgversion) */
	ver = uf_mgmt.has_cfgversion ? uf_mgmt.cfgversion : jstr(UF_JK_CFGVERSION);
	if (ver && ver[0] == '?' && !ver[1])
		ver = 0;
	a_new_ver[0] = 0;
	if (ver) {
		for (i = 0; i < UF_CFGVER_LEN - 1 && ver[i]; i++)
			a_new_ver[i] = ver[i];
		a_new_ver[i] = 0;
	}
	if (a_bad_n >= UF_TRIAL_TRIES && a_new_ver[0] && ver_eq(a_new_ver, a_bad_ver)) {
		uf_agent.last_cfg_err = UF_CE_ROLLED_BACK;
		if (!a_bad_said)
			uh_log_x("unifi: config refused, it cut off the controller before: ", a_new_ver);
		a_bad_said = 1;
		return;
	}

	/* What a failed trial goes back to: the configuration that is live, or
	 * for the first one after an adoption the state without any. One that
	 * arrives during a trial does not change that. */
	had = uf_agent.applied && uf_live.nv != 0xff;
	if (!uf_agent.trial) {
		if (had) {
			uf_memcpy((UF_X uint8_t *)&a_prev, (UF_X uint8_t *)&uf_live, sizeof(uf_plan));
			uf_memcpy((UF_X uint8_t *)a_prev_ver, (UF_X uint8_t *)uf_self.cfgversion, UF_CFGVER_LEN);
		} else {
			uf_plan_default();
			uf_memcpy((UF_X uint8_t *)&a_prev, (UF_X uint8_t *)&uf_plan, sizeof(uf_plan));
			a_prev_ver[0] = 0;
		}
	}
	err = uf_sys_parse(jstr(UF_JK_SYSTEM_CFG));
	for (i = 0; i < uf_sys.n_unknown; i++)
		uh_log_x("unifi: unhandled key ", uf_sys.unknown[i]);
	if (!err)
		err = uf_plan_build();
	if (!err)
		err = uf_plan_protect(uh_uplink());
	uf_agent.last_cfg_err = err;
	if (err) {
		uh_log("unifi: config rejected, error ", err);
		uh_log("unifi: at system_cfg line ", uf_sys.err_line);
		if (uf_sys.err_text[0])
			uh_log_x("unifi: rejected line: ", uf_sys.err_text);
		return;
	}
	if (uf_sys.n_aggregate)
		uh_log("unifi: link aggregation is not supported, ports that stay separate: ", uf_sys.n_aggregate);
	err = uh_apply();
	uf_agent.last_apply_err = err;
	if (err) {
		uh_log("unifi: applying config failed, error ", err);
		return;
	}
	uf_memcpy((UF_X uint8_t *)&uf_live, (UF_X uint8_t *)&uf_plan, sizeof(uf_plan));
	uf_agent.applied = 1;
	uf_memcpy((UF_X uint8_t *)uf_self.cfgversion, (UF_X uint8_t *)a_new_ver, UF_CFGVER_LEN);
	uh_log_x("unifi: config applied, cfgversion ", uf_self.cfgversion);
	/* Goes to flash when the controller has answered with it */
	uf_agent.trial = 1;
	uf_agent.trial_since = a_now;
	schedule(1);
}

static void setparam(void)
{
	if (jstr(UF_JK_MGMT_CFG)) {
		uf_mgmt_parse(jstr(UF_JK_MGMT_CFG));
		if (uf_mgmt.bad)
			uh_log("unifi: malformed mgmt_cfg value ignored", 0);
		/*
		 * Unadopted, the default key is all the protection UniFi offers for
		 * adoption. Once adopted, only a response under our own key may
		 * change the key or turn GCM on.
		 */
		if (!adopted()) {
			if (uf_mgmt.has_authkey)
				adopt();
		} else if (a_mode != MODE_CBC_DEFAULT) {
			if (!uf_mgmt.has_authkey && uf_mgmt.use_gcm && !(uf_state.flags & UF_SF_GCM)) {
				uf_memcpy(uf_mgmt.authkey, uf_state.authkey, 16);
				uf_mgmt.has_authkey = 1;
			}
			if (uf_mgmt.has_authkey && (!uf_memeq_ct(uf_mgmt.authkey, uf_state.authkey, 16)
						    || (uf_mgmt.use_gcm && !(uf_state.flags & UF_SF_GCM))))
				adopt();
		}
		if (uf_mgmt.has_inform && adopted() && a_mode != MODE_CBC_DEFAULT
		    && (uf_memeq_ct(uf_mgmt.inform_ip, uf_state.ctrl_ip, 4) == 0 || uf_mgmt.inform_port != uf_state.ctrl_port)) {
			uf_memcpy(uf_state.ctrl_ip, uf_mgmt.inform_ip, 4);
			uf_state.ctrl_port = uf_mgmt.inform_port;
			if (!uf_store_commit())
				uh_log("unifi: could not store new inform address", 0);
		}
	} else {
		uf_memset((UF_X uint8_t *)&uf_mgmt, 0, sizeof(uf_mgmt));
	}
	if (jstr(UF_JK_SYSTEM_CFG)) {
		if (a_auth)
			apply_system();
		else
			uh_log("unifi: system_cfg ignored, response not GCM-authenticated", 0);
	}
}

/*
 * The controller's own firmware for this model is for different hardware.
 * Nothing of it is installed: the requested version is stored and reported,
 * so the controller considers the upgrade done instead of retrying it (with
 * automatic updates, every night).
 */
static void upgrade_in_name(void)
{
	uf_memcpy((UF_X uint8_t *)uf_state.fwver, (UF_X uint8_t *)a_up_ver, UF_FWVER_LEN);
	if (!uf_store_commit())
		uh_log("unifi: could not store the upgraded version", 0);
	set_version();
	uh_log_x("unifi: upgrade request accepted, nothing installed, now reporting ", uf_self.version);
	schedule(1);
}

/*
 * An upgrade request. A URL this agent can fetch (plain http, an address) is
 * downloaded and installed when it is an image of this firmware for this
 * board; uf_upg.c decides that. Anything else is an upgrade in name only,
 * when the request names a version.
 */
static void upgrade(void)
{
	UF_X const char * UF_X v = jstr(UF_JK_VERSION);
	UF_X uint8_t i;

	a_up_ver[0] = 0;
	if (!a_auth || !adopted()) {
		uh_log("unifi: firmware upgrade request ignored", 0);
		return;
	}
	if (version_ok(v)) {
		for (i = 0; v[i]; i++)
			a_up_ver[i] = v[i];
		a_up_ver[i] = 0;
	}
	if (jstr(UF_JK_URL) && uf_upg_begin(uf_buf, jstr(UF_JK_URL))) {
		a_dl_due = 1;
		uh_log("unifi: firmware download requested, from port ", uf_upg.port);
		return;
	}
	if (a_up_ver[0])
		upgrade_in_name();
	else
		uh_log("unifi: firmware upgrade request ignored", 0);
}

/* The download ended. A complete image for this board is installed by the
 * boot code, so the switch restarts. */
static void download_done(UF_X uint8_t result)
{
	if (result == UF_XR_CONNECT || (result != UF_XR_OK && !uf_upg.err && !uf_resp.hdr_bytes))
		uf_upg.err = UF_UE_CONNECT;
	if (uf_upg_finish()) {
		/* The new firmware reports its own version */
		uf_state.fwver[0] = 0;
		if (!uf_store_commit())
			uh_log("unifi: could not store the version change", 0);
		uh_log("unifi: firmware image stored, restarting to install it", 0);
		uh_reboot();
		schedule(uf_agent.interval);
		return;
	}
	uh_log("unifi: firmware download failed, reason ", uf_upg.err);
	/* Nothing of an image of ours was seen: for a request that names a
	 * version this is the controller's own firmware, as before */
	if (!uf_upg.open && a_up_ver[0])
		upgrade_in_name();
	else
		schedule(1);
}

static uint8_t is_reset_type(void)
{
	return type_is("setdefault") || type_is("reset") || type_is("forget") || type_is("delete")
		|| type_is("remove") || type_is("restore-default");
}

static uint8_t cmd_is(UF_C const char * UF_X s)
{
	UF_X const char * UF_X t = jstr(UF_JK_CMD);

	if (!t)
		return 0;
	while (*s && *s == *t) {
		s++;
		t++;
	}
	return !*s && !*t;
}

/* Commands change what the switch does, so they need the same proof as a reset */
static void command(void)
{
#if UF_POE_PORTS
	UF_X uint32_t v;
#endif

	if (!a_auth || !adopted()) {
		uh_log("unifi: command ignored, response not GCM-authenticated", 0);
	} else if (cmd_is("set-locate")) {
		uh_locate(1);
	} else if (cmd_is("unset-locate")) {
		uh_locate(0);
#if UF_POE_PORTS
	} else if (cmd_is("power-cycle")) {
		v = uf_json_uint(a_p, UF_JK_PORT, 0);
		if (v >= 1 && v <= UF_POE_PORTS) {
			uh_log("unifi: PoE power cycle on port ", (uint16_t)v);
			uh_poe_cycle((uint8_t)v);
		} else {
			uh_log("unifi: power-cycle without a PoE port ignored", 0);
		}
#endif
	} else if (jstr(UF_JK_CMD)) {
		uh_log_x("unifi: controller command ignored: ", jstr(UF_JK_CMD));
	} else {
		uh_log("unifi: controller command ignored", 0);
	}
}

static void handle_response(void)
{
	UF_X uint32_t v;

	use_key(a_mode);
	a_n = uf_tnbu_open(uf_rx, uf_resp.body, uf_self.mac, a_mode == MODE_GCM);
	if (a_n == UF_TNBU_BAD) {
		uf_agent.n_auth_fail++;
		uf_agent.last_terr = uf_tnbu_err;
		uh_log("unifi: response rejected, reason ", uf_tnbu_err);
		return;
	}
	a_auth = (uf_tnbu_flags & UF_TNBU_GCM) != 0;
	if (a_auth)
		a_heard = 1;
	a_p = uf_rx + UF_TNBU_HDR;
	if (!uf_json_scan(a_p, a_n)) {
		uh_log("unifi: malformed response JSON, bytes ", a_n);
		return;
	}
	v = uf_json_uint(a_p, UF_JK_SERVER_TIME, 3);
	if (v != 0xffffffffUL && v > a_now)
		uf_agent.time_base = v - a_now;

	if (type_is("noop")) {
		v = uf_json_uint(a_p, UF_JK_INTERVAL, 0);
		if (v != 0xffffffffUL)
			uf_agent.interval = v < UF_INTERVAL_MIN ? UF_INTERVAL_MIN : (v > UF_INTERVAL_MAX ? UF_INTERVAL_MAX : (uint16_t)v);
		schedule(uf_agent.interval);
	} else if (type_is("setparam")) {
		setparam();
	} else if (is_reset_type()) {
		if (a_auth && adopted())
			uf_agent_forget();
		else
			uh_log("unifi: reset ignored, response not GCM-authenticated", 0);
	} else if (type_is("upgrade")) {
		upgrade();
	} else if (type_is("reboot")) {
		if (a_auth && adopted()) {
			uh_log("unifi: restart requested by the controller", 0);
			uh_reboot();
		} else {
			uh_log("unifi: restart ignored, response not GCM-authenticated", 0);
		}
	} else if (type_is("cmd")) {
		command();
	} else if (jstr(UF_JK_TYPE)) {
		uh_log_x("unifi: unknown response type ignored: ", jstr(UF_JK_TYPE));
	} else {
		uh_log("unifi: response without _type ignored", 0);
	}
}

/* After each inform: did the controller answer? */
static void heard_or_lost(void)
{
	if (a_trying) {
		a_trying = 0;
		if (a_heard && adopted()) {
			uf_agent.lost = 0;
			uf_agent.n_found++;
			/* on trial, the end of the trial stores the state */
			uh_log("unifi: controller found at another address, stored: ",
			       uf_agent.trial ? 1 : uf_store_commit());
		} else {
			uf_memcpy(uf_state.ctrl_ip, a_home, 4);
		}
		return;
	}
	if (a_heard || !adopted() || uf_agent.trial)
		uf_agent.lost = 0;
	else if (uf_agent.lost < 0xff)
		uf_agent.lost++;
}

static void inform_done(UF_X uint8_t result);

void uf_agent_done(UF_X uint8_t result) UF_BANKED
{
	if (uf_agent.phase != UF_AP_BUSY)
		return;
	uf_agent.phase = UF_AP_IDLE;
	a_now = uh_uptime();
	if (a_dl) {
		a_dl = 0;
		download_done(result);
		return;
	}
	inform_done(result);
	heard_or_lost();
}

static void inform_done(UF_X uint8_t result)
{
	if (result != UF_XR_OK || uf_resp.state != UF_RS_DONE) {
		failed();
		return;
	}
	uf_agent.last_status = uf_resp.status;
	if (uf_resp.status != 200) {
		/* An unadopted device gets 404 until someone adopts it */
		if (uf_resp.status == 404 && !adopted())
			succeeded();
		else
			failed();
		return;
	}
	succeeded();
	if (uf_agent.trial)
		confirm();
	if (uf_resp.seen > uf_agent.max_resp)
		uf_agent.max_resp = uf_resp.seen > 0xffff ? 0xffff : (uint16_t)uf_resp.seen;
	if (uf_resp.oversize) {
		uf_agent.n_oversize++;
		uf_agent.last_oversize = uf_resp.seen;
		uh_log("unifi: response larger than buffer, bytes needed ", uf_resp.seen > 0xffff ? 0xffff : (uint16_t)uf_resp.seen);
		return;
	}
	if (uf_resp.body)
		handle_response();
}
