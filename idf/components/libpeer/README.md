# libpeer (vendored for the WebRTC LAN test)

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
