#include <assert.h>
#include <string.h>

#include "network/latest_frame_buffer.h"

int main() {
  LatestFrameBuffer frames;
  char out[32] = {};

  assert(frames.offer("old", 3));
  assert(frames.offer("newest", 6));
  assert(frames.take(out, sizeof(out)));
  assert(strcmp(out, "newest") == 0);
  assert(!frames.take(out, sizeof(out)));

  char oversized[LatestFrameBuffer::Capacity + 1] = {};
  assert(!frames.offer(oversized, sizeof(oversized)));
}
