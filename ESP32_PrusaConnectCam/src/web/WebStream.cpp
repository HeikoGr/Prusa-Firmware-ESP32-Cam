/**
   @file stream.cpp

   @brief stream library.

   Inspiration is from git repository https://gist.github.com/me-no-dev/d34fba51a8f059ac559bf62002e61aa3

   @author Miroslav Pivovarsky
   Contact: miroslav.pivovarsky@gmail.com

   @bug: no know bug
*/
#include "WebStream.h"

#define PART_BOUNDARY "123456789000000000000987654321"                                          ///< Must be unique for each stream
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;   ///< content type for stream
static const char *STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";                             ///< boundary for stream
static const char *STREAM_PART = "Content-Type: %s\r\nContent-Length: %u\r\n\r\n";              ///< part for stream
static const char *JPG_CONTENT_TYPE = "image/jpeg";                                           ///< content type for jpg

/* running streams, for the end of one stream by /stream_stop. The web server calls the handlers and the responses in its one
   task (async_tcp), therefore without a lock */
static AsyncJpegStreamResponse *StreamResponses[STREAM_MAX_CLIENTS] = { NULL };

/**
 * @brief End the stream with the id from the web page. The browser (Safari) does not always close the connection of the stream
 *
 * @param uint32_t - id of the stream, 0 = all streams
 * @return uint8_t - count of the ended streams
 */
uint8_t WebStream_RequestStop(uint32_t i_id) {
  uint8_t ret = 0;
  for (uint8_t i = 0; i < STREAM_MAX_CLIENTS; i++) {
    if ((NULL != StreamResponses[i]) && ((0 == i_id) || (StreamResponses[i]->GetClientId() == i_id))) {
      StreamResponses[i]->RequestStop();
      ret++;
    }
  }
  return ret;
}

/**
 * @brief Construct a new Async Buffer Response:: Async Buffer Response object
 * 
 * @param buf 
 * @param len 
 * @param contentType 
 */
AsyncBufferResponse::AsyncBufferResponse(uint8_t *buf, size_t len, const char *contentType) {
  _buf = buf;
  _len = len;
  _callback = nullptr;
  _code = 200;
  _contentLength = _len;
  _contentType = contentType;
  _index = 0;
}

/**
 * @brief Destroy the Async Buffer Response:: Async Buffer Response object
 * 
 */
AsyncBufferResponse::~AsyncBufferResponse() {
  if (_buf != nullptr) {
    free(_buf);
  }
}

/**
 * @brief Check if source is valid
 * 
 * @return bool
 */
bool AsyncBufferResponse::_sourceValid() const {
  return _buf != nullptr;
}

/**
 * @brief Fill buffer
 * 
 * @param buf 
 * @param maxLen 
 * @return size_t 
 */
size_t AsyncBufferResponse::_fillBuffer(uint8_t *buf, size_t maxLen) {
  size_t ret = _content(buf, maxLen, _index);
  if (ret != RESPONSE_TRY_AGAIN) {
    _index += ret;
  }
  return ret;
}

/**
 * @brief Content
 * 
 * @param buffer 
 * @param maxLen 
 * @param index 
 * @return size_t 
 */
size_t AsyncBufferResponse::_content(uint8_t *buffer, size_t maxLen, size_t index) {
  memcpy(buffer, _buf + index, maxLen);
  if ((index + maxLen) == _len) {
    free(_buf);
    _buf = nullptr;
  }
  return maxLen;
}

/**
 * @brief Construct a new Async Frame Response:: Async Frame Response object
 * 
 * @param frame 
 * @param contentType 
 */
AsyncFrameResponse::AsyncFrameResponse(camera_fb_t *frame, const char *contentType) {
  _callback = nullptr;
  _code = 200;
  _contentLength = frame->len;
  _contentType = contentType;
  _index = 0;
  fb = frame;
}

/**
 * @brief Destroy the Async Frame Response:: Async Frame Response object
 * 
 */
AsyncFrameResponse::~AsyncFrameResponse() {
  if (fb != nullptr) {
    esp_camera_fb_return(fb);
  }
}

/**
 * @brief Check if source is valid
 * 
 * @return bool
 */
bool AsyncFrameResponse::_sourceValid() const {
  return fb != nullptr;
}

/**
 * @brief Fill buffer
 * 
 * @param buf 
 * @param maxLen 
 * @return size_t 
 */
size_t AsyncFrameResponse::_fillBuffer(uint8_t *buf, size_t maxLen) {
  size_t ret = _content(buf, maxLen, _index);
  if (ret != RESPONSE_TRY_AGAIN) {
    _index += ret;
  }
  return ret;
}

/**
 * @brief Content
 * 
 * @param buffer 
 * @param maxLen 
 * @param index 
 * @return size_t 
 */
size_t AsyncFrameResponse::_content(uint8_t *buffer, size_t maxLen, size_t index) {
  memcpy(buffer, fb->buf + index, maxLen);
  if ((index + maxLen) == fb->len) {
    esp_camera_fb_return(fb);
    fb = nullptr;
  }
  return maxLen;
}

/**
 * @brief Construct a new Async Jpeg Stream Response:: Async Jpeg Stream Response object
 * 
 * @param i_cam 
 * @param i_log 
 */
AsyncJpegStreamResponse::AsyncJpegStreamResponse(Camera *i_cam, Logs *i_log, uint32_t i_id) {
  _callback = nullptr;
  _code = 200;
  _contentLength = 0;
  _contentType = STREAM_CONTENT_TYPE;
  _sendContentLength = false;
  _chunked = true;
  _index = 0;
  _frameId = 0;
  _clientId = i_id;
  _stopRequest = false;
  _jpeg = NULL;
  _jpegSize = 0;
  _jpegLen = 0;
  _jpegIndex = 0;
  camera = i_cam;
  log = i_log;
  _started = camera->StartStream();
  Register(_started);
}

/**
 * @brief Destroy the Async Jpeg Stream Response:: Async Jpeg Stream Response object
 * 
 */
AsyncJpegStreamResponse::~AsyncJpegStreamResponse() {
  Register(false);
  if (true == _started) {
    camera->StopStream();
  }
  heap_caps_free(_jpeg);
}

/**
 * @brief Add the stream to the list of the running streams, or remove it
 *
 * @param bool - true = add, false = remove
 */
void AsyncJpegStreamResponse::Register(bool i_add) {
  for (uint8_t i = 0; i < STREAM_MAX_CLIENTS; i++) {
    if (StreamResponses[i] == this) {
      StreamResponses[i] = NULL;
    }
  }
  if (true == i_add) {
    for (uint8_t i = 0; i < STREAM_MAX_CLIENTS; i++) {
      if (NULL == StreamResponses[i]) {
        StreamResponses[i] = this;
        break;
      }
    }
  }
}

/**
 * @brief Get the id of the stream from the web page
 *
 * @return uint32_t - id, 0 = without id
 */
uint32_t AsyncJpegStreamResponse::GetClientId() const {
  return _clientId;
}

/**
 * @brief The web page asked to end this stream. It ends with the next data for the client
 */
void AsyncJpegStreamResponse::RequestStop() {
  _stopRequest = true;
}

/**
 * @brief Check if source is valid
 * 
 * @return bool
 */
bool AsyncJpegStreamResponse::_sourceValid() const {
  return true;
}

/**
 * @brief Fill buffer
 * 
 * @param buf 
 * @param maxLen 
 * @return size_t 
 */
size_t AsyncJpegStreamResponse::_fillBuffer(uint8_t *buf, size_t maxLen) {
  size_t ret = _content(buf, maxLen, _index);
  if (ret != RESPONSE_TRY_AGAIN) {
    _index += ret;
  }
  return ret;
}

/**
 * @brief Content - get picture from camera and send it to client
 * 
 * @param buffer 
 * @param maxLen 
 * @param index 
 * @return size_t 
 */
size_t AsyncJpegStreamResponse::_content(uint8_t *buffer, size_t maxLen, size_t index) {
  if ((true == _started) && (true == _stopRequest)) {
    Register(false);
    camera->StopStream();
    _started = false;
  }

  /* stopped by the web page, or too many streams are running: end of the response */
  if (false == _started) {
    return 0;
  }

  if (_jpegIndex == _jpegLen) {
    delay(1);

    _jpegLen = 0;
    _jpegIndex = 0;

    /* check space for headers */
    if (maxLen < (strlen(STREAM_BOUNDARY) + strlen(STREAM_PART) + strlen(JPG_CONTENT_TYPE) + 8)) {
      return RESPONSE_TRY_AGAIN;
    }

    /* get frame, shared with the other clients of the stream */
    if (false == camera->StreamGetFrame(&_frameId, &_jpeg, &_jpegSize, &_jpegLen)) {
      _jpegLen = 0;
      log->AddEvent(LogLevel_Error, F("Stream capture frame failed"));
      return 0;
    }

    /* send boundary and header */
    size_t hlen = strlen(STREAM_BOUNDARY);
    memcpy(buffer, STREAM_BOUNDARY, hlen);
    hlen += sprintf((char *)buffer + hlen, STREAM_PART, JPG_CONTENT_TYPE, (unsigned int)_jpegLen);

    /* send the beginning of the frame */
    size_t len = min(maxLen - hlen, _jpegLen);
    memcpy(buffer + hlen, _jpeg, len);
    _jpegIndex = len;
    return hlen + len;
  }

  /* send next data of the frame */
  size_t len = min(maxLen, _jpegLen - _jpegIndex);
  memcpy(buffer, _jpeg + _jpegIndex, len);
  _jpegIndex += len;
  return len;
}

/* EOF */