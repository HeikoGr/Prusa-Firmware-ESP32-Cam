#ifndef TURN_H_
#define TURN_H_

/* TURN client over UDP (RFC 8656) for the ICE agent: one allocation on the host socket of the agent.
   The relay sends with Send indications and receives Data indications; a permission for each IP of the
   peer. Long-term credentials (MESSAGE-INTEGRITY HMAC-SHA1). Only IPv4. */

#include <stdint.h>

#include "address.h"
#include "socket.h"

#define TURN_MAX_PERMISSIONS 12

typedef struct TurnPermission {
  uint32_t ip;          /* network order */
  uint32_t granted;     /* ms of the last success, 0 = not yet */
  uint32_t sent;        /* ms of the last request */
  int tries;
  uint8_t tid[12];
} TurnPermission;

typedef struct TurnClient {
  int active;                 /* allocation established */
  Address server;
  char username[128];
  char password[128];
  char realm[64];
  char nonce[128];
  uint8_t key[16];            /* MD5(username:realm:password) */
  Address relayed;
  Address mapped;
  uint32_t lifetime;          /* s */
  uint32_t refreshed;         /* ms of the last allocate/refresh */
  uint32_t refresh_sent;      /* ms of the pending refresh, 0 = none */
  uint8_t refresh_tid[12];
  TurnPermission perms[TURN_MAX_PERMISSIONS];
  int perm_count;
  uint32_t sent_packets;
  uint32_t recv_packets;
} TurnClient;

/* Allocation (blocking, a few round trips). 0 = OK: relayed and mapped address are set */
int turn_allocate(TurnClient* turn, UdpSocket* sock, const Address* server, const char* username, const char* password, int timeout_ms);

/* Packet from addr: a packet of the TURN server? 1 = yes */
int turn_is_server(TurnClient* turn, const Address* addr);

/* Packet of the TURN server: a Data indication is unpacked in place (return: data length, peer in *peer);
   0 = a control message (handled); -1 = not a valid TURN message */
int turn_handle_packet(TurnClient* turn, UdpSocket* sock, uint8_t* buf, int len, Address* peer);

/* Data to the peer through the relay (Send indication). A permission for the peer is requested when needed */
int turn_send(TurnClient* turn, UdpSocket* sock, const Address* peer, const uint8_t* data, int len);

/* 1 = the relay can reach this peer (public IPv4) */
int turn_peer_allowed(const Address* peer);

/* Request a permission for the IP of the peer (public IPv4 only) */
void turn_add_permission(TurnClient* turn, UdpSocket* sock, const Address* peer);

/* Refresh of the allocation and the permissions, retries. Call often (every loop) */
void turn_maintain(TurnClient* turn, UdpSocket* sock);

/* Delete the allocation (Refresh with lifetime 0), without waiting for the answer */
void turn_release(TurnClient* turn, UdpSocket* sock);

#endif  // TURN_H_
