#pragma once

#include <stddef.h>
#include <string>

#include "state_frame_types.h"

// TextView → std::string。渲染适配器在回调内拼接后立即 .c_str() 传入 LVGL，
// 不持有返回值的引用（TextView 的 data 只在回调内有效）。
inline std::string textString(TextView value) {
  std::string result;
  result.reserve(value.size);
  for (size_t i = 0; i < value.size; ++i) result += value.data[i];
  return result;
}

// Arduino String::toUpperCase() 的 std::string 替代（page_overview 用）。
inline std::string stringUpper(const std::string &s) {
  std::string r = s;
  for (char &c : r)
    if (c >= 'a' && c <= 'z') c -= ('a' - 'A');
  return r;
}
