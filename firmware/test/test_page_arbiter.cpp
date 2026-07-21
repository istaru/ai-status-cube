#include <assert.h>

#include "pages/page_arbiter.h"

int main() {
  // 一切正常：浏览/自动展示决出的页原样透出
  assert(arbitratePage({false, true, PG_OVERVIEW}) == PG_OVERVIEW);
  assert(arbitratePage({false, true, PG_CHAT}) == PG_CHAT);
  assert(arbitratePage({false, true, PG_SAVER}) == PG_SAVER);

  // 失联：等待页顶掉浏览结果
  assert(arbitratePage({false, false, PG_OVERVIEW}) == PG_WAIT);

  // 升级中：压过一切
  assert(arbitratePage({true, true, PG_OVERVIEW}) == PG_OTA);
  // 这条是关键——下载几十秒里采集器掉线很常见，升级页不能被失联页顶掉
  assert(arbitratePage({true, false, PG_OVERVIEW}) == PG_OTA);
  assert(arbitratePage({true, false, PG_CHAT}) == PG_OTA);

  return 0;
}
