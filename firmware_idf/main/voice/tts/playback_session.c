#include "playback_session.h"

#include <stddef.h>

#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

static const char *TAG = "playback_session";

#ifdef ESP_PLATFORM
#define SESSION_LOGI(message) ESP_LOGI(TAG, "%s", message)
#define SESSION_LOGW(message) ESP_LOGW(TAG, "%s", message)
#else
#define SESSION_LOGI(message) ((void)TAG)
#define SESSION_LOGW(message) ((void)TAG)
#endif

void playback_session_init(playback_session_t *session) {
  SESSION_LOGI("播放会话初始化开始");
  if (session == NULL) {
    SESSION_LOGW("播放会话初始化提前结束: session 为空");
    return;
  }
  session->state = PLAYBACK_SESSION_READY;
  session->resources_acquired = false;
  SESSION_LOGI("播放会话初始化完成");
}

bool playback_session_start(playback_session_t *session) {
  SESSION_LOGI("播放会话开始请求");
  if (session == NULL || session->state != PLAYBACK_SESSION_READY) {
    SESSION_LOGW("播放会话开始提前结束: 状态不允许");
    return false;
  }
  session->state = PLAYBACK_SESSION_PLAYING;
  session->resources_acquired = true;
  SESSION_LOGI("播放会话开始完成");
  return true;
}

playback_stop_request_result_t playback_session_request_stop(
    playback_session_t *session) {
  SESSION_LOGI("播放会话停止请求");
  if (session == NULL) {
    SESSION_LOGW("播放会话停止提前结束: session 为空");
    return PLAYBACK_STOP_REQUEST_NONE;
  }
  if (session->state == PLAYBACK_SESSION_STOP_REQUESTED) {
    SESSION_LOGI("播放会话停止请求已存在");
    return PLAYBACK_STOP_REQUEST_ALREADY_PENDING;
  }
  if (session->state == PLAYBACK_SESSION_STOPPED ||
      session->state == PLAYBACK_SESSION_COMPLETED ||
      session->state == PLAYBACK_SESSION_FAILED) {
    SESSION_LOGI("播放会话停止请求已忽略: 会话已终结");
    return PLAYBACK_STOP_REQUEST_IGNORED_TERMINAL;
  }
  if (session->state != PLAYBACK_SESSION_PLAYING) {
    SESSION_LOGW("播放会话停止提前结束: 当前未播放");
    return PLAYBACK_STOP_REQUEST_IGNORED_NOT_PLAYING;
  }
  session->state = PLAYBACK_SESSION_STOP_REQUESTED;
  SESSION_LOGI("播放会话停止请求已记录");
  return PLAYBACK_STOP_REQUEST_ACCEPTED;
}

bool playback_session_finish(playback_session_t *session) {
  SESSION_LOGI("播放会话终结请求");
  if (session == NULL) {
    SESSION_LOGW("播放会话终结提前结束: session 为空");
    return false;
  }
  if (session->state == PLAYBACK_SESSION_STOP_REQUESTED) {
    session->state = PLAYBACK_SESSION_STOPPED;
    session->resources_acquired = false;
    SESSION_LOGI("播放会话停止完成，资源已释放");
    return true;
  }
  if (session->state != PLAYBACK_SESSION_PLAYING) {
    SESSION_LOGW("播放会话终结提前结束: 当前状态不允许");
    return false;
  }
  session->state = PLAYBACK_SESSION_COMPLETED;
  session->resources_acquired = false;
  SESSION_LOGI("播放会话正常完成，资源已释放");
  return true;
}

void playback_session_fail(playback_session_t *session) {
  SESSION_LOGI("播放会话失败收尾开始");
  if (session == NULL) {
    SESSION_LOGW("播放会话失败收尾提前结束: session 为空");
    return;
  }
  session->state = PLAYBACK_SESSION_FAILED;
  session->resources_acquired = false;
  SESSION_LOGI("播放会话失败收尾完成，资源已释放");
}
