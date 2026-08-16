#include "ota.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_idf_version.h>
#include <mbedtls/sha256.h>


#include "aicube_network.h"

// arduino-esp32 的 initArduino() 会在 setup() 之前自动处理 PENDING_VERIFY：读到就调
// verifyOta()（weak，默认 true）→ esp_ota_mark_app_valid_cancel_rollback()，不等 WiFi、
// 不判健康，把「能开机但连不上网」的固件也直接钉成有效——恰好打穿 ADR-0005 的回滚
// 设计。这里覆盖 weak hook 让 initArduino 跳过自动验证，把健康检查留给 otaBoot()/
// otaTick() 自己把握（连上 WiFi 才 mark valid，超时主动回滚）。
// 符号是 C 链接（arduino 的 .c 按 C 编译），必须 extern "C" 才能覆盖到。
extern "C" bool verifyRollbackLater() {
  return true;
}

namespace {

// 连上 WiFi 才算健康。门槛定在 WiFi 而不是 daemon：最致命的故障不是崩溃
//（bootloader 回滚兜得住），而是「能开机但连不上网」——那样再也收不到下一版，
// OTA 把自己焊死。而 daemon 没跑不该判一个好固件死刑。见 ADR-0005。
constexpr uint32_t kHealthTimeoutMs = 120000;
// 同一个 SHA 失败这么多次就拉黑，停在旧固件上等下一版
constexpr uint8_t kMaxAttempts = 2;
constexpr char kNamespace[] = "aicube-ota";

Preferences prefs;
OtaPhase phase = OtaPhase::Idle;
int progressPercent = 0;
String failReason;

bool pendingVerify = false;      // 本次启动处于 bootloader 的「待验证」状态
bool markedValid = false;
bool rolledBack = false;         // 上一次升级失败并回滚了
bool justUpgraded = false;
uint32_t bootMs = 0;
bool reported = false;
String blacklistedThisBoot;

String runningSha;               // 本机当前固件的 SHA（NVS 里记的）
String blacklistSha;

void (*uiHook)() = nullptr;
// 让屏幕跟上当前 phase。只在 phase 非 Idle 时调，钩子那头会据此接管到升级页。
void pumpUi() {
  if (uiHook) uiHook();
}

// 落定失败态。把「记原因」和「屏幕跟上」绑成一件事——下载路径上有六个失败出口，
// 分开写迟早漏掉一个，那个出口就会卡在上一格进度上不动。
void fail(const char *reason) {
  phase = OtaPhase::Failed;
  failReason = reason;
  pumpUi();
}
// 失败页只停留这么久，之后回到正常页面——摆件还能用，不该被一屏红字扣住
constexpr uint32_t kFailDisplayMs = 8000;
uint32_t failedSinceMs = 0;

// 本机固件的 SHA 不能从分区算：esp_partition_get_sha256() 摘的是「镜像去掉尾部
// 32 字节摘要」的内容，与 daemon 对 .bin 文件整体算出来的值不是一回事。所以改成
// 安装那一刻把 SHA 记进 NVS，开机读回来。
// 副作用：USB 刷进来的第一版固件 NVS 里没有记录，会被当成「未知版本」而多升一次
// 级（内容其实一样）。这次升完 NVS 就有了，之后稳定，属于一次性自愈的怪癖。
void loadState() {
  prefs.begin(kNamespace, true);
  runningSha = prefs.getString("running", "");
  blacklistSha = prefs.getString("blacklist", "");
  prefs.end();
}

void saveString(const char *key, const String &value) {
  prefs.begin(kNamespace, false);
  prefs.putString(key, value);
  prefs.end();
}

void clearKey(const char *key) {
  prefs.begin(kNamespace, false);
  prefs.remove(key);
  prefs.end();
}

const esp_partition_t *targetPartition() { return esp_ota_get_next_update_partition(nullptr); }

String hex(const uint8_t *bytes, size_t len) {
  static const char *digits = "0123456789abcdef";
  String out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += digits[bytes[i] >> 4];
    out += digits[bytes[i] & 0x0F];
  }
  return out;
}

// 上报：现有状态帧那条 TCP 是单向的（daemon → 摆件），没有这条上行就无法知道
// 升级成没成、或者是不是悄悄回滚了。见 ADR-0005。
void report() {
  IPAddress daemon = connectionDaemonIp();
  if (daemon == IPAddress(0, 0, 0, 0)) return;

  String body = "{\"sha256\":\"" + runningSha + "\"";
  body += ",\"version\":\"" + String(ESP.getSketchMD5().substring(0, 8)) + "\"";
  if (justUpgraded) body += ",\"just_upgraded\":true";
  if (rolledBack) body += ",\"rolled_back\":true";
  if (blacklistedThisBoot.length()) body += ",\"blacklisted\":\"" + blacklistedThisBoot + "\"";
  body += "}";

  HTTPClient http;
  String url = "http://" + daemon.toString() + ":8465/device";
  if (!http.begin(url)) return;
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(3000);
  http.POST(body);
  http.end();
  reported = true;
}

}  // namespace

void otaSetUiHook(void (*hook)()) { uiHook = hook; }

void otaBoot() {
  bootMs = millis();
  loadState();

  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  if (esp_ota_get_state_partition(running, &state) == ESP_OK) {
    pendingVerify = state == ESP_OTA_IMG_PENDING_VERIFY;
  }

  prefs.begin(kNamespace, true);
  String pendingSha = prefs.getString("pending", "");
  uint8_t attempts = prefs.getUChar("attempts", 0);
  uint8_t pendingSubtype = prefs.getUChar("pending_part", 0xFF);
  prefs.end();

  if (!pendingSha.length()) {
    Serial.printf("[ota] 当前固件 %s\n",
                  runningSha.length() ? runningSha.substring(0, 12).c_str() : "未知（首次刷入）");
    return;
  }

  // 有未结的尝试。判断我们是不是真的跑在当初写入的那个分区上——这是「升成功了」
  // 与「回滚了」的分界。不靠比对内容，因为旧固件没法算出新固件的 SHA。
  bool onTargetPartition = running->subtype == pendingSubtype;

  if (onTargetPartition && pendingVerify) {
    // 新固件起来了，但还没过健康检查。等 otaTick 里连上 WiFi 再落定。
    justUpgraded = true;
    Serial.printf("[ota] 新固件 %s 已启动，等待健康检查（%lus 内需连上 WiFi）\n",
                  pendingSha.substring(0, 12).c_str(),
                  (unsigned long)(kHealthTimeoutMs / 1000));
    return;
  }

  if (onTargetPartition) {
    // 已经是有效状态了（bootloader 没标 pending），当作升级完成收尾
    justUpgraded = true;
    runningSha = pendingSha;
    saveString("running", runningSha);
    clearKey("pending");
    clearKey("attempts");
    return;
  }

  // 没跑在目标分区上 = 回滚了。计数、必要时拉黑。
  // 这段逻辑必须活在「旧固件」里：新固件可能开机即崩，根本没机会写任何东西。
  // 这里不走 fail()：otaBoot() 在 lvglInit/buildUi 之前跑，没有屏幕可跟。
  // 这一次的失败态由 loop() 接手显示，停留 kFailDisplayMs 后自行放行。
  rolledBack = true;
  phase = OtaPhase::Failed;
  failReason = "\xE6\x96\xB0\xE5\x9B\xBA\xE4\xBB\xB6\xE6\xB2\xA1\xE8\x83\xBD"
               "\xE8\xBF\x9E\xE4\xB8\x8A\xE7\xBD\x91\xE7\xBB\x9C";  // 新固件没能连上网络
  attempts++;
  if (attempts >= kMaxAttempts) {
    blacklistSha = pendingSha;
    blacklistedThisBoot = pendingSha;
    saveString("blacklist", blacklistSha);
    clearKey("pending");
    clearKey("attempts");
    Serial.printf("[ota] 固件 %s 连续失败 %u 次，已拉黑；发布新一版即可恢复\n",
                  pendingSha.substring(0, 12).c_str(), attempts);
  } else {
    prefs.begin(kNamespace, false);
    prefs.putUChar("attempts", attempts);
    prefs.end();
    Serial.printf("[ota] 固件 %s 第 %u 次失败，已回滚\n",
                  pendingSha.substring(0, 12).c_str(), attempts);
  }
}

void otaTick(uint32_t nowMs, bool wifiConnected) {
  // 失败页看够了就放行。回滚是开机时判定的，那会儿开机动画还在演，
  // 所以计时从第一次 tick 起算，而不是从判定那一刻起算。
  if (phase == OtaPhase::Failed) {
    if (!failedSinceMs) failedSinceMs = nowMs;
    else if (nowMs - failedSinceMs > kFailDisplayMs) phase = OtaPhase::Idle;
  }

  if (pendingVerify && !markedValid) {
    if (wifiConnected) {
      // 健康：把这一版钉成有效，bootloader 不会再回滚
      esp_ota_mark_app_valid_cancel_rollback();
      markedValid = true;
      prefs.begin(kNamespace, true);
      runningSha = prefs.getString("pending", runningSha);
      prefs.end();
      saveString("running", runningSha);
      clearKey("pending");
      clearKey("attempts");
      Serial.printf("[ota] 健康检查通过，固件 %s 已生效\n", runningSha.substring(0, 12).c_str());
    } else if (nowMs - bootMs > kHealthTimeoutMs) {
      Serial.println("[ota] 超时仍未连上 WiFi，主动回滚");
      esp_ota_mark_app_invalid_rollback_and_reboot();  // 不返回
    }
  }
  if (!reported && wifiConnected) report();
}

void otaOffer(const OtaOffer &offer) {
  if (phase == OtaPhase::Downloading) return;
  if (!offer.valid()) return;
  if (pendingVerify && !markedValid) return;  // 自己还没站稳，先别折腾

  String sha(offer.sha256);
  if (sha == runningSha) return;              // 已经是这一版
  if (sha == blacklistSha) return;            // 拉黑过，等下一版

  IPAddress daemon = connectionDaemonIp();
  if (daemon == IPAddress(0, 0, 0, 0)) return;

  const esp_partition_t *target = targetPartition();
  if (!target) return;

  Serial.printf("[ota] 发现新固件 %s（%s，%u 字节），开始下载\n",
                sha.substring(0, 12).c_str(), offer.version[0] ? offer.version : "?",
                (unsigned)offer.size);

  // 先记账再动手：万一新固件开机即崩，重启后靠这条记录才能判定失败并计数
  prefs.begin(kNamespace, false);
  prefs.putString("pending", sha);
  prefs.putUChar("pending_part", target->subtype);
  prefs.end();

  phase = OtaPhase::Downloading;
  progressPercent = 0;
  // 先让升级页接管屏幕，再去连 HTTP：下面 begin/GET 就能阻塞好几秒，那几秒里
  // 屏幕上得已经是「正在升级 0%」，而不是还停在总览页
  pumpUi();

  String url = "http://" + daemon.toString() + ":" + String(offer.port) +
               String(offer.path[0] ? offer.path : "/firmware.bin");
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(url)) {
    fail("\xE8\xBF\x9E\xE4\xB8\x8D\xE4\xB8\x8A\xE9\x87\x87\xE9\x9B\x86\xE5\x99\xA8");  // 连不上采集器
    return;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    fail("\xE4\xB8\x8B\xE8\xBD\xBD\xE5\xA4\xB1\xE8\xB4\xA5");  // 下载失败
    Serial.printf("[ota] HTTP %d\n", code);
    return;
  }

  if (!Update.begin(offer.size)) {
    http.end();
    fail("\xE7\xA9\xBA\xE9\x97\xB4\xE4\xB8\x8D\xE8\xB6\xB3");  // 空间不足
    return;
  }

  // 边写边算 SHA256：整包收完再校验要多占 1.8MB，没必要
  mbedtls_sha256_context sha_ctx;
  mbedtls_sha256_init(&sha_ctx);
#if ESP_IDF_VERSION_MAJOR >= 5
  mbedtls_sha256_starts(&sha_ctx, 0);
#else
  mbedtls_sha256_starts_ret(&sha_ctx, 0);
#endif

  WiFiClient *stream = http.getStreamPtr();
  uint8_t buffer[1024];
  uint32_t written = 0;
  uint32_t lastYield = millis();
  bool ioFailed = false;

  while (written < offer.size) {
    size_t available = stream->available();
    if (!available) {
      if (millis() - lastYield > 15000) { ioFailed = true; break; }
      delay(1);
      continue;
    }
    int got = stream->readBytes(buffer, min(available, sizeof(buffer)));
    if (got <= 0) { ioFailed = true; break; }
    if (Update.write(buffer, got) != (size_t)got) { ioFailed = true; break; }
#if ESP_IDF_VERSION_MAJOR >= 5
    mbedtls_sha256_update(&sha_ctx, buffer, got);
#else
    mbedtls_sha256_update_ret(&sha_ctx, buffer, got);
#endif
    written += got;
    lastYield = millis();
    progressPercent = (int)((uint64_t)written * 100 / offer.size);
    pumpUi();  // 升级页要动，不能整段卡死
  }

  uint8_t digest[32];
#if ESP_IDF_VERSION_MAJOR >= 5
  mbedtls_sha256_finish(&sha_ctx, digest);
#else
  mbedtls_sha256_finish_ret(&sha_ctx, digest);
#endif
  mbedtls_sha256_free(&sha_ctx);
  http.end();

  if (ioFailed || written != offer.size) {
    Update.abort();
    fail("\xE4\xB8\x8B\xE8\xBD\xBD\xE4\xB8\xAD\xE6\x96\xAD");  // 下载中断
    Serial.printf("[ota] 下载中断，收到 %u/%u 字节\n", (unsigned)written, (unsigned)offer.size);
    return;
  }

  if (hex(digest, sizeof(digest)) != sha) {
    Update.abort();
    fail("\xE6\xA0\xA1\xE9\xAA\x8C\xE4\xB8\x8D\xE9\x80\x9A\xE8\xBF\x87");  // 校验不通过
    Serial.println("[ota] SHA256 不匹配，已丢弃");
    return;
  }

  if (!Update.end(true)) {
    fail("\xE5\x86\x99\xE5\x85\xA5\xE5\xA4\xB1\xE8\xB4\xA5");  // 写入失败
    Serial.printf("[ota] 写入失败：%s\n", Update.errorString());
    return;
  }

  Serial.println("[ota] 安装完成，重启进入新固件");
  delay(300);
  ESP.restart();
}

OtaPhase otaPhase() { return phase; }
int otaProgressPercent() { return progressPercent; }
const char *otaFailReason() { return failReason.c_str(); }
