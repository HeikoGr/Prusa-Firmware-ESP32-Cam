#ifndef AGENT_H_
#define AGENT_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "base64.h"
#include "ice.h"
#include "socket.h"
#include "stun.h"
#include "turn.h"
#include "utils.h"

#ifndef AGENT_MAX_DESCRIPTION
#define AGENT_MAX_DESCRIPTION 40960
#endif

#ifndef AGENT_MAX_CANDIDATES
#define AGENT_MAX_CANDIDATES 16
#endif

#ifndef AGENT_TURN_FALLBACK_MS
#define AGENT_TURN_FALLBACK_MS 2000  /* no connection and no relay of the peer after this time of the checks: own relay */
#endif

#ifndef AGENT_MAX_CANDIDATE_PAIRS
#define AGENT_MAX_CANDIDATE_PAIRS 100
#endif

typedef enum AgentMode {

  AGENT_MODE_CONTROLLED = 0,
  AGENT_MODE_CONTROLLING

} AgentMode;

typedef struct Agent Agent;

struct Agent {
  char remote_ufrag[ICE_UFRAG_LENGTH + 1];
  char remote_upwd[ICE_UPWD_LENGTH + 1];

  char local_ufrag[ICE_UFRAG_LENGTH + 1];
  char local_upwd[ICE_UPWD_LENGTH + 1];

  IceCandidate local_candidates[AGENT_MAX_CANDIDATES];
  IceCandidate remote_candidates[AGENT_MAX_CANDIDATES];

  int local_candidates_count;
  int remote_candidates_count;

  UdpSocket udp_sockets[2];

  Address host_addr;
  int b_host_addr;
  uint32_t binding_request_sent_time;
  uint8_t binding_request_transaction_id[12];
  int binding_request_pending;

  AgentMode mode;

  IceCandidatePair candidate_pairs[AGENT_MAX_CANDIDATE_PAIRS];
  IceCandidatePair* selected_pair;
  IceCandidatePair* nominated_pair;

  int candidate_pairs_num;
  int use_candidate;
  /* parallel connectivity checks */
  int check_index;
  uint32_t check_last;
  uint32_t check_start;
  uint32_t check_report;
  int requests_in;
  int responses_in;
  int send_errors;
  int packets_in[2];  /* all received UDP packets, IPv4 / IPv6 socket */
  int dropped_in;     /* received packets that are no STUN or too long for the STUN buffer */
  int bad_checks;     /* checks of the peer with a wrong USERNAME / MESSAGE-INTEGRITY / FINGERPRINT */
  /* TURN relay of the agent on the IPv4 host socket */
  TurnClient turn;
  /* own TURN relay as a fallback: requested during the checks when the peer has no relay candidate (see agent_set_turn_fallback) */
  char turn_fb_url[96];
  char turn_fb_user[128];
  char turn_fb_pass[128];
  int turn_fb_state;           /* 0 = off, 1 = armed, 2 = done */
  char local_trickle[192];     /* new local candidate for the signaling ("candidate:..."), without "a=" and CRLF */
  volatile int local_trickle_ready;
  int recv_via_relay;  /* the last received packet came through the relay */
  uint32_t transaction_id[3];
};

void agent_gather_candidate(Agent* agent, const char* urls, const char* username, const char* credential);

/* own TURN relay as a fallback ("turn:host:port"): not at the offer, but during the checks when after AGENT_TURN_FALLBACK_MS
   no pair works and the peer has no relay candidate. The relay candidate is then given by agent_take_local_trickle() */
void agent_set_turn_fallback(Agent* agent, const char* url, const char* username, const char* credential);

/* new local candidate for the signaling (trickle): 1 = copied to buf */
int agent_take_local_trickle(Agent* agent, char* buf, int size);

void agent_create_ice_credential(Agent* agent);

void agent_get_local_description(Agent* agent, char* description, int length);

int agent_send(Agent* agent, const uint8_t* buf, int len);

int agent_recv(Agent* agent, uint8_t* buf, int len);

void agent_set_remote_description(Agent* agent, char* description);

int agent_select_candidate_pair(Agent* agent);

int agent_connectivity_check(Agent* agent);

int agent_send_binding_request(Agent* agent);

void agent_clear_candidates(Agent* agent);

int agent_create(Agent* agent);

void agent_destroy(Agent* agent);

void agent_update_candidate_pairs(Agent* agent);

int agent_add_remote_candidate(Agent* agent, char* description, char* end);

#endif  // AGENT_H_
