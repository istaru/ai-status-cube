#pragma once

#include <stdint.h>

enum class ConnectionPhase {
  ConnectingWifi,
  FindingDaemon,
  WaitingData,
  Healthy,
};

enum class TransportState {
  Offline,
  WifiOnly,
  TcpConnected,
};

class ConnectionLifecycle {
 public:
  void setTransport(TransportState state, uint32_t nowMs);
  void frameAccepted(uint32_t nowMs);
  ConnectionPhase phase(uint32_t nowMs) const;
  bool shouldDropTcp(uint32_t nowMs) const;

  bool retryAllowed(uint32_t nowMs) const;
  uint32_t retryFailed(uint32_t nowMs);
  void retrySucceeded();

 private:
  bool wifiConnected_ = false;
  bool tcpConnected_ = false;
  bool hasValidFrame_ = false;
  uint32_t lastValidFrameAt_ = 0;
  uint32_t tcpConnectedAt_ = 0;
  uint8_t retryStep_ = 0;
  uint32_t retryAt_ = 0;
  bool retryScheduled_ = false;
};
