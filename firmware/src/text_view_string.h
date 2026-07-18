#pragma once

#include <Arduino.h>

#include "state_frame_types.h"

inline String textString(TextView value) {
  String result;
  result.reserve(value.size);
  for (size_t i = 0; i < value.size; ++i) result += value.data[i];
  return result;
}
