/* TURN client over UDP for the ICE agent, see turn.h */

#include "turn.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>

#include "config.h"
#include "esp_random.h"
#include "ports.h"
#include "utils.h"

#define TURN_COOKIE 0x2112A442

#define TURN_METHOD_ALLOCATE 0x003
#define TURN_METHOD_REFRESH 0x004
#define TURN_METHOD_SEND 0x006
#define TURN_METHOD_DATA 0x007
#define TURN_METHOD_CREATE_PERMISSION 0x008

#define TURN_CLASS_REQUEST 0x000
#define TURN_CLASS_INDICATION 0x010
#define TURN_CLASS_SUCCESS 0x100
#define TURN_CLASS_ERROR 0x110

#define TURN_ATTR_USERNAME 0x0006
#define TURN_ATTR_MESSAGE_INTEGRITY 0x0008
#define TURN_ATTR_ERROR_CODE 0x0009
#define TURN_ATTR_LIFETIME 0x000D
#define TURN_ATTR_XOR_PEER_ADDRESS 0x0012
#define TURN_ATTR_DATA 0x0013
#define TURN_ATTR_REALM 0x0014
#define TURN_ATTR_NONCE 0x0015
#define TURN_ATTR_XOR_RELAYED_ADDRESS 0x0016
#define TURN_ATTR_REQUESTED_TRANSPORT 0x0019
#define TURN_ATTR_XOR_MAPPED_ADDRESS 0x0020

#define TURN_LIFETIME_REQUEST 600     /* s */
#define TURN_PERMISSION_REFRESH 240000 /* ms, a permission lasts 300 s */
#define TURN_RETRY_MS 500
#define TURN_RETRY_MAX 6

typedef struct TurnMsg {
  uint16_t method;
  uint16_t cls;
  uint8_t tid[12];
  int error;
  char realm[64];
  char nonce[128];
  int has_relayed;
  Address relayed;
  int has_mapped;
  Address mapped;
  int has_peer;
  Address peer;
  uint32_t lifetime;
  const uint8_t* data;
  int data_len;
} TurnMsg;

/* ---------------- encoding ---------------- */

static void turn_put16(uint8_t* p, uint16_t v) {
  p[0] = v >> 8;
  p[1] = v & 0xFF;
}

static uint16_t turn_get16(const uint8_t* p) {
  return (p[0] << 8) | p[1];
}

static void turn_new_tid(uint8_t* tid) {
  for (int i = 0; i < 12; i += 4) {
    uint32_t r = esp_random();
    memcpy(tid + i, &r, 4);
  }
}

/* header, returns 20 */
static int turn_msg_init(uint8_t* buf, uint16_t method, uint16_t cls, const uint8_t* tid) {
  turn_put16(buf, method | cls);
  turn_put16(buf + 2, 0);
  buf[4] = 0x21;
  buf[5] = 0x12;
  buf[6] = 0xA4;
  buf[7] = 0x42;
  memcpy(buf + 8, tid, 12);
  return 20;
}

static int turn_add_attr(uint8_t* buf, int pos, int size, uint16_t type, const void* value, int len) {
  int padded = (len + 3) & ~3;
  if (pos + 4 + padded > size) {
    return -1;
  }
  turn_put16(buf + pos, type);
  turn_put16(buf + pos + 2, len);
  if (len > 0) {
    memcpy(buf + pos + 4, value, len);
  }
  memset(buf + pos + 4 + len, 0, padded - len);
  pos += 4 + padded;
  turn_put16(buf + 2, pos - 20);
  return pos;
}

static int turn_add_xor_addr(uint8_t* buf, int pos, int size, uint16_t type, const Address* addr) {
  uint8_t v[8];
  const uint8_t* ip = (const uint8_t*)&addr->sin.sin_addr.s_addr;
  v[0] = 0;
  v[1] = 0x01; /* IPv4 */
  turn_put16(v + 2, addr->port ^ 0x2112);
  v[4] = ip[0] ^ 0x21;
  v[5] = ip[1] ^ 0x12;
  v[6] = ip[2] ^ 0xA4;
  v[7] = ip[3] ^ 0x42;
  return turn_add_attr(buf, pos, size, type, v, sizeof(v));
}

static int turn_add_auth(TurnClient* turn, uint8_t* buf, int pos, int size) {
  if ((pos = turn_add_attr(buf, pos, size, TURN_ATTR_USERNAME, turn->username, strlen(turn->username))) < 0) return -1;
  if ((pos = turn_add_attr(buf, pos, size, TURN_ATTR_REALM, turn->realm, strlen(turn->realm))) < 0) return -1;
  if ((pos = turn_add_attr(buf, pos, size, TURN_ATTR_NONCE, turn->nonce, strlen(turn->nonce))) < 0) return -1;
  if (pos + 24 > size) return -1;
  /* the length in the header includes MESSAGE-INTEGRITY, the HMAC covers the message before it */
  turn_put16(buf + 2, pos + 24 - 20);
  turn_put16(buf + pos, TURN_ATTR_MESSAGE_INTEGRITY);
  turn_put16(buf + pos + 2, 20);
  utils_get_hmac_sha1((const char*)buf, pos, (const char*)turn->key, sizeof(turn->key), buf + pos + 4);
  return pos + 24;
}

static void turn_update_key(TurnClient* turn) {
  char input[sizeof(turn->username) + sizeof(turn->realm) + sizeof(turn->password) + 3];
  snprintf(input, sizeof(input), "%s:%s:%s", turn->username, turn->realm, turn->password);
  utils_get_md5(input, strlen(input), turn->key);
}

/* ---------------- decoding ---------------- */

static void turn_get_xor_addr(const uint8_t* v, int len, Address* addr) {
  memset(addr, 0, sizeof(*addr));
  if ((len < 8) || (v[1] != 0x01)) {
    return;
  }
  uint8_t ip[4] = {v[4] ^ 0x21, v[5] ^ 0x12, v[6] ^ 0xA4, v[7] ^ 0x42};
  addr_set_family(addr, AF_INET);
  memcpy(&addr->sin.sin_addr.s_addr, ip, 4);
  addr_set_port(addr, turn_get16(v + 2) ^ 0x2112);
}

static int turn_parse(const uint8_t* buf, int len, TurnMsg* msg) {
  memset(msg, 0, sizeof(*msg));
  if ((len < 20) || (buf[0] & 0xC0) || (buf[4] != 0x21) || (buf[5] != 0x12) || (buf[6] != 0xA4) || (buf[7] != 0x42)) {
    return -1;
  }
  int total = turn_get16(buf + 2) + 20;
  if (total > len) {
    return -1;
  }
  uint16_t type = turn_get16(buf);
  msg->cls = type & 0x0110;
  msg->method = type & 0x3EEF;
  memcpy(msg->tid, buf + 8, 12);
  int pos = 20;
  while (pos + 4 <= total) {
    uint16_t at = turn_get16(buf + pos);
    int al = turn_get16(buf + pos + 2);
    const uint8_t* v = buf + pos + 4;
    if (pos + 4 + al > total) {
      return -1;
    }
    switch (at) {
      case TURN_ATTR_ERROR_CODE:
        if (al >= 4) msg->error = (v[2] & 0x07) * 100 + v[3];
        break;
      case TURN_ATTR_REALM:
        if (al < (int)sizeof(msg->realm)) memcpy(msg->realm, v, al);
        break;
      case TURN_ATTR_NONCE:
        if (al < (int)sizeof(msg->nonce)) memcpy(msg->nonce, v, al);
        break;
      case TURN_ATTR_XOR_RELAYED_ADDRESS:
        turn_get_xor_addr(v, al, &msg->relayed);
        msg->has_relayed = 1;
        break;
      case TURN_ATTR_XOR_MAPPED_ADDRESS:
        turn_get_xor_addr(v, al, &msg->mapped);
        msg->has_mapped = 1;
        break;
      case TURN_ATTR_XOR_PEER_ADDRESS:
        turn_get_xor_addr(v, al, &msg->peer);
        msg->has_peer = 1;
        break;
      case TURN_ATTR_LIFETIME:
        if (al >= 4) msg->lifetime = ((uint32_t)v[0] << 24) | ((uint32_t)v[1] << 16) | (v[2] << 8) | v[3];
        break;
      case TURN_ATTR_DATA:
        msg->data = v;
        msg->data_len = al;
        break;
      default:
        break;
    }
    pos += 4 + ((al + 3) & ~3);
  }
  return 0;
}

/* a 401/438 answer: new realm/nonce for the next request. 1 = the request can be sent again */
static int turn_take_nonce(TurnClient* turn, const TurnMsg* msg) {
  if (((msg->error != 401) && (msg->error != 438)) || (msg->nonce[0] == '\0')) {
    return 0;
  }
  strlcpy(turn->nonce, msg->nonce, sizeof(turn->nonce));
  if ((msg->realm[0] != '\0') && (strcmp(msg->realm, turn->realm) != 0)) {
    strlcpy(turn->realm, msg->realm, sizeof(turn->realm));
    turn_update_key(turn);
  }
  return 1;
}

/* ---------------- sending ---------------- */

static int turn_sendto(TurnClient* turn, UdpSocket* sock, const uint8_t* buf, int len) {
  Address server = turn->server;
  return udp_socket_sendto(sock, &server, buf, len);
}

static int turn_send_allocate(TurnClient* turn, UdpSocket* sock, const uint8_t* tid, int auth) {
  uint8_t buf[512];
  uint8_t transport[4] = {17, 0, 0, 0}; /* UDP */
  uint8_t lifetime[4] = {0, 0, TURN_LIFETIME_REQUEST >> 8, TURN_LIFETIME_REQUEST & 0xFF};
  int pos = turn_msg_init(buf, TURN_METHOD_ALLOCATE, TURN_CLASS_REQUEST, tid);
  pos = turn_add_attr(buf, pos, sizeof(buf), TURN_ATTR_REQUESTED_TRANSPORT, transport, 4);
  pos = turn_add_attr(buf, pos, sizeof(buf), TURN_ATTR_LIFETIME, lifetime, 4);
  if (auth && (pos > 0)) {
    pos = turn_add_auth(turn, buf, pos, sizeof(buf));
  }
  return (pos > 0) ? turn_sendto(turn, sock, buf, pos) : -1;
}

static int turn_send_refresh(TurnClient* turn, UdpSocket* sock, uint32_t lifetime_s) {
  uint8_t buf[512];
  uint8_t lifetime[4] = {0, 0, (lifetime_s >> 8) & 0xFF, lifetime_s & 0xFF};
  turn_new_tid(turn->refresh_tid);
  int pos = turn_msg_init(buf, TURN_METHOD_REFRESH, TURN_CLASS_REQUEST, turn->refresh_tid);
  pos = turn_add_attr(buf, pos, sizeof(buf), TURN_ATTR_LIFETIME, lifetime, 4);
  if (pos > 0) {
    pos = turn_add_auth(turn, buf, pos, sizeof(buf));
  }
  return (pos > 0) ? turn_sendto(turn, sock, buf, pos) : -1;
}

static int turn_send_permission(TurnClient* turn, UdpSocket* sock, TurnPermission* perm) {
  uint8_t buf[512];
  Address peer;
  memset(&peer, 0, sizeof(peer));
  addr_set_family(&peer, AF_INET);
  peer.sin.sin_addr.s_addr = perm->ip;
  addr_set_port(&peer, 0);
  turn_new_tid(perm->tid);
  perm->sent = ports_get_epoch_time();
  perm->tries++;
  int pos = turn_msg_init(buf, TURN_METHOD_CREATE_PERMISSION, TURN_CLASS_REQUEST, perm->tid);
  pos = turn_add_xor_addr(buf, pos, sizeof(buf), TURN_ATTR_XOR_PEER_ADDRESS, &peer);
  if (pos > 0) {
    pos = turn_add_auth(turn, buf, pos, sizeof(buf));
  }
  return (pos > 0) ? turn_sendto(turn, sock, buf, pos) : -1;
}

/* ---------------- allocation ---------------- */

static int turn_wait_response(TurnClient* turn, UdpSocket* sock, const uint8_t* tid, uint8_t* buf, int size, TurnMsg* msg, int timeout_ms) {
  uint32_t start = ports_get_epoch_time();
  Address from;
  while ((int)(ports_get_epoch_time() - start) < timeout_ms) {
    fd_set rfds;
    struct timeval tv = {0, 20000};
    FD_ZERO(&rfds);
    FD_SET(sock->fd, &rfds);
    if (select(sock->fd + 1, &rfds, NULL, NULL, &tv) <= 0) {
      continue;
    }
    int len = udp_socket_recvfrom(sock, &from, buf, size);
    if ((len > 0) && turn_is_server(turn, &from) && (turn_parse(buf, len, msg) == 0) && (memcmp(msg->tid, tid, 12) == 0)) {
      return 0;
    }
  }
  return -1;
}

int turn_allocate(TurnClient* turn, UdpSocket* sock, const Address* server, const char* username, const char* password, int timeout_ms) {
  uint8_t buf[600];
  uint8_t tid[12];
  TurnMsg msg;
  int auth = 0;

  memset(turn, 0, sizeof(*turn));
  turn->server = *server;
  strlcpy(turn->username, username ? username : "", sizeof(turn->username));
  strlcpy(turn->password, password ? password : "", sizeof(turn->password));

  /* 1st request without credentials: 401 with realm and nonce. A lost packet: one more try */
  for (int attempt = 0; attempt < 4; attempt++) {
    turn_new_tid(tid);
    if (turn_send_allocate(turn, sock, tid, auth) < 0) {
      return -1;
    }
    if (turn_wait_response(turn, sock, tid, buf, sizeof(buf), &msg, timeout_ms) < 0) {
      LOGW("TURN: no answer to Allocate");
      continue;
    }
    if (msg.cls == TURN_CLASS_SUCCESS) {
      if (!msg.has_relayed || (msg.relayed.family != AF_INET)) {
        LOGW("TURN: Allocate without relayed IPv4 address");
        return -1;
      }
      turn->relayed = msg.relayed;
      turn->mapped = msg.mapped;
      turn->lifetime = (msg.lifetime > 0) ? msg.lifetime : TURN_LIFETIME_REQUEST;
      turn->refreshed = ports_get_epoch_time();
      turn->active = 1;
      return 0;
    }
    if (turn_take_nonce(turn, &msg)) {
      auth = 1;
      continue;
    }
    LOGW("TURN: Allocate error %d", msg.error);
    return -1;
  }
  return -1;
}

/* ---------------- runtime ---------------- */

int turn_is_server(TurnClient* turn, const Address* addr) {
  return (turn->server.family == AF_INET) && addr_equal(&turn->server, addr);
}

static int turn_private_ip(uint32_t ip_n) {
#if defined(TURN_HOST_TEST)
  return 0; /* the host test runs on 127.0.0.1 */
#endif
  const uint8_t* b = (const uint8_t*)&ip_n;
  return (b[0] == 10) || (b[0] == 127) || ((b[0] == 172) && ((b[1] & 0xF0) == 16)) || ((b[0] == 192) && (b[1] == 168)) ||
         ((b[0] == 169) && (b[1] == 254)) || (b[0] == 0);
}

int turn_peer_allowed(const Address* peer) {
  return (peer->family == AF_INET) && !turn_private_ip(peer->sin.sin_addr.s_addr);
}

static TurnPermission* turn_find_permission(TurnClient* turn, uint32_t ip) {
  for (int i = 0; i < turn->perm_count; i++) {
    if (turn->perms[i].ip == ip) {
      return &turn->perms[i];
    }
  }
  return NULL;
}

void turn_add_permission(TurnClient* turn, UdpSocket* sock, const Address* peer) {
  if (!turn->active || (peer->family != AF_INET) || turn_private_ip(peer->sin.sin_addr.s_addr)) {
    return;
  }
  if ((turn_find_permission(turn, peer->sin.sin_addr.s_addr) != NULL) || (turn->perm_count >= TURN_MAX_PERMISSIONS)) {
    return;
  }
  TurnPermission* perm = &turn->perms[turn->perm_count++];
  memset(perm, 0, sizeof(*perm));
  perm->ip = peer->sin.sin_addr.s_addr;
  turn_send_permission(turn, sock, perm);
}

int turn_handle_packet(TurnClient* turn, UdpSocket* sock, uint8_t* buf, int len, Address* peer) {
  TurnMsg msg;
  if (turn_parse(buf, len, &msg) != 0) {
    return -1;
  }
  if ((msg.method == TURN_METHOD_DATA) && (msg.cls == TURN_CLASS_INDICATION)) {
    if (!msg.has_peer || (msg.data == NULL) || (msg.data_len <= 0)) {
      return 0;
    }
    *peer = msg.peer;
    int data_len = msg.data_len;
    memmove(buf, msg.data, data_len);
    turn->recv_packets++;
    return data_len;
  }
  if (msg.method == TURN_METHOD_CREATE_PERMISSION) {
    for (int i = 0; i < turn->perm_count; i++) {
      TurnPermission* perm = &turn->perms[i];
      if (memcmp(perm->tid, msg.tid, 12) != 0) {
        continue;
      }
      if (msg.cls == TURN_CLASS_SUCCESS) {
        perm->granted = ports_get_epoch_time();
        perm->tries = 0;
      } else if (turn_take_nonce(turn, &msg)) {
        turn_send_permission(turn, sock, perm);
      } else {
        LOGW("TURN: permission error %d", msg.error);
        perm->tries = TURN_RETRY_MAX; /* e.g. 403: the server does not allow this peer */
      }
      break;
    }
    return 0;
  }
  if ((msg.method == TURN_METHOD_REFRESH) && (memcmp(turn->refresh_tid, msg.tid, 12) == 0)) {
    if (msg.cls == TURN_CLASS_SUCCESS) {
      turn->refreshed = ports_get_epoch_time();
      turn->refresh_sent = 0;
      if (msg.lifetime > 0) {
        turn->lifetime = msg.lifetime;
      }
    } else if (turn_take_nonce(turn, &msg)) {
      turn_send_refresh(turn, sock, TURN_LIFETIME_REQUEST);
      turn->refresh_sent = ports_get_epoch_time();
    } else {
      LOGW("TURN: refresh error %d", msg.error);
      turn->refresh_sent = 0;
      turn->refreshed = ports_get_epoch_time(); /* no loop of failing refreshes */
    }
    return 0;
  }
  return 0;
}

int turn_send(TurnClient* turn, UdpSocket* sock, const Address* peer, const uint8_t* data, int len) {
  uint8_t buf[CONFIG_MTU + 64];
  uint8_t tid[12];
  if (!turn->active || (peer->family != AF_INET)) {
    return -1;
  }
  if (turn_find_permission(turn, peer->sin.sin_addr.s_addr) == NULL) {
    turn_add_permission(turn, sock, peer);
  }
  turn_new_tid(tid);
  int pos = turn_msg_init(buf, TURN_METHOD_SEND, TURN_CLASS_INDICATION, tid);
  pos = turn_add_xor_addr(buf, pos, sizeof(buf), TURN_ATTR_XOR_PEER_ADDRESS, peer);
  if (pos > 0) {
    pos = turn_add_attr(buf, pos, sizeof(buf), TURN_ATTR_DATA, data, len);
  }
  if (pos < 0) {
    return -1;
  }
  turn->sent_packets++;
  return (turn_sendto(turn, sock, buf, pos) < 0) ? -1 : len;
}

void turn_maintain(TurnClient* turn, UdpSocket* sock) {
  if (!turn->active) {
    return;
  }
  uint32_t now = ports_get_epoch_time();

  /* allocation: refresh one minute before the end of its lifetime, a lost answer: again after 1 s */
  uint32_t refresh_at = (turn->lifetime > 120) ? (turn->lifetime - 60) * 1000 : turn->lifetime * 500;
  if (turn->refresh_sent != 0) {
    if ((now - turn->refresh_sent) > 1000) {
      turn_send_refresh(turn, sock, TURN_LIFETIME_REQUEST);
      turn->refresh_sent = now;
    }
  } else if ((now - turn->refreshed) > refresh_at) {
    turn_send_refresh(turn, sock, TURN_LIFETIME_REQUEST);
    turn->refresh_sent = now;
  }

  /* permissions: retry while not granted, refresh after 4 min */
  for (int i = 0; i < turn->perm_count; i++) {
    TurnPermission* perm = &turn->perms[i];
    if (perm->granted == 0) {
      if ((perm->tries < TURN_RETRY_MAX) && ((now - perm->sent) > TURN_RETRY_MS)) {
        turn_send_permission(turn, sock, perm);
      }
    } else if (((now - perm->granted) > TURN_PERMISSION_REFRESH) && ((now - perm->sent) > TURN_RETRY_MS) && (perm->tries < TURN_RETRY_MAX)) {
      turn_send_permission(turn, sock, perm);
    }
  }
}

void turn_release(TurnClient* turn, UdpSocket* sock) {
  if (turn->active && (sock->fd >= 0)) {
    turn_send_refresh(turn, sock, 0);
  }
  turn->active = 0;
}
