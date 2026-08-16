#include "state_frame_render_adapter.h"

#include <string>

#include "esp_log.h"

#include "components/overlays.h"
#include "components/status_header.h"
#include "components/weather_header.h"
#include "pages/page_chat.h"
#include "pages/page_overview.h"
#include "pages/page_saver.h"
#include "text_view_string.h"

static const char *TAG = "state-frame-render";

extern uint32_t animFrame;

void LvglStateFrameRenderer::renderOverview(const OverviewFrame &frame) {
  animFrame++;
  overviewUpdate(frame);
}

void LvglStateFrameRenderer::renderWeather(const WeatherStatusFrame &frame) {
  weatherHeaderUpdate(frame);
}
void LvglStateFrameRenderer::renderStatus(const SystemStatusFrame &frame) {
  statusHeaderUpdate(frame);
}
void LvglStateFrameRenderer::renderChat(const ChatFrame &frame) { chatUpdate(frame); }

void LvglStateFrameRenderer::renderSaver(TextView time) {
  std::string value = textString(time);
  saverUpdate(value.c_str());
}

void LvglStateFrameRenderer::renderOverlay(const OverlayFrame &frame) { overlaysUpdate(frame); }

void SerialStateFrameLog::truncated(const char *field, size_t originalBytes, size_t limitBytes) {
  ESP_LOGW(TAG, "字段 %s 已安全截断：原始=%u，上限=%u",
           field, static_cast<unsigned>(originalBytes), static_cast<unsigned>(limitBytes));
}

const char *frameRejectReasonName(FrameRejectReason reason) {
  switch (reason) {
    case FrameRejectReason::InvalidJson: return "JSON 解析失败";
    case FrameRejectReason::InvalidRoot: return "根节点不是对象";
    case FrameRejectReason::InvalidType: return "type 不是 state";
    case FrameRejectReason::UnknownPage: return "page 未知";
    case FrameRejectReason::None: return "无";
  }
  return "未知原因";
}
