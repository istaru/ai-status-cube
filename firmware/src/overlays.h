#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

void overlaysCreate();
void overlaysUpdate(const OverlayFrame &frame);

#ifndef OVERLAYS_DEMO
#define OVERLAYS_DEMO 0
#endif
#if OVERLAYS_DEMO
void overlaysDemo();
#endif
