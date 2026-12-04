/*
 * UniFi device agent: discovery, inform cycle, adoption and provisioning.
 *
 * The platform glue calls uf_agent_poll() from the main loop, drives the TCP
 * connection with uf_xfer and uf_agent_rx(), and reports the end of each
 * exchange with uf_agent_done(). An exchange is an inform, or the download
 * of a firmware image the controller asked for.
 */
#ifndef _UF_AGENT_H_
#define _UF_AGENT_H_

#include "uf_port.h"

/* The inform JSON takes up to 0.8 KiB per reported port, and 1 KiB for the
 * UF_MACS_MAX clients of one report */
#ifndef UF_TX_SIZE
#if UF_NPORTS <= 5
#define UF_TX_SIZE	7680
#else
#define UF_TX_SIZE	12800
#endif
#endif
/*
 * The request and the response share one buffer: the response only comes
 * when the controller has the whole request, and the first byte of a response
 * ends the sending (uf_resp_feed). The buffer is as large as the request
 * needs and at least UF_RX_MIN, which is also the largest response taken:
 * the largest seen is about 3 KiB, and each claimed capability bit adds lines
 * for every port.
 */
#ifndef UF_RX_MIN
#define UF_RX_MIN	8192
#endif
#if UF_TX_SIZE > UF_RX_MIN
#define UF_BUF_SIZE	UF_TX_SIZE
#else
#define UF_BUF_SIZE	UF_RX_MIN
#endif
#define UF_RX_SIZE	UF_BUF_SIZE

/* Agent phases */
#define UF_AP_OFF	0	/* disabled */
#define UF_AP_IDLE	1	/* waiting for the next inform */
#define UF_AP_BUSY	2	/* exchange in progress */

/* Outcome of an exchange, for uf_agent_done() */
#define UF_XR_OK	0	/* response complete (uf_resp) */
#define UF_XR_CONNECT	1	/* could not connect */
#define UF_XR_ABORT	2	/* reset, timeout or protocol error */

#define UF_INTERVAL_MIN	5
#define UF_INTERVAL_MAX	300
#define UF_BACKOFF_MAX	120
#define UF_XFER_TIMEOUT	20
/*
 * A configuration that replaces an earlier one is on trial until an inform
 * gets through with it. Without one in UF_TRIAL_SECS the earlier
 * configuration is applied again. A configuration that went this way
 * UF_TRIAL_TRIES times is refused until it changes or the switch restarts.
 */
#define UF_TRIAL_SECS	150
#define UF_LOST_TRIES	4	/* informs without an answer before the device looks for its controller */
#define UF_TRIAL_RETRY	15	/* longest wait between informs during the trial */
#define UF_TRIAL_TRIES	2

struct uf_agent {
	uint8_t phase;
	uint8_t enabled;
	/* UDP discovery makes the controller adopt over SSH, which this device
	 * does not have (UCG, Network 10.6.109: "RPC adopt failed"). Without it
	 * the controller adopts through the inform channel. Off by default. */
	uint8_t discovery;
	uint32_t next_inform;
	uint32_t next_disc;
	uint32_t busy_since;
	uint16_t interval;
	uint16_t backoff;
	uint8_t epoch_ok;	/* this boot's nonce epoch is committed */
	uint8_t nonce_ctr[8];
	uint8_t applied;	/* a system_cfg was applied this boot */
	uint8_t trial;		/* the applied configuration is not confirmed yet */
	uint32_t trial_since;
	uint8_t n_rollback;	/* times the earlier configuration came back */
	uint32_t time_base;	/* controller UTC seconds minus uptime, 0 when unknown */
	/* counters and last results for status and tests */
	uint16_t n_inform;
	uint16_t n_ok;
	uint16_t n_fail;
	uint16_t n_auth_fail;
	uint16_t n_oversize;
	uint32_t last_oversize;
	uint16_t max_resp;
	uint8_t last_cfg_err;
	uint8_t last_apply_err;
	uint16_t last_status;
	uint8_t last_terr;
	uint8_t lost;		/* informs in a row without an authenticated answer, adopted only */
	uint8_t n_found;	/* times the controller was found at another address */
};

extern UF_X struct uf_agent uf_agent;
extern UF_X uint8_t uf_buf[UF_BUF_SIZE];
#define uf_tx	uf_buf	/* the request, until the response starts */
#define uf_rx	uf_buf	/* the response */

/* Loads persistent state; ctrl_ip/port is the configured controller for an unadopted device */
void uf_agent_init(UF_X const uint8_t * UF_X mac, UF_X const uint8_t * UF_X ctrl_ip, UF_X uint16_t ctrl_port) UF_BANKED;
void uf_agent_poll(void) UF_BANKED;
/* Received bytes of the answer. Returns the UF_RS_* state: the glue ends the
 * exchange at UF_RS_DONE and UF_RS_ERROR */
uint8_t uf_agent_rx(UF_X const uint8_t * UF_X p, UF_X uint16_t n) UF_BANKED;
void uf_agent_done(UF_X uint8_t result) UF_BANKED;
/* The operator gives the address of the controller (CLI). An adopted device
 * keeps its key and informs there from now on: this is how it follows a
 * controller that got another address. Returns 0 if the address did not get
 * into the flash. */
uint8_t uf_agent_ctrl(UF_X const uint8_t * UF_X ip, UF_X uint16_t port) UF_BANKED;
/* 1 when an adopted device has lost its controller and is free to try an
 * address: the glue then looks for one. While this state lasts, the device
 * also sends the discovery packets. */
uint8_t uf_agent_lost(void) UF_BANKED;
/* The next inform goes to ip. An authenticated answer from there makes it the
 * address of the controller, and it is stored. After anything else the device
 * is back at the address that it had. Only the controller has the key, thus a
 * wrong address cannot take the device. */
void uf_agent_try(UF_X const uint8_t * UF_X ip) UF_BANKED;
/* Clears the adoption locally (CLI) */
uint8_t uf_agent_forget(void) UF_BANKED;
/* The glue aborts the exchange when this returns 1 */
uint8_t uf_agent_expired(void) UF_BANKED;

#endif
