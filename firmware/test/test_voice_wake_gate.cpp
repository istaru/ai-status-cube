#include <assert.h>

#include "voice/voice_wake_gate.h"

int main() {
  WakeDetectionGate gate(/*cutoff=*/200, /*windowSize=*/3, /*cooldownMs=*/1000);

  assert(!gate.update(220, 100));
  assert(!gate.update(220, 110));
  assert(gate.update(220, 120));
  assert(!gate.update(220, 130));
  assert(!gate.update(220, 500));
  assert(gate.update(220, 1200));

  gate.reset();
  assert(!gate.update(100, 2000));
  assert(!gate.update(100, 2010));
  assert(!gate.update(100, 2020));
  return 0;
}
