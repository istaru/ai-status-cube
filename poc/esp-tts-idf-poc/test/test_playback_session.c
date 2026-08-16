#include <assert.h>

#include "playback_session.h"

static const char *TAG = "test_playback_session";

static void test_normal_completion_releases_resources(void) {
  (void)TAG;
  playback_session_t session;
  playback_session_init(&session);

  assert(playback_session_start(&session));
  assert(session.resources_acquired);
  assert(playback_session_finish(&session));
  assert(session.state == PLAYBACK_SESSION_COMPLETED);
  assert(!session.resources_acquired);
  assert(!playback_session_start(&session));
}

static void test_stop_request_releases_resources(void) {
  playback_session_t session;
  playback_session_init(&session);

  assert(playback_session_start(&session));
  assert(playback_session_request_stop(&session) == PLAYBACK_STOP_REQUEST_ACCEPTED);
  assert(session.state == PLAYBACK_SESSION_STOP_REQUESTED);
  assert(playback_session_finish(&session));
  assert(session.state == PLAYBACK_SESSION_STOPPED);
  assert(!session.resources_acquired);
}

static void test_repeated_stop_request_is_not_reported_as_new_stop(void) {
  playback_session_t session;
  playback_session_init(&session);

  assert(playback_session_start(&session));
  assert(playback_session_request_stop(&session) == PLAYBACK_STOP_REQUEST_ACCEPTED);
  assert(playback_session_request_stop(&session) ==
         PLAYBACK_STOP_REQUEST_ALREADY_PENDING);
  assert(playback_session_finish(&session));
  assert(playback_session_request_stop(&session) ==
         PLAYBACK_STOP_REQUEST_IGNORED_TERMINAL);
  assert(session.state == PLAYBACK_SESSION_STOPPED);
}

static void test_stop_before_start_is_ignored(void) {
  playback_session_t session;
  playback_session_init(&session);

  assert(playback_session_request_stop(&session) ==
         PLAYBACK_STOP_REQUEST_IGNORED_NOT_PLAYING);
  assert(session.state == PLAYBACK_SESSION_READY);
  assert(!session.resources_acquired);
}

static void test_failure_releases_resources(void) {
  playback_session_t session;
  playback_session_init(&session);

  assert(playback_session_start(&session));
  playback_session_fail(&session);
  assert(session.state == PLAYBACK_SESSION_FAILED);
  assert(!session.resources_acquired);
  assert(!playback_session_finish(&session));
  assert(playback_session_request_stop(&session) ==
         PLAYBACK_STOP_REQUEST_IGNORED_TERMINAL);
  assert(!playback_session_start(&session));
}

int main(void) {
  test_normal_completion_releases_resources();
  test_stop_request_releases_resources();
  test_repeated_stop_request_is_not_reported_as_new_stop();
  test_stop_before_start_is_ignored();
  test_failure_releases_resources();
  return 0;
}
