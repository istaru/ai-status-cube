#pragma once
#include <lvgl.h>

lv_obj_t *faceCreate(lv_obj_t *parent, int S);
void faceUpdate(lv_obj_t *cv, const char *mood, bool working, uint16_t brand, uint32_t idx);

#ifndef FACE_DEMO
#define FACE_DEMO 0
#endif
#if FACE_DEMO
void faceDemo(lv_obj_t *parent);
#endif
