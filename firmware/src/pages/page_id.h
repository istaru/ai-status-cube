#pragma once

enum PageId : int {
  PG_WAIT = -1,
  PG_UNINIT = -2,
  PG_OVERVIEW = 0,
  PG_CLOCK,
  PG_SYSTEM,
  PG_CHAT,
  PG_SAVER,
  PG_COUNT,
};
