#include "page_arbiter.h"

PageId arbitratePage(const PageArbitration &in) {
  if (in.otaActive) return PG_OTA;
  if (!in.connectionHealthy) return PG_WAIT;
  return in.browsingPage;
}
