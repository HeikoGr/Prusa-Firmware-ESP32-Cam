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
