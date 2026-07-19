#include "connection_lifecycle.h"

namespace {
constexpr uint32_t kFrameTimeoutMs = 30000;
constexpr uint32_t kRetryDelaysMs[] = {1000, 2000, 4000, 8000};
}

void ConnectionLifecycle::setTransport(TransportState state, uint32_t nowMs) {
  bool nextWifiConnected = state != TransportState::Offline;
  bool nextTcpConnected = state == TransportState::TcpConnected;
  if (!wifiConnected_ && nextWifiConnected) retrySucceeded();
  if (!tcpConnected_ && nextTcpConnected) tcpConnectedAt_ = nowMs;
  if (!nextWifiConnected || nextTcpConnected != tcpConnected_) hasValidFrame_ = false;
  wifiConnected_ = nextWifiConnected;
  tcpConnected_ = nextTcpConnected;
}

void ConnectionLifecycle::frameAccepted(uint32_t nowMs) {
  if (!tcpConnected_) return;
  hasValidFrame_ = true;
  lastValidFrameAt_ = nowMs;
  retrySucceeded();
}

ConnectionPhase ConnectionLifecycle::phase(uint32_t nowMs) const {
  if (!wifiConnected_) return ConnectionPhase::ConnectingWifi;
  if (!tcpConnected_ || shouldDropTcp(nowMs)) return ConnectionPhase::FindingDaemon;
  return hasValidFrame_ ? ConnectionPhase::Healthy : ConnectionPhase::WaitingData;
}

bool ConnectionLifecycle::shouldDropTcp(uint32_t nowMs) const {
  uint32_t freshnessStartedAt = hasValidFrame_ ? lastValidFrameAt_ : tcpConnectedAt_;
  return tcpConnected_ && nowMs - freshnessStartedAt >= kFrameTimeoutMs;
}

bool ConnectionLifecycle::retryAllowed(uint32_t nowMs) const {
  return !retryScheduled_ || static_cast<int32_t>(nowMs - retryAt_) >= 0;
}

uint32_t ConnectionLifecycle::retryFailed(uint32_t nowMs) {
  uint8_t index = retryStep_;
  if (retryStep_ + 1 < sizeof(kRetryDelaysMs) / sizeof(kRetryDelaysMs[0])) retryStep_++;
  uint32_t delayMs = kRetryDelaysMs[index];
  retryAt_ = nowMs + delayMs;
  retryScheduled_ = true;
  return delayMs;
}

void ConnectionLifecycle::retrySucceeded() {
  retryStep_ = 0;
  retryScheduled_ = false;
}
