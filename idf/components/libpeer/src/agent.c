#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#include "agent.h"
#include "esp_random.h"
#include "base64.h"
#include "ice.h"
#include "ports.h"
#include "socket.h"
#include "stun.h"
#include "utils.h"

#define AGENT_POLL_TIMEOUT 1
#define AGENT_CONNCHECK_MAX 1000
#define AGENT_CONNCHECK_PERIOD 100
#define AGENT_STUN_RECV_MAXTIMES 1000
#define AGENT_CHECK_PACE_MS 20
#define AGENT_CHECK_RTO_MS 250
#define AGENT_CHECK_MAX_SENT 160

void agent_clear_candidates(Agent* agent) {
  agent->local_candidates_count = 0;
  agent->remote_candidates_count = 0;
  agent->candidate_pairs_num = 0;
  agent->selected_pair = NULL;
  agent->nominated_pair = NULL;
  agent->check_index = 0;
  agent->check_last = 0;
  agent->check_start = 0;
  agent->check_report = 0;
  agent->requests_in = 0;
  agent->responses_in = 0;
  agent->send_errors = 0;
  agent->packets_in[0] = 0;
  agent->packets_in[1] = 0;
  agent->dropped_in = 0;
  agent->bad_checks = 0;
}

int agent_create(Agent* agent) {
  int ret;
  agent->turn_fb_state = 0;
  agent->local_trickle_ready = 0;
  if ((ret = udp_socket_open(&agent->udp_sockets[0], AF_INET, 0)) < 0) {
    LOGE("Failed to create UDP socket.");
    return ret;
  }
  LOGI("create IPv4 UDP socket: %d", agent->udp_sockets[0].fd);

#if CONFIG_IPV6
  if ((ret = udp_socket_open(&agent->udp_sockets[1], AF_INET6, 0)) < 0) {
    /* without IPv6 the agent works with IPv4 only */
    LOGW("No IPv6 UDP socket");
    agent->udp_sockets[1].fd = -1;
  }
  LOGI("create IPv6 UDP socket: %d", agent->udp_sockets[1].fd);
#endif

  agent_clear_candidates(agent);
  memset(agent->remote_ufrag, 0, sizeof(agent->remote_ufrag));
  memset(agent->remote_upwd, 0, sizeof(agent->remote_upwd));
  return 0;
}

void agent_destroy(Agent* agent) {
  turn_release(&agent->turn, &agent->udp_sockets[0]);
  if (agent->udp_sockets[0].fd > 0) {
    udp_socket_close(&agent->udp_sockets[0]);
  }

#if CONFIG_IPV6
  if (agent->udp_sockets[1].fd > 0) {
    udp_socket_close(&agent->udp_sockets[1]);
  }
#endif
}

static int agent_socket_recv(Agent* agent, Address* addr, uint8_t* buf, int len) {
  int ret = -1;
  int i = 0;
  int maxfd = -1;
  fd_set rfds;
  struct timeval tv;
  int addr_type[] = {
    AF_INET,
#if CONFIG_IPV6
    AF_INET6,
#endif
  };

  tv.tv_sec = 0;
  tv.tv_usec = AGENT_POLL_TIMEOUT * 1000;
  FD_ZERO(&rfds);

  for (i = 0; i < sizeof(addr_type) / sizeof(addr_type[0]); i++) {
    if (agent->udp_sockets[i].fd > maxfd) {
      maxfd = agent->udp_sockets[i].fd;
    }
    if (agent->udp_sockets[i].fd < 0) {
      continue;
    }
    if (agent->udp_sockets[i].fd >= 0) {
      FD_SET(agent->udp_sockets[i].fd, &rfds);
    }
  }

  ret = select(maxfd + 1, &rfds, NULL, NULL, &tv);
  if (ret < 0) {
    LOGE("select error");
  } else if (ret == 0) {
    // timeout
  } else {
    for (i = 0; i < (int)(sizeof(addr_type) / sizeof(addr_type[0])); i++) {
      if ((agent->udp_sockets[i].fd >= 0) && FD_ISSET(agent->udp_sockets[i].fd, &rfds)) {
        Address from;
        memset(buf, 0, len);
        ret = udp_socket_recvfrom(&agent->udp_sockets[i], &from, buf, len);
        agent->recv_via_relay = 0;
        if ((ret > 0) && (i < 2)) {
          agent->packets_in[i]++;
        }
        if ((ret > 0) && (i == 0) && agent->turn.active && turn_is_server(&agent->turn, &from)) {
          /* Data indication: the data of the peer; other TURN messages are handled here */
          ret = turn_handle_packet(&agent->turn, &agent->udp_sockets[0], buf, ret, &from);
          if (ret > 0) {
            agent->recv_via_relay = 1;
          } else {
            ret = 0;
          }
        }
        if (addr) {
          *addr = from;
        }
        break;
      }
    }
  }

  return ret;
}

static int agent_socket_recv_attempts(Agent* agent, Address* addr, uint8_t* buf, int len, int maxtimes) {
  int ret = -1;
  int i = 0;
  for (i = 0; i < maxtimes; i++) {
    if ((ret = agent_socket_recv(agent, addr, buf, len)) != 0) {
      break;
    }
  }
  return ret;
}

static int agent_socket_send(Agent* agent, Address* addr, const uint8_t* buf, int len) {
  int ret;
  switch (addr->family) {
    case AF_INET6:
      ret = (agent->udp_sockets[1].fd >= 0) ? udp_socket_sendto(&agent->udp_sockets[1], addr, buf, len) : -1;
      break;
    case AF_INET:
    default:
      ret = udp_socket_sendto(&agent->udp_sockets[0], addr, buf, len);
      break;
  }
  if (ret < 0) {
    agent->send_errors++;
  }
  return ret;
}

/* from the local candidate of a pair: a relay candidate sends through the TURN server */
static int agent_socket_send_from(Agent* agent, IceCandidate* local, Address* addr, const uint8_t* buf, int len) {
  if ((local != NULL) && (local->type == ICE_CANDIDATE_TYPE_RELAY)) {
    return turn_send(&agent->turn, &agent->udp_sockets[0], addr, buf, len);
  }
  return agent_socket_send(agent, addr, buf, len);
}

static int agent_create_host_addr(Agent* agent) {
  int i, j;
  const char* iface_prefx[] = {CONFIG_IFACE_PREFIX};
  IceCandidate* ice_candidate;
  int addr_type[] = {
    AF_INET,
#if CONFIG_IPV6
    AF_INET6,
#endif
  };

  for (i = 0; i < sizeof(addr_type) / sizeof(addr_type[0]); i++) {
    if (agent->udp_sockets[i].fd < 0) {
      continue;
    }
    for (j = 0; j < sizeof(iface_prefx) / sizeof(iface_prefx[0]); j++) {
      ice_candidate = agent->local_candidates + agent->local_candidates_count;
      // only copy port and family to addr of ice candidate
      ice_candidate_create(ice_candidate, agent->local_candidates_count, ICE_CANDIDATE_TYPE_HOST,
                           &agent->udp_sockets[i].bind_addr);
      // if resolve host addr, add to local candidate
      if (ports_get_host_addr(&ice_candidate->addr, iface_prefx[j])) {
        agent->local_candidates_count++;
      }
    }
  }

  return 0;
}

static int agent_create_stun_addr(Agent* agent, Address* serv_addr) {
  int ret = -1;
  Address bind_addr;
  StunMessage send_msg;
  StunMessage recv_msg;
  memset(&send_msg, 0, sizeof(send_msg));
  memset(&recv_msg, 0, sizeof(recv_msg));

  stun_msg_create(&send_msg, STUN_CLASS_REQUEST | STUN_METHOD_BINDING);

  ret = agent_socket_send(agent, serv_addr, send_msg.buf, send_msg.size);

  if (ret == -1) {
    LOGE("Failed to send STUN Binding Request.");
    return ret;
  }

  ret = agent_socket_recv_attempts(agent, NULL, recv_msg.buf, sizeof(recv_msg.buf), AGENT_STUN_RECV_MAXTIMES);
  if (ret <= 0) {
    LOGD("Failed to receive STUN Binding Response.");
    return ret;
  }

  recv_msg.size = ret;
  stun_parse_msg_buf(&recv_msg);
  memcpy(&bind_addr, &recv_msg.mapped_addr, sizeof(Address));
  IceCandidate* ice_candidate = agent->local_candidates + agent->local_candidates_count;
  ice_candidate_create(ice_candidate, agent->local_candidates_count++, ICE_CANDIDATE_TYPE_SRFLX, &bind_addr);
  return ret;
}

static int agent_create_turn_addr(Agent* agent, Address* serv_addr, const char* username, const char* credential) {
  int i;
  if ((serv_addr->family != AF_INET) || agent->turn.active || (agent->local_candidates_count + 2 > AGENT_MAX_CANDIDATES)) {
    return -1;
  }
  uint32_t start = ports_get_epoch_time();
  if (turn_allocate(&agent->turn, &agent->udp_sockets[0], serv_addr, username, credential, 400) != 0) {
    LOGW("TURN allocation failed after %d ms", (int)(ports_get_epoch_time() - start));
    return -1;
  }
  /* the Allocate answer has the mapped address too: the srflx candidate, when no STUN server gave it */
  for (i = 0; i < agent->local_candidates_count; i++) {
    if (agent->local_candidates[i].type == ICE_CANDIDATE_TYPE_SRFLX) {
      break;
    }
  }
  if ((i == agent->local_candidates_count) && (agent->turn.mapped.family == AF_INET)) {
    IceCandidate* srflx = agent->local_candidates + agent->local_candidates_count;
    ice_candidate_create(srflx, agent->local_candidates_count++, ICE_CANDIDATE_TYPE_SRFLX, &agent->turn.mapped);
  }
  IceCandidate* relay = agent->local_candidates + agent->local_candidates_count;
  ice_candidate_create(relay, agent->local_candidates_count++, ICE_CANDIDATE_TYPE_RELAY, &agent->turn.relayed);
  relay->raddr = agent->turn.mapped;
  LOGW("TURN relay allocated in %d ms, lifetime %d s", (int)(ports_get_epoch_time() - start), (int)agent->turn.lifetime);
  return 0;
}

void agent_gather_candidate(Agent* agent, const char* urls, const char* username, const char* credential) {
  char* pos;
  int port;
  char hostname[64];
  char addr_string[ADDRSTRLEN];
  int i;
  int addr_type[1] = {AF_INET};  // ipv6 no need stun
  Address resolved_addr;
  memset(hostname, 0, sizeof(hostname));

  if (urls == NULL) {
    agent_create_host_addr(agent);
    return;
  }

  if ((pos = strstr(urls + 5, ":")) == NULL) {
    LOGE("Invalid URL");
    return;
  }

  port = atoi(pos + 1);
  if (port <= 0) {
    LOGE("Cannot parse port");
    return;
  }

  snprintf(hostname, pos - urls - 5 + 1, "%s", urls + 5);

  for (i = 0; i < sizeof(addr_type) / sizeof(addr_type[0]); i++) {
    if (ports_resolve_addr(hostname, &resolved_addr) == 0) {
      addr_set_port(&resolved_addr, port);
      addr_to_string(&resolved_addr, addr_string, sizeof(addr_string));
      LOGI("Resolved stun/turn server %s:%d", addr_string, port);

      if (strncmp(urls, "stun:", 5) == 0) {
        int k;
        for (k = 0; k < agent->local_candidates_count; k++) {
          if (agent->local_candidates[k].type == ICE_CANDIDATE_TYPE_SRFLX) {
            break;
          }
        }
        if (k < agent->local_candidates_count) {
          LOGD("srflx from the TURN server, STUN skipped");
          continue;
        }
        LOGD("Create stun addr");
        agent_create_stun_addr(agent, &resolved_addr);
      } else if (strncmp(urls, "turn:", 5) == 0) {
        LOGD("Create turn addr");
        agent_create_turn_addr(agent, &resolved_addr, username, credential);
      }
    }
  }
}

void agent_create_ice_credential(Agent* agent) {
  memset(agent->local_ufrag, 0, sizeof(agent->local_ufrag));
  memset(agent->local_upwd, 0, sizeof(agent->local_upwd));

  utils_random_string(agent->local_ufrag, 4);
  utils_random_string(agent->local_upwd, 24);
}

void agent_get_local_description(Agent* agent, char* description, int length) {
  for (int i = 0; i < agent->local_candidates_count; i++) {
    ice_candidate_to_description(&agent->local_candidates[i], description + strlen(description), length - strlen(description));
  }

  // remove last \n
  description[strlen(description)] = '\0';
  LOGD("local description:\n%s", description);
  {
    static const char tc[] = "hspr";
    char list[64] = "";
    for (int i = 0; (i < agent->local_candidates_count) && (strlen(list) < sizeof(list) - 4); i++) {
      char item[4] = {tc[agent->local_candidates[i].type & 3], (agent->local_candidates[i].addr.family == AF_INET6) ? '6' : '4', ' ', 0};
      strcat(list, item);
    }
    LOGW("ICE local candidates (h host, s srflx, r relay; 4/6 IP version): %s", list);
  }
}

int agent_send(Agent* agent, const uint8_t* buf, int len) {
  return agent_socket_send_from(agent, agent->nominated_pair->local, &agent->nominated_pair->remote->addr, buf, len);
}

static void agent_create_binding_response(Agent* agent, StunMessage* msg, Address* addr) {
  int size = 0;
  char username[584];
  char mapped_address[32];
  uint8_t mask[16];
  StunHeader* header;
  stun_msg_create(msg, STUN_CLASS_RESPONSE | STUN_METHOD_BINDING);
  header = (StunHeader*)msg->buf;
  memcpy(header->transaction_id, agent->transaction_id, sizeof(header->transaction_id));
  snprintf(username, sizeof(username), "%s:%s", agent->local_ufrag, agent->remote_ufrag);
  *((uint32_t*)mask) = htonl(MAGIC_COOKIE);
  memcpy(mask + 4, agent->transaction_id, sizeof(agent->transaction_id));
  size = stun_set_mapped_address(mapped_address, mask, addr);
  stun_msg_write_attr(msg, STUN_ATTR_TYPE_XOR_MAPPED_ADDRESS, size, mapped_address);
  stun_msg_write_attr(msg, STUN_ATTR_TYPE_USERNAME, strlen(username), username);
  stun_msg_finish(msg, STUN_CREDENTIAL_SHORT_TERM, agent->local_upwd, strlen(agent->local_upwd));
}

static void agent_random_tid(uint8_t* tid) {
  for (int i = 0; i < 12; i += 4) {
    uint32_t r = esp_random();
    memcpy(tid + i, &r, 4);
  }
}

static void agent_create_binding_request(Agent* agent, StunMessage* msg, IceCandidatePair* pair) {
  uint64_t tie_breaker = 0;  // always be controlled
  uint32_t priority = pair->local->priority;
  // send binding request
  stun_msg_create(msg, STUN_CLASS_REQUEST | STUN_METHOD_BINDING);
  agent_random_tid(((StunHeader*)msg->buf)->transaction_id);
  char username[584];
  memset(username, 0, sizeof(username));
  snprintf(username, sizeof(username), "%s:%s", agent->remote_ufrag, agent->local_ufrag);
  stun_msg_write_attr(msg, STUN_ATTR_TYPE_USERNAME, strlen(username), username);
  stun_msg_write_attr(msg, STUN_ATTR_TYPE_PRIORITY, 4, (char*)&priority);
  if (agent->mode == AGENT_MODE_CONTROLLING) {
    stun_msg_write_attr(msg, STUN_ATTR_TYPE_USE_CANDIDATE, 0, NULL);
    stun_msg_write_attr(msg, STUN_ATTR_TYPE_ICE_CONTROLLING, 8, (char*)&tie_breaker);
  } else {
    stun_msg_write_attr(msg, STUN_ATTR_TYPE_ICE_CONTROLLED, 8, (char*)&tie_breaker);
  }
  stun_msg_finish(msg, STUN_CREDENTIAL_SHORT_TERM, agent->remote_upwd, strlen(agent->remote_upwd));
}

/* keepalive on the selected pair */
int agent_send_binding_request(Agent* agent) {
  StunMessage msg;
  StunHeader* header;
  int ret;

  if (agent->nominated_pair == NULL) {
    return -1;
  }

  memset(&msg, 0, sizeof(msg));
  agent_create_binding_request(agent, &msg, agent->nominated_pair);
  agent->binding_request_sent_time = ports_get_epoch_time();
  header = (StunHeader*)msg.buf;
  memcpy(agent->binding_request_transaction_id, header->transaction_id,
         sizeof(agent->binding_request_transaction_id));
  agent->binding_request_pending = 1;
  ret = agent_socket_send_from(agent, agent->nominated_pair->local, &agent->nominated_pair->remote->addr, msg.buf, msg.size);
  return ret;
}

/* connectivity check of one pair */
static int agent_send_check(Agent* agent, IceCandidatePair* pair) {
  StunMessage msg;
  memset(&msg, 0, sizeof(msg));
  agent_create_binding_request(agent, &msg, pair);
  memcpy(pair->tid, ((StunHeader*)msg.buf)->transaction_id, sizeof(pair->tid));
  pair->last_sent = ports_get_epoch_time();
  pair->sent++;
  if (pair->state == ICE_CANDIDATE_STATE_FROZEN) {
    pair->state = ICE_CANDIDATE_STATE_INPROGRESS;
  }
  return agent_socket_send_from(agent, pair->local, &pair->remote->addr, msg.buf, msg.size);
}

static int agent_local_usable(IceCandidate* local, IceCandidate* remote) {
  return ((local->type == ICE_CANDIDATE_TYPE_HOST) || ((local->type == ICE_CANDIDATE_TYPE_RELAY) && turn_peer_allowed(&remote->addr))) &&
         (local->addr.family == remote->addr.family);
}

static IceCandidatePair* agent_new_pair(Agent* agent, IceCandidate* local, IceCandidate* remote) {
  if (agent->candidate_pairs_num >= AGENT_MAX_CANDIDATE_PAIRS) {
    return NULL;
  }
  IceCandidatePair* pair = &agent->candidate_pairs[agent->candidate_pairs_num++];
  memset(pair, 0, sizeof(*pair));
  pair->local = local;
  pair->remote = remote;
  pair->priority = local->priority + remote->priority;
  pair->state = ICE_CANDIDATE_STATE_FROZEN;
  if (local->type == ICE_CANDIDATE_TYPE_RELAY) {
    turn_add_permission(&agent->turn, &agent->udp_sockets[0], &remote->addr);
  }
  return pair;
}

/* pairs of a remote candidate with the local host and relay candidates */
static IceCandidatePair* agent_add_pair(Agent* agent, IceCandidate* remote) {
  IceCandidatePair* first = NULL;
  for (int i = 0; i < agent->local_candidates_count; i++) {
    if (agent_local_usable(&agent->local_candidates[i], remote)) {
      IceCandidatePair* pair = agent_new_pair(agent, &agent->local_candidates[i], remote);
      if (first == NULL) {
        first = pair;
      }
    }
  }
  return first;
}

static IceCandidate* agent_local_of_type(Agent* agent, IceCandidateType type, int family) {
  for (int i = 0; i < agent->local_candidates_count; i++) {
    if ((agent->local_candidates[i].type == type) && (agent->local_candidates[i].addr.family == family)) {
      return &agent->local_candidates[i];
    }
  }
  return NULL;
}

/* a check of the remote peer arrived from addr: check this path at once (triggered check). Unknown address: peer reflexive candidate */
static void agent_triggered_check(Agent* agent, Address* addr) {
  int i;
  if (agent->selected_pair != NULL) {
    return;
  }
  /* the path of the check: through the relay or directly to the host socket */
  IceCandidate* local = agent_local_of_type(agent, agent->recv_via_relay ? ICE_CANDIDATE_TYPE_RELAY : ICE_CANDIDATE_TYPE_HOST, addr->family);
  if (local == NULL) {
    return;
  }
  for (i = 0; i < agent->candidate_pairs_num; i++) {
    IceCandidatePair* pair = &agent->candidate_pairs[i];
    if ((pair->local == local) && addr_equal(&pair->remote->addr, addr)) {
      if ((pair->state != ICE_CANDIDATE_STATE_SUCCEEDED) && ((ports_get_epoch_time() - pair->last_sent) > 50)) {
        pair->state = ICE_CANDIDATE_STATE_INPROGRESS;
        agent_send_check(agent, pair);
      }
      return;
    }
  }
  IceCandidate* remote = NULL;
  for (i = 0; i < agent->remote_candidates_count; i++) {
    if (addr_equal(&agent->remote_candidates[i].addr, addr)) {
      remote = &agent->remote_candidates[i];
      break;
    }
  }
  if (remote == NULL) {
    if (agent->remote_candidates_count >= AGENT_MAX_CANDIDATES) {
      return;
    }
    remote = &agent->remote_candidates[agent->remote_candidates_count];
    ice_candidate_create(remote, 100 + agent->remote_candidates_count, ICE_CANDIDATE_TYPE_PRFLX, addr);
    agent->remote_candidates_count++;
  }
  IceCandidatePair* pair = agent_new_pair(agent, local, remote);
  if (pair != NULL) {
    LOGI("triggered check, new pair %d%s", agent->candidate_pairs_num - 1, agent->recv_via_relay ? " (relay)" : "");
    agent_send_check(agent, pair);
  }
}

void agent_process_stun_request(Agent* agent, StunMessage* stun_msg, Address* addr) {
  StunMessage msg;
  StunHeader* header;
  switch (stun_msg->stunmethod) {
    case STUN_METHOD_BINDING:
      if (stun_msg_is_valid(stun_msg->buf, stun_msg->size, agent->local_upwd) == 0) {
        header = (StunHeader*)stun_msg->buf;
        memcpy(agent->transaction_id, header->transaction_id, sizeof(header->transaction_id));
        agent_create_binding_response(agent, &msg, addr);
        if (agent->recv_via_relay) {
          turn_send(&agent->turn, &agent->udp_sockets[0], addr, msg.buf, msg.size);
        } else {
          agent_socket_send(agent, addr, msg.buf, msg.size);
        }
        agent->requests_in++;
        agent_triggered_check(agent, addr);
      } else if (agent->bad_checks++ < 3) {
        /* USERNAME is "local ufrag:remote ufrag" (public in the SDP), the password is not logged */
        size_t ulen = strlen(agent->local_ufrag);
        LOGW("ICE: check of the peer rejected (%d bytes, %s): USERNAME %s our ufrag", (int)stun_msg->size, (addr->family == AF_INET6) ? "IPv6" : "IPv4",
             ((strncmp(stun_msg->username, agent->local_ufrag, ulen) == 0) && (stun_msg->username[ulen] == ':')) ? "starts with" : "does NOT start with");
      }
      break;
    default:
      break;
  }
}

void agent_process_stun_response(Agent* agent, StunMessage* stun_msg) {
  switch (stun_msg->stunmethod) {
    case STUN_METHOD_BINDING:
      if (stun_msg_is_valid(stun_msg->buf, stun_msg->size, agent->remote_upwd) != 0) {
        break;
      }
      if (agent->binding_request_pending &&
          memcmp(((StunHeader*)stun_msg->buf)->transaction_id,
                 agent->binding_request_transaction_id,
                 sizeof(agent->binding_request_transaction_id)) == 0) {
        agent->binding_request_pending = 0;
        break;
      }
      if (agent->selected_pair == NULL) {
        for (int i = 0; i < agent->candidate_pairs_num; i++) {
          IceCandidatePair* pair = &agent->candidate_pairs[i];
          if ((pair->sent > 0) && (memcmp(((StunHeader*)stun_msg->buf)->transaction_id, pair->tid, sizeof(pair->tid)) == 0)) {
            static const char* type_names[] = {"host", "srflx", "prflx", "relay"};
            agent->responses_in++;
            pair->state = ICE_CANDIDATE_STATE_SUCCEEDED;
            agent->nominated_pair = pair;
            agent->selected_pair = pair;
            int pairs6 = 0;
            for (int k = 0; k < agent->candidate_pairs_num; k++) {
              pairs6 += (agent->candidate_pairs[k].remote->addr.family == AF_INET6) ? 1 : 0;
            }
            LOGW("ICE connected: pair %d of %d (IPv6 %d), local %s, remote %s %s, after %d ms, %d checks", i, agent->candidate_pairs_num, pairs6,
                 type_names[pair->local->type & 3], type_names[pair->remote->type & 3], (pair->remote->addr.family == AF_INET6) ? "IPv6" : "IPv4",
                 (int)(ports_get_epoch_time() - agent->check_start), pair->sent);
            break;
          }
        }
      }
      break;
    default:
      break;
  }
}

int agent_recv(Agent* agent, uint8_t* buf, int len) {
  int ret = -1;
  StunMessage stun_msg;
  Address addr;
  turn_maintain(&agent->turn, &agent->udp_sockets[0]);
  if ((ret = agent_socket_recv(agent, &addr, buf, len)) > 0 && stun_probe(buf, ret) == 0) {
    if (ret > (int)sizeof(stun_msg.buf)) {
      return 0;
    }
    memcpy(stun_msg.buf, buf, ret);
    stun_msg.size = ret;
    stun_parse_msg_buf(&stun_msg);
    switch (stun_msg.stunclass) {
      case STUN_CLASS_REQUEST:
        agent_process_stun_request(agent, &stun_msg, &addr);
        break;
      case STUN_CLASS_RESPONSE:
        agent_process_stun_response(agent, &stun_msg);
        break;
      case STUN_CLASS_ERROR:
        break;
      default:
        break;
    }
    ret = 0;
  }
  return ret;
}

void agent_set_remote_description(Agent* agent, char* description) {
  /*
  a=ice-ufrag:Iexb
  a=ice-pwd:IexbSoY7JulyMbjKwISsG9
  a=candidate:1 1 UDP 1 36.231.28.50 38143 typ srflx
  */
  int i;

  LOGD("Set remote description:\n%s", description);

  char* line_start = description;
  char* line_end = NULL;

  while ((line_end = strstr(line_start, "\r\n")) != NULL) {
    if (strncmp(line_start, "a=ice-ufrag:", strlen("a=ice-ufrag:")) == 0) {
      size_t n = line_end - line_start - strlen("a=ice-ufrag:");
      if (n < sizeof(agent->remote_ufrag)) {
        memcpy(agent->remote_ufrag, line_start + strlen("a=ice-ufrag:"), n);
        agent->remote_ufrag[n] = '\0';
      }

    } else if (strncmp(line_start, "a=ice-pwd:", strlen("a=ice-pwd:")) == 0) {
      size_t n = line_end - line_start - strlen("a=ice-pwd:");
      if (n < sizeof(agent->remote_upwd)) {
        memcpy(agent->remote_upwd, line_start + strlen("a=ice-pwd:"), n);
        agent->remote_upwd[n] = '\0';
      }

    } else if ((strncmp(line_start, "a=candidate:", strlen("a=candidate:")) == 0) && (agent->remote_candidates_count < AGENT_MAX_CANDIDATES)) {
      if (ice_candidate_from_description(&agent->remote_candidates[agent->remote_candidates_count], line_start, line_end) == 0) {
        for (i = 0; i < agent->remote_candidates_count; i++) {
          if (strcmp(agent->remote_candidates[i].foundation, agent->remote_candidates[agent->remote_candidates_count].foundation) == 0) {
            break;
          }
        }
        if (i == agent->remote_candidates_count) {
          agent->remote_candidates_count++;
        }
      }
    }

    line_start = line_end + 2;
  }

  LOGD("remote ufrag: %s", agent->remote_ufrag);
  LOGD("remote upwd: %s", agent->remote_upwd);
}

void agent_update_candidate_pairs(Agent* agent) {
  int i, j;
  char local_addr_string[ADDRSTRLEN];
  char remote_addr_string[ADDRSTRLEN];
  int candidate_pairs_num = agent->candidate_pairs_num;
  // Please set gather candidates before set remote description
  agent->candidate_pairs_num = 0;
  for (i = 0; i < agent->local_candidates_count; i++) {
    /* checks are sent from the host socket or through the relay: a pair with the local srflx candidate repeats the host pair */
    if ((agent->local_candidates[i].type != ICE_CANDIDATE_TYPE_HOST) && (agent->local_candidates[i].type != ICE_CANDIDATE_TYPE_RELAY)) {
      continue;
    }
    for (j = 0; j < agent->remote_candidates_count; j++) {
      if ((agent->local_candidates[i].addr.family == agent->remote_candidates[j].addr.family) && (agent->candidate_pairs_num < AGENT_MAX_CANDIDATE_PAIRS)) {
        if ((agent->local_candidates[i].type == ICE_CANDIDATE_TYPE_RELAY) && !turn_peer_allowed(&agent->remote_candidates[j].addr)) {
          continue;
        }
        if (agent->local_candidates[i].type == ICE_CANDIDATE_TYPE_RELAY) {
          turn_add_permission(&agent->turn, &agent->udp_sockets[0], &agent->remote_candidates[j].addr);
        }
        agent->candidate_pairs[agent->candidate_pairs_num].local = &agent->local_candidates[i];
        agent->candidate_pairs[agent->candidate_pairs_num].remote = &agent->remote_candidates[j];
        agent->candidate_pairs[agent->candidate_pairs_num].priority = agent->local_candidates[i].priority + agent->remote_candidates[j].priority;
        agent->candidate_pairs[agent->candidate_pairs_num].state = ICE_CANDIDATE_STATE_FROZEN;
        agent->candidate_pairs[agent->candidate_pairs_num].sent = 0;
        agent->candidate_pairs[agent->candidate_pairs_num].last_sent = 0;
        agent->candidate_pairs_num++;
      }
    }
  }

  if (candidate_pairs_num != agent->candidate_pairs_num) {
    LOGI("candidate pairs num %d:", agent->candidate_pairs_num);
    for (i = 0; i < agent->candidate_pairs_num; i++) {
      addr_to_string(&agent->candidate_pairs[i].local->addr, local_addr_string, sizeof(local_addr_string));
      addr_to_string(&agent->candidate_pairs[i].remote->addr, remote_addr_string, sizeof(remote_addr_string));
      LOGI("[%d] %s > %s", i, local_addr_string, remote_addr_string);
    }
  }
}

/* trickled remote candidate: added with its pairs, the running checks of the other pairs continue */
int agent_add_remote_candidate(Agent* agent, char* description, char* end) {
  int i;
  IceCandidate* candidate;
  if (agent->remote_candidates_count >= AGENT_MAX_CANDIDATES) {
    LOGW("too many remote candidates");
    return -1;
  }
  candidate = &agent->remote_candidates[agent->remote_candidates_count];
  if (ice_candidate_from_description(candidate, description, end) != 0) {
    return -1;
  }
  for (i = 0; i < agent->remote_candidates_count; i++) {
    if (addr_equal(&agent->remote_candidates[i].addr, &candidate->addr)) {
      return 0;
    }
  }
  agent->remote_candidates_count++;
  agent_add_pair(agent, candidate);
  return 0;
}

/* Parallel checks (RFC 8445 pacing): every AGENT_CHECK_PACE_MS one check, round robin over the pairs; a pair is checked again
   after AGENT_CHECK_RTO_MS. Responses are matched by the transaction id of each pair. A check of the remote peer starts a
   check of its path at once (triggered check), so a working path is found in about a round trip */
void agent_set_turn_fallback(Agent* agent, const char* url, const char* username, const char* credential) {
  agent->turn_fb_state = 0;
  if ((url == NULL) || (strncmp(url, "turn:", 5) != 0) || (username == NULL) || (credential == NULL)) {
    return;
  }
  snprintf(agent->turn_fb_url, sizeof(agent->turn_fb_url), "%s", url);
  snprintf(agent->turn_fb_user, sizeof(agent->turn_fb_user), "%s", username);
  snprintf(agent->turn_fb_pass, sizeof(agent->turn_fb_pass), "%s", credential);
  agent->turn_fb_state = 1;
}

int agent_take_local_trickle(Agent* agent, char* buf, int size) {
  if (agent->local_trickle_ready == 0) {
    return 0;
  }
  snprintf(buf, size, "%s", agent->local_trickle);
  agent->local_trickle_ready = 0;
  return 1;
}

/* no pair works and the peer has no relay: the camera requests its own relay. Prusa gives the camera and the app the same TURN
   credentials, an allocation of the app can use the quota: requested only when the app has none */
static void agent_turn_fallback(Agent* agent, uint32_t now) {
  int i, relays = 0;
  agent->turn_fb_state = 2;
  for (i = 0; i < agent->remote_candidates_count; i++) {
    relays += (agent->remote_candidates[i].type == ICE_CANDIDATE_TYPE_RELAY) ? 1 : 0;
  }
  if (relays > 0) {
    LOGW("ICE: the peer has a relay, own relay not needed");
    return;
  }

  /* "turn:host:port" */
  char hostname[64];
  const char* url = agent->turn_fb_url;
  const char* colon = strchr(url + 5, ':');
  if ((colon == NULL) || ((size_t)(colon - url - 5) >= sizeof(hostname))) {
    LOGW("ICE: own relay: invalid URL");
    return;
  }
  memset(hostname, 0, sizeof(hostname));
  memcpy(hostname, url + 5, colon - url - 5);
  int port = atoi(colon + 1);
  Address server;
  memset(&server, 0, sizeof(server));
  if ((port <= 0) || (ports_resolve_addr(hostname, &server) != 0)) {
    LOGW("ICE: own relay: server not resolved");
    return;
  }
  addr_set_port(&server, port);

  LOGW("ICE: no connection and no relay of the peer after %d ms: own relay requested", (int)(now - agent->check_start));
  if (agent_create_turn_addr(agent, &server, agent->turn_fb_user, agent->turn_fb_pass) != 0) {
    return; /* logged: TURN error (486 = allocation quota reached) */
  }
  IceCandidate* relay = agent_local_of_type(agent, ICE_CANDIDATE_TYPE_RELAY, AF_INET);
  if (relay == NULL) {
    return;
  }
  int pairs = 0;
  int count = agent->remote_candidates_count;
  for (i = 0; i < count; i++) {
    if (agent_local_usable(relay, &agent->remote_candidates[i]) && (agent_new_pair(agent, relay, &agent->remote_candidates[i]) != NULL)) {
      pairs++;
    }
  }
  /* for the signaling: "candidate:..." without "a=" and CRLF */
  char line[sizeof(agent->local_trickle) + 4];
  ice_candidate_to_description(relay, line, sizeof(line));
  char* start = (strncmp(line, "a=", 2) == 0) ? line + 2 : line;
  char* crlf = strstr(start, "\r\n");
  if (crlf != NULL) {
    *crlf = '\0';
  }
  snprintf(agent->local_trickle, sizeof(agent->local_trickle), "%s", start);
  agent->local_trickle_ready = 1;
  LOGW("ICE: own relay ready, %d new pairs, candidate for the viewer", pairs);
}

int agent_connectivity_check(Agent* agent) {
  uint8_t buf[CONFIG_MTU];
  Address addr;
  StunMessage stun_msg;
  uint32_t now = ports_get_epoch_time();
  int i, ret;

  if (agent->selected_pair != NULL) {
    return 0;
  }
  if (agent->check_start == 0) {
    agent->check_start = now;
    agent->check_report = now;
  }
  if ((agent->turn_fb_state == 1) && ((now - agent->check_start) >= AGENT_TURN_FALLBACK_MS)) {
    agent_turn_fallback(agent, now);
  }

  turn_maintain(&agent->turn, &agent->udp_sockets[0]);

  if ((agent->candidate_pairs_num > 0) && ((now - agent->check_last) >= AGENT_CHECK_PACE_MS)) {
    /* a pair never checked first, else the next pair due for a retransmission */
    IceCandidatePair* next = NULL;
    for (i = 0; (i < agent->candidate_pairs_num) && (next == NULL); i++) {
      IceCandidatePair* pair = &agent->candidate_pairs[i];
      if ((pair->state == ICE_CANDIDATE_STATE_FROZEN) && (pair->sent == 0)) {
        next = pair;
      }
    }
    for (i = 0; (i < agent->candidate_pairs_num) && (next == NULL); i++) {
      agent->check_index = (agent->check_index + 1) % agent->candidate_pairs_num;
      IceCandidatePair* pair = &agent->candidate_pairs[agent->check_index];
      if ((pair->state == ICE_CANDIDATE_STATE_INPROGRESS) && ((now - pair->last_sent) >= AGENT_CHECK_RTO_MS)) {
        if (pair->sent >= AGENT_CHECK_MAX_SENT) {
          pair->state = ICE_CANDIDATE_STATE_FAILED;
        } else {
          next = pair;
        }
      }
    }
    if (next != NULL) {
      agent_send_check(agent, next);
      agent->check_last = now;
    }
  }

  /* all received packets */
  for (i = 0; i < 8; i++) {
    if ((ret = agent_socket_recv(agent, &addr, buf, sizeof(buf))) <= 0) {
      break;
    }
    if ((stun_probe(buf, ret) != 0) || (ret > (int)sizeof(stun_msg.buf))) {
      if (agent->dropped_in++ < 3) {
        LOGW("ICE: received packet dropped: %d bytes, first byte 0x%02x, %s", ret, buf[0], (addr.family == AF_INET6) ? "IPv6" : "IPv4");
      }
      continue;
    }
    memcpy(stun_msg.buf, buf, ret);
    stun_msg.size = ret;
    stun_parse_msg_buf(&stun_msg);
    if (stun_msg.stunclass == STUN_CLASS_REQUEST) {
      agent_process_stun_request(agent, &stun_msg, &addr);
    } else if (stun_msg.stunclass == STUN_CLASS_RESPONSE) {
      agent_process_stun_response(agent, &stun_msg);
    }
    if (agent->selected_pair != NULL) {
      return 0;
    }
  }

  if ((now - agent->check_report) >= 5000) {
    int n[4] = {0, 0, 0, 0};
    for (i = 0; i < agent->remote_candidates_count; i++) {
      n[agent->remote_candidates[i].type & 3]++;
    }
    LOGW("ICE checking %d s: %d pairs, remote host %d srflx %d prflx %d relay %d, checks of the peer received %d (rejected %d), "
         "packets in IPv4 %d IPv6 %d (dropped %d), own relay %s (in %d)",
         (int)((now - agent->check_start) / 1000), agent->candidate_pairs_num, n[0], n[1], n[2], n[3], agent->requests_in, agent->bad_checks,
         agent->packets_in[0], agent->packets_in[1], agent->dropped_in, agent->turn.active ? "yes" : "no", (int)agent->turn.recv_packets);
    /* each pair: local>remote type and IP version, checks sent, state (f failed) */
    {
      static const char tc[] = "hspr";
      char line[128] = "";
      for (i = 0; i < agent->candidate_pairs_num; i++) {
        IceCandidatePair* p = &agent->candidate_pairs[i];
        char item[24];
        snprintf(item, sizeof(item), "%c%c>%c%c:%d%s ", tc[p->local->type & 3], (p->local->addr.family == AF_INET6) ? '6' : '4', tc[p->remote->type & 3],
                 (p->remote->addr.family == AF_INET6) ? '6' : '4', p->sent, (p->state == ICE_CANDIDATE_STATE_FAILED) ? "f" : "");
        if (strlen(line) + strlen(item) >= sizeof(line) - 1) {
          LOGW("ICE pairs: %s", line);
          line[0] = '\0';
        }
        strcat(line, item);
      }
      LOGW("ICE pairs: %ssend errors %d", line, agent->send_errors);
    }
    agent->check_report = now;
  }
  return -1;
}

int agent_select_candidate_pair(Agent* agent) {
  int i;
  for (i = 0; i < agent->candidate_pairs_num; i++) {
    if (agent->candidate_pairs[i].state == ICE_CANDIDATE_STATE_FROZEN) {
      // nominate this pair
      agent->nominated_pair = &agent->candidate_pairs[i];
      agent->candidate_pairs[i].conncheck = 0;
      agent->candidate_pairs[i].state = ICE_CANDIDATE_STATE_INPROGRESS;
      return 0;
    } else if (agent->candidate_pairs[i].state == ICE_CANDIDATE_STATE_INPROGRESS) {
      agent->candidate_pairs[i].conncheck++;
      if (agent->candidate_pairs[i].conncheck < AGENT_CONNCHECK_MAX) {
        return 0;
      }
      agent->candidate_pairs[i].state = ICE_CANDIDATE_STATE_FAILED;
    } else if (agent->candidate_pairs[i].state == ICE_CANDIDATE_STATE_FAILED) {
    } else if (agent->candidate_pairs[i].state == ICE_CANDIDATE_STATE_SUCCEEDED) {
      // agent->selected_pair = &agent->candidate_pairs[i];
      return 0;
    }
  }
  // all candidate pairs are failed
  return -1;
}
