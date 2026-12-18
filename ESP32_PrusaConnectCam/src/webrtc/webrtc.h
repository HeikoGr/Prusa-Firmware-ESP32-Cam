/**
   @file webrtc.h

   @brief Live video for Prusa Connect / Prusa app: camera (YUV422) -> H.264 (software encoder esp_h264) -> WebRTC (libpeer).
          The signaling (request, offer, answer, candidates) runs over Socket.IO (socketio_comm.cpp). One viewer at a time,
          a new request replaces the session. Only with WEBRTC_ENABLE (ESP-IDF build, idf/), otherwise empty.

   @bug: no know bug
*/

#pragma once

#include <stddef.h>
#include <stdint.h>
#include "../../mcu_cfg.h"

/**
 * @brief state of the live video for the web page and the log
 */
struct WebRtcStatus_t {
  const char *State;        ///< state of the peer connection, e.g. "connected"
  bool Live;                ///< the camera runs in the mode of the live video
  uint32_t Sessions;        ///< count of the sessions since the start
  uint32_t ConnectedSec;    ///< duration of the current connection [s]
  float Fps;                ///< frame rate of the video over the last second
  float Kbps;               ///< bit rate of the video over the last second [kbit/s]
  float EncodeMs;           ///< average encoding time of one frame in the current session [ms]
  uint32_t Frames;          ///< frames of the current session
  uint32_t SendErrors;      ///< frames not sent in the current session
};

bool WebRtc_Offer(const char *const *, int, const char *, const char *, const char *, char *, size_t);
bool WebRtc_Answer(const char *);
bool WebRtc_Candidate(const char *);
void WebRtc_Hangup();
void WebRtc_GetStatus(WebRtcStatus_t *);
bool WebRtc_TakeLocalCandidate(char *, size_t);  ///< new candidate of the camera (own relay) for a CANDIDATE message
void WebRtc_Ipv6SelfTestStart();         ///< STUN over IPv6 from the candidate address, result in the log and /status
const char *WebRtc_Ipv6SelfTestResult();

/* EOF */
