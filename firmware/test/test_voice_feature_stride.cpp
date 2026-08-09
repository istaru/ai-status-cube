#include <assert.h>
#include <stdint.h>

#include "voice/voice_feature_stride.h"

int main() {
  VoiceFeatureStride stride(/*featureCount=*/2, /*stride=*/3);
  int8_t input[6] = {-128, -128, -128, -128, -128, -128};
  const int8_t first[2] = {1, 2};
  const int8_t second[2] = {3, 4};
  const int8_t third[2] = {5, 6};

  assert(!stride.push(first, input));
  assert(input[0] == 1 && input[1] == 2);
  assert(!stride.push(second, input));
  assert(input[2] == 3 && input[3] == 4);
  assert(stride.push(third, input));
  assert(input[4] == 5 && input[5] == 6);

  stride.reset();
  assert(!stride.push(first, input));
  return 0;
}
