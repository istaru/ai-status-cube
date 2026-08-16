#pragma once

#include "page_id.h"

// 「外框」＝左上角天气页眉 + 右上角系统状态栏 + 底部页脚。
// 对话页字幕要占满整屏，任何外框都会压在字上，所以那一页整套外框都不出现。
// 升级页同理全屏接管：那几十秒里唯一该看到的就是进度和「别拔电」。
// 规则只写在这一处，showPage() 切页时照着它设置各组件可见性。
inline bool pageShowsChrome(PageId page) {
  return page != PG_CHAT && page != PG_OTA;
}
