#pragma once

enum PageId : int {
  PG_WAIT = -1,
  PG_UNINIT = -2,
  PG_OVERVIEW = 0,
  PG_CHAT,
  PG_SAVER,
  // OTA 升级页（E2）：不由 daemon 的 page 字段选中，只在本机正在升级/刚回滚时
  // 由 main.cpp 强制切过来。见 docs/adr/0005-OTA在线升级.md
  PG_OTA,
  PG_COUNT,
};
