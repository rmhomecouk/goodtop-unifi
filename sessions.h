#ifndef _SESSIONS_H_
#define _SESSIONS_H_

#include <stdint.h>

#define SESSIONS 4
#define SESSION_ID_LENGTH 12

extern __xdata char session_id[SESSIONS][SESSION_ID_LENGTH + 1];
extern __xdata uint32_t last_session_use[SESSIONS];

/* API token (see doc/api-token.md). A token never sets "authenticated": it only
 * sets token_scope, and httpd.c lets it through a short list of endpoints. */
#define TOKEN_MIN 16
#define TOKEN_MAX 32
#define TOKEN_NONE 0
#define TOKEN_RO 1
#define TOKEN_RW 2
/* The token, NUL terminated; empty means no token */
extern __xdata char api_token[TOKEN_MAX + 1];
extern __xdata uint8_t api_token_rw;
/* Scope the current request's Authorization header earned */
extern __xdata uint8_t token_scope;
/* Sets token_scope if the header value in bearer is "Bearer <the token>" */
void token_check(void) __banked;
/* Whether the current token may GET this path (NUL terminated, no query) */
uint8_t token_allows_get(__xdata uint8_t *path) __banked;

/* No session at boot */
void session_init(void) __banked;
/* Sets authenticated if the cookie in session belongs to a live session */
void session_check(void) __banked;
/* Starts a session at now and writes its id to outbuf at slen */
void session_new(void) __banked;

#endif
