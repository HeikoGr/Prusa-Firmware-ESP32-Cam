/*
 * Interface between the WebRTC part (main.c) and the Prusa Connect signaling (prusa_sig.cpp)
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APP_ICE_SERVERS_MAX  4     /* libpeer: 5 ICE servers, the host candidate is gathered without a server */
#define APP_ICE_URL_MAX      96

/* "stun:host:port", only STUN: libpeer sends all packets from the host socket, a TURN relay candidate of the camera does not work */
typedef struct {
    char urls[APP_ICE_URL_MAX];
} app_ice_server_t;

/* WebRTC, main.c. The functions block until the peer task has done the command */
int app_webrtc_offer(const app_ice_server_t *servers, int count, char *sdp, size_t sdp_size);
int app_webrtc_answer(const char *sdp);
int app_webrtc_candidate(const char *candidate);
void app_webrtc_hangup(void);
const char *app_webrtc_state(void);

/* network, main.c */
const char *app_ip(void);
const char *app_mac(void);
int app_wifi_percent(void);

/* Prusa Connect signaling, prusa_sig.cpp. Token and fingerprint are copied */
void sig_start(const char *token, const char *fingerprint);
void sig_status_json(char *buf, size_t size);

/* masked text for the log: the first 4 characters, then "***" */
void app_mask(const char *in, char *out, size_t size);

#ifdef __cplusplus
}
#endif
