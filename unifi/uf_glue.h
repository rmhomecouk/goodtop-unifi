/*
 * Entry points of the UniFi agent for the rest of the firmware (built with -DUNIFI)
 */
#ifndef _UF_GLUE_H_
#define _UF_GLUE_H_

#include <stdint.h>

extern __xdata uint8_t uf_rx_port;
/* Logical port the default gateway was last heard on, 0xff when unknown */
extern __xdata uint8_t uf_gw_port;
/* The agent looks for its controller: the receive path notes in uf_ssh_ip
 * who sends a TCP SYN to port 22 (the controller tries SSH on a device that
 * it hears but that does not inform) */
extern __xdata uint8_t uf_find_on;
extern __xdata uint8_t uf_ssh_ip[4];
extern __xdata uint16_t uf_busy_ticks;	/* rtlplayground.c: ticks the main loop was not asleep */
extern __xdata uint8_t uf_dhcp_ctrl[4];	/* dhcp.c: controller from DHCP option 43, zero when none */

void uf_tcp_appcall(void) __banked;
void uf_udp_appcall(void) __banked;
void uf_glue_poll(void) __banked;
void uf_cli(void) __banked;
/* Starts the agent after the startup configuration ran, unless it said "unifi off" */
void uf_glue_autostart(void) __banked;
/* Forgets the UniFi adoption in flash (reset button); the nonce epoch is kept */
void uf_factory_reset(void) __banked;
/* Writes the /unifi.json response (HTTP header and body) to outbuf at slen */
void uf_send_json(void) __banked;
/* 1 while a UniFi controller manages the switch */
uint8_t uf_is_adopted(void) __banked;

#endif
