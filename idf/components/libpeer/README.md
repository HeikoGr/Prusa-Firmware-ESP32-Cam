# libpeer (vendored for the live video of the camera firmware)

Source: https://github.com/sepfy/libpeer, commit 5b849de (2026-08-23), MIT license (LICENSE).
Only `src/` is taken. Changes:

- `peer_signaling.c` removed (MQTT/HTTP signaling, needs coreMQTT/coreHTTP/cJSON). The test does the signaling over its own web server.
- No usrsctp (no data channel), `CONFIG_USE_USRSCTP=0`.
- `sdp.c`: `packetization-mode=1` in the H.264 fmtp line (the RTP encoder sends FU-A packets, which mode 0 does not allow).
- `rtp.c`: the H.264 RTP timestamp comes from the clock (90 kHz) instead of a fixed 30 fps increment.
- `LOG_REDIRECT=1`: the log goes to `peer_log()` of the application (ESP log).
- `dtls_srtp.c`: `mbedtls_entropy_init/free` only before mbedtls 4 (ESP-IDF 6 has mbedtls 4.1, the random numbers come from PSA there).
- Built with `CONFIG_DTLS_USE_ECDSA=1` (P-256 instead of RSA-1024: the key is created for each session, ECDSA takes a fraction of the time on the ESP32).
- `rtp.c`: the static 100 KB receive buffer `nalu_buf` with `EXT_RAM_BSS_ATTR` in the PSRAM (it took 100 KB of the internal RAM, the tasks could not be created).
- `agent.c`/`peer_connection.c` (for the Prusa test, trickle ICE): `peer_connection_add_ice_candidate()` checks the size of the
  candidate list (before: write past `remote_candidates[10]`), skips a repeated address and adds the pairs of the new candidate at
  once (before: only after all running pairs had failed). The SDP candidates are limited to `AGENT_MAX_CANDIDATES` as well.
- `agent.c`: pairs only with the local host candidate. The checks are always sent from the host socket, the pairs with the local
  srflx candidate repeated the host pairs and doubled the time of a failed check (about 2.5 s per pair).
- `agent.c`: parallel connectivity checks (RFC 8445 pacing): one check every 20 ms, round robin over all pairs, a pair again
  after 250 ms, at most 160 checks per pair. Each pair has its own random transaction id (before: one constant id).
- `agent.c`: triggered checks: a check of the peer starts a check of its path at once; an unknown address becomes a peer
  reflexive candidate (`ice.c`: type preference 110).
- `address.c`: `addr_equal()` compares family, port and address (it was a stub that returned 1).
- `socket.c`: `udp_socket_sendto()` waits 1 ms and sends again on ENOMEM/ENOBUFS/EAGAIN (full WiFi TX queue), up to 20 times.
- `turn.c`/`turn.h` (new): TURN client over UDP (RFC 8656): Allocate with long-term credentials, permissions, Send and Data
  indications, refresh, release. The agent adds the relay candidate and its pairs. Host tested against a TURN server
  (aioice). `agent_set_turn_fallback()`: the relay only when no pair works after 2 s and the peer has no relay; the new
  candidate for the signaling with `peer_connection_take_local_candidate()`.
- IPv6 (`CONFIG_IPV6=1`): IPv6 host candidate from the first global address (`ports.c`); a missing IPv6 socket is not fatal.
- Security: `stun.c` checks the header and attribute lengths against the received packet and the size of each field
  (before: a crafted UDP packet overflowed the stack before the integrity check); `stun_msg_is_valid()` checks the packet
  size; `ice.c` `sscanf` with field widths; `peer_connection.c` cuts SDP lines longer than 255 bytes; `agent.c` copies
  `ice-ufrag`/`ice-pwd` only when they fit; bounds checks before each copy into the 256-byte STUN buffer.
- Diagnostics (log level warning, `LOGW`): local candidates of the offer, every 5 s the state of the checks (pairs,
  remote candidate types, checks of the peer, all received packets per IP version, dropped and rejected packets), each
  pair with its checks, send errors, and the selected pair on success.
