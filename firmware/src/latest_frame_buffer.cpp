#include "latest_frame_buffer.h"

#include <string.h>

bool LatestFrameBuffer::offer(const char *data, size_t length) {
  if (!data || length > Capacity) return false;
  memcpy(data_, data, length);
  data_[length] = '\0';
  length_ = length;
  available_ = true;
  return true;
}

bool LatestFrameBuffer::take(char *out, size_t capacity) {
  if (!available_ || !out || capacity <= length_) return false;
  memcpy(out, data_, length_ + 1);
  available_ = false;
  return true;
}
