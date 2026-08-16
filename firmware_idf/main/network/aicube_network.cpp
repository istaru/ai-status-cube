#include "aicube_network.h"

#include <WiFi.h>
#include <WiFiUdp.h>

#include "latest_frame_buffer.h"
#include "wifi_provisioning.h"

namespace {
constexpr uint16_t kUdpBeaconPort = 8464;
constexpr char kUdpBeaconMagic[] = "AICUBE1";
constexpr uint16_t kDefaultTcpPort = 8462;
constexpr uint32_t kWifiAttemptTimeoutMs = 15000;
// 连续超时这么多次仍连不上 WiFi → 请求进入 AP 配网（E1）
constexpr uint8_t kWifiFailuresBeforePortal = 3;

WiFiUDP udp;
WiFiClient tcp;
// 采集器的地址：OTA 下载与版本上报都用它拼 URL。让摆件用「我已经连着的那个
// 地址」，而不是让 daemon 猜自己的局域网 IP——多网卡机器上它会猜错（ADR-0005）
IPAddress daemonIp;
ConnectionLifecycle lifecycle;
LatestFrameBuffer frames;
SemaphoreHandle_t stateMutex = nullptr;
SemaphoreHandle_t frameMutex = nullptr;

class MutexLock {
 public:
  explicit MutexLock(SemaphoreHandle_t mutex) : mutex_(mutex) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
  }
  ~MutexLock() { xSemaphoreGive(mutex_); }
  MutexLock(const MutexLock &) = delete;
  MutexLock &operator=(const MutexLock &) = delete;

 private:
  SemaphoreHandle_t mutex_;
};

void setTransport(TransportState state, uint32_t nowMs) {
  MutexLock lock(stateMutex);
  lifecycle.setTransport(state, nowMs);
}

bool retryAllowed(uint32_t nowMs) {
  MutexLock lock(stateMutex);
  return lifecycle.retryAllowed(nowMs);
}

uint32_t retryFailed(uint32_t nowMs) {
  MutexLock lock(stateMutex);
  return lifecycle.retryFailed(nowMs);
}

void networkTask(void *) {
  bool wifiAttempting = false;
  bool udpStarted = false;
  uint32_t wifiStartedAt = 0;
  uint8_t wifiFailures = 0;
  String line;
  line.reserve(LatestFrameBuffer::Capacity);
  bool frameOverflow = false;

  // 凭据（E1）：只认手动配网存的 NVS；没有就进配网模式
  String wifiSsid, wifiPass;
  if (provisioningLoadCredentials(wifiSsid, wifiPass)) {
    Serial.println("[connection] 使用配网保存的 WiFi 凭据");
  } else {
    Serial.println("[connection] 无配网凭据，进入配网模式");
    provisioningRequest();
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  while (true) {
    // 配网门户运行期间（或等待进入配网、无凭据可连时）让出 WiFi 控制权
    if (provisioningActive() || wifiSsid.length() == 0) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    uint32_t nowMs = millis();
    bool wifiConnected = WiFi.isConnected();

    if (!wifiConnected) {
      if (tcp.connected()) tcp.stop();
      if (udpStarted) {
        udp.stop();
        udpStarted = false;
      }
      setTransport(TransportState::Offline, nowMs);

      if (!wifiAttempting && retryAllowed(nowMs)) {
        Serial.printf("[connection] 连接 WiFi: %s\n", wifiSsid.c_str());
        WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
        wifiAttempting = true;
        wifiStartedAt = nowMs;
      } else if (wifiAttempting && nowMs - wifiStartedAt >= kWifiAttemptTimeoutMs) {
        WiFi.disconnect();
        wifiAttempting = false;
        uint32_t delayMs = retryFailed(nowMs);
        wifiFailures++;
        if (wifiFailures >= kWifiFailuresBeforePortal) {
          Serial.println("[connection] WiFi 连续失败，请求进入配网模式");
          provisioningRequest();
          wifiFailures = 0;
        } else {
          Serial.printf("[connection] WiFi 超时，%lu ms 后重试\n",
                        static_cast<unsigned long>(delayMs));
        }
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    if (wifiAttempting) {
      wifiAttempting = false;
      wifiFailures = 0;
      Serial.printf("[connection] WiFi 已连接，IP=%s\n",
                    WiFi.localIP().toString().c_str());
    }
    if (!udpStarted) {
      udp.begin(kUdpBeaconPort);
      udpStarted = true;
    }

    bool dropTcp = false;
    {
      MutexLock stateLock(stateMutex);
      lifecycle.setTransport(tcp.connected() ? TransportState::TcpConnected
                                             : TransportState::WifiOnly,
                             nowMs);
      dropTcp = lifecycle.shouldDropTcp(nowMs);
    }
    if (dropTcp) {
      Serial.println("[connection] 状态帧沉默超时，重新寻找采集器");
      tcp.stop();
      setTransport(TransportState::WifiOnly, nowMs);
    }

    if (!tcp.connected()) {
      setTransport(TransportState::WifiOnly, nowMs);
      int packetLength = udp.parsePacket();
      if (packetLength > 0) {
        char beacon[64] = {};
        udp.read(beacon, sizeof(beacon) - 1);
        if (strncmp(beacon, kUdpBeaconMagic, strlen(kUdpBeaconMagic)) == 0 &&
            retryAllowed(nowMs)) {
          const char *portText = strstr(beacon, "tcp=");
          uint16_t port = portText ? atoi(portText + 4) : kDefaultTcpPort;
          IPAddress ip = udp.remoteIP();
          Serial.printf("[connection] 发现采集器 %s:%u\n",
                        ip.toString().c_str(), port);
          if (tcp.connect(ip, port, 3000)) {
            line = "";
            frameOverflow = false;
            daemonIp = ip;  // OTA 下载要用它拼 URL，见 ADR-0005
            setTransport(TransportState::TcpConnected, nowMs);
            Serial.println("[connection] TCP 已连接，等待有效状态帧");
          } else {
            uint32_t delayMs = retryFailed(nowMs);
            Serial.printf("[connection] TCP 失败，%lu ms 后重试\n",
                          static_cast<unsigned long>(delayMs));
          }
        }
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    while (tcp.available()) {
      char c = static_cast<char>(tcp.read());
      if (c == '\n') {
        if (!frameOverflow && line.length() > 0) {
          MutexLock frameLock(frameMutex);
          frames.offer(line.c_str(), line.length());
        } else if (frameOverflow) {
          Serial.println("[connection] 状态帧超过 8192 字节，已丢弃");
        }
        line = "";
        frameOverflow = false;
      } else if (!frameOverflow) {
        if (line.length() < LatestFrameBuffer::Capacity) line += c;
        else frameOverflow = true;
      }
    }
    if (!tcp.connected()) {
      setTransport(TransportState::WifiOnly, nowMs);
      uint32_t delayMs = retryFailed(nowMs);
      Serial.printf("[connection] TCP 已断开，%lu ms 后重试\n",
                    static_cast<unsigned long>(delayMs));
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
}

void connectionStart() {
  stateMutex = xSemaphoreCreateMutex();
  frameMutex = xSemaphoreCreateMutex();
  xTaskCreate(networkTask, "cube-connection", 8192, nullptr, 1, nullptr);
}

ConnectionPhase connectionPoll(uint32_t nowMs, String &latestFrame) {
  static char frame[LatestFrameBuffer::Capacity + 1];
  bool hasFrame;
  {
    MutexLock lock(frameMutex);
    hasFrame = frames.take(frame, sizeof(frame));
  }
  if (hasFrame) latestFrame = frame;

  MutexLock lock(stateMutex);
  return lifecycle.phase(nowMs);
}

bool connectionReportFrame(bool valid, uint32_t nowMs) {
  if (!valid) return false;
  MutexLock lock(stateMutex);
  bool wasHealthy = lifecycle.phase(nowMs) == ConnectionPhase::Healthy;
  lifecycle.frameAccepted(nowMs);
  bool accepted = lifecycle.phase(nowMs) == ConnectionPhase::Healthy;
  if (accepted && !wasHealthy) Serial.println("[connection] 摆件连接健康");
  return accepted;
}

String connectionIp() {
  return WiFi.isConnected() ? WiFi.localIP().toString() : String();
}

IPAddress connectionDaemonIp() { return daemonIp; }
