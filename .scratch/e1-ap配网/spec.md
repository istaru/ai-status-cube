# E1 · AP 配网（强制门户）

## 背景

固件的 WiFi 凭据硬编码在 `firmware/include/secrets.h`，换网络必须重新编译刷机
（`firmware/README.md` 已知边界之一）。参考 xiaozhi-esp32 的配网体验
（2026-07-19 在本机板子上实测过），给摆件做同样的流程。

## 用户流程

1. 摆件连不上 WiFi（无凭据，或连续 3 次 15s 超时）→ 自动进入配网模式；
   开机时长按按钮（GPIO18）→ 强制进入配网模式（改 WiFi 时用）；
   运行中长按按钮（已有 `ButtonEvent::ReconfigureRequested` 钩子）→ 同上。
2. 配网模式：摆件开热点 `AICUBE-SETUP`（开放网络），屏幕复用 PG_WAIT 页
   显示「配网模式 / 连接热点 AICUBE-SETUP」提示。
3. 手机连热点 → 强制门户自动弹出配网页（Android/iOS 探测 URL 一律 302 到
   `192.168.4.1`）→ 扫描列表选 WiFi → 输密码 → 提交。
4. 固件把凭据写入 NVS（Preferences，ns=`aicube`）→ 回应成功页 → 重启。
5. 重启后用 NVS 凭据连接；NVS 没有 → 开机直接进配网模式（2026-07-19
   用户验证配网可用后，已删除 secrets.h 写死凭据及其兜底逻辑，配网是
   唯一配置入口）。
6. 配网模式空转 5 分钟无人提交 → 重启后重新开配网热点。

## 网页

配网页视觉基准：`docs/配网页面预览.html`（2026-07-19 用户已确认），与
`docs/sim_cube_preview.html` 同一套配色/质感。固件通过构建期脚本把该 HTML
生成为 `src/portal_page.h`（单一事实来源是 docs 文件，避免两处手工同步）。

接口：`GET /` 配网页；`GET /scan` 扫描 JSON `[{ssid,rssi,secure}]`（按信号
排序、去重、上限 15 条）；`POST /save` 表单 `ssid`+`pass` → 存 NVS 并重启。

## 非目标

- 不做 BLE 配网 / 微信小程序配网；
- 不做多套凭据记忆（NVS 只存一套，新的覆盖旧的）；
- 摆件屏幕不显示二维码（320×240 + 现有字库先用文字提示，后续再议）。
