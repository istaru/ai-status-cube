#pragma once

#include <stdbool.h>

typedef enum {
  PLAYBACK_SESSION_UNINITIALIZED = 0,
  PLAYBACK_SESSION_READY,
  PLAYBACK_SESSION_PLAYING,
  PLAYBACK_SESSION_STOP_REQUESTED,
  PLAYBACK_SESSION_STOPPED,
  PLAYBACK_SESSION_COMPLETED,
  PLAYBACK_SESSION_FAILED,
} playback_session_state_t;

typedef enum {
  PLAYBACK_STOP_REQUEST_NONE = 0,
  PLAYBACK_STOP_REQUEST_ACCEPTED,
  PLAYBACK_STOP_REQUEST_ALREADY_PENDING,
  PLAYBACK_STOP_REQUEST_IGNORED_TERMINAL,
  PLAYBACK_STOP_REQUEST_IGNORED_NOT_PLAYING,
} playback_stop_request_result_t;

typedef struct {
  playback_session_state_t state;
  bool resources_acquired;
} playback_session_t;

void playback_session_init(playback_session_t *session);
bool playback_session_start(playback_session_t *session);
playback_stop_request_result_t playback_session_request_stop(
    playback_session_t *session);
bool playback_session_finish(playback_session_t *session);
void playback_session_fail(playback_session_t *session);
