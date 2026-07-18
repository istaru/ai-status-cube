#pragma once

#include <stddef.h>

class LatestFrameBuffer {
 public:
  static constexpr size_t Capacity = 8192;

  bool offer(const char *data, size_t length);
  bool take(char *out, size_t capacity);

 private:
  char data_[Capacity + 1] = {};
  size_t length_ = 0;
  bool available_ = false;
};
