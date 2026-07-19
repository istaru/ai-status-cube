#pragma once
#include <lvgl.h>

#include "pages/page_id.h"

extern PageId curPage;
void buildUi(lv_obj_t *scr);
void waitingUpdate(const char *reason, const char *info);
void showPage(PageId which);
void backlightInit();
void backlightSet(int pct);
