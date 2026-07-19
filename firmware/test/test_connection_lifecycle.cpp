#include <assert.h>

#include "network/connection_lifecycle.h"

int main() {
  ConnectionLifecycle lifecycle;
  assert(lifecycle.phase(0) == ConnectionPhase::ConnectingWifi);

  lifecycle.setTransport(TransportState::WifiOnly, 0);
  assert(lifecycle.phase(0) == ConnectionPhase::FindingDaemon);

  lifecycle.setTransport(TransportState::TcpConnected, 0);
  assert(lifecycle.phase(0) == ConnectionPhase::WaitingData);

  lifecycle.frameAccepted(100);
  assert(lifecycle.phase(30099) == ConnectionPhase::Healthy);
  assert(!lifecycle.shouldDropTcp(30099));
  assert(lifecycle.phase(30100) == ConnectionPhase::FindingDaemon);
  assert(lifecycle.shouldDropTcp(30100));

  assert(lifecycle.retryAllowed(0));
  assert(lifecycle.retryFailed(0) == 1000);
  assert(!lifecycle.retryAllowed(999));
  assert(lifecycle.retryAllowed(1000));
  assert(lifecycle.retryFailed(1000) == 2000);
  assert(lifecycle.retryFailed(3000) == 4000);
  assert(lifecycle.retryFailed(7000) == 8000);
  assert(lifecycle.retryFailed(15000) == 8000);
  lifecycle.retrySucceeded();
  assert(lifecycle.retryAllowed(0));
  assert(lifecycle.retryFailed(0) == 1000);

  ConnectionLifecycle silentConnection;
  silentConnection.setTransport(TransportState::TcpConnected, 100);
  assert(silentConnection.phase(30099) == ConnectionPhase::WaitingData);
  assert(!silentConnection.shouldDropTcp(30099));
  assert(silentConnection.phase(30100) == ConnectionPhase::FindingDaemon);
  assert(silentConnection.shouldDropTcp(30100));

  ConnectionLifecycle wifiRecovery;
  wifiRecovery.retryFailed(0);
  wifiRecovery.retryFailed(1000);
  assert(!wifiRecovery.retryAllowed(2999));
  wifiRecovery.setTransport(TransportState::WifiOnly, 1500);
  assert(wifiRecovery.retryAllowed(1500));
}
