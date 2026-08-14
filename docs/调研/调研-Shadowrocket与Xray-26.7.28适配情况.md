# Shadowrocket 与 Xray-core v26.7.28 适配情况调研

## 结论

截至 **2026-08-13**，没有 Shadowrocket 官方一手材料证明其：

- 内置 Xray-core；
- 内置或适配 Xray-core `v26.7.28`；
- 支持替换或自定义代理内核。

因此，当前最准确的结论是：**无法确认 Shadowrocket 已适配 Xray-core v26.7.28**。这不是对其二进制内部实现的否定：Shadowrocket 未公开源码或内核版本清单，公开资料只能证明“官方没有公开声明”，不能证明二进制内部绝对不包含相关代码。

## 版本与时间核对

### Xray-core v26.7.28

Xray-core 官方 GitHub API 将 `v26.7.28` 记录为一个正式 tag 对应的 release：

- `tag_name`：`v26.7.28`
- `name`：`Xray-core v26.7.28`
- `published_at`：`2026-07-28T08:00:45Z`
- GitHub release 页面标记为 `Pre-release`
- release body 为空，没有可引用的官方变更说明正文

官方 tag 对应的源码也直接定义了版本号：`Version_x = 26`、`Version_y = 7`、`Version_z = 28`，版本函数返回 `26.7.28`。

### Shadowrocket

Apple 官方 App Store Lookup API 当前记录的 Shadowrocket 信息为：

- 版本：`2.2.90`
- `currentVersionReleaseDate`：`2026-07-07T21:12:37Z`
- 更新说明涉及 Tailscale、MASQUE，以及 Mux、XHTTP、Chain Sockets 的连接管理优化
- 公开描述包含：`Support kcptun, cloak, gost, v2ray plugins.`

Shadowrocket App Store 公开版本日期早于 Xray-core `v26.7.28` 的官方发布时间；但仅凭日期不能断言 Shadowrocket 的后续内部代码一定没有包含该版本或相关功能，因为应用可能通过其他方式更新、内置不同代码或没有公开内核版本信息。

## 官方公开材料是否声明适配

### App Store 元数据

在 Apple 官方 Lookup API 返回的版本、更新说明和应用描述中，没有检索到以下内容：

- `Xray`
- `Xray-core`
- `26.7.28`
- 内置内核版本号
- 可替换或自定义内核的声明

其中 `v2ray plugins` 只是插件支持描述，**不能等同于内置 Xray-core，也不能证明可以替换代理内核**。

### Shadowrocket 官方网站与官方 Telegram

Shadowrocket 官方网站只将其描述为：`Rule based proxy utility client for iPhone/iPad/Apple TV.`，并链接到 App Store；公开页面没有 Xray 或内核版本信息。

官方 Telegram 公开频道说明 Shadowrocket 仅支持 Apple 平台，下载链接指向 App Store；公开内容也没有声明 Xray、Xray-core 版本或自定义内核支持。

## 证据边界

- Xray-core `v26.7.28` 的 tag、release、commit 和源码版本定义来自 Xray-core 官方 GitHub/API，证据强度高。
- Shadowrocket 的版本号、发布日期、更新说明和应用描述来自 Apple 官方 App Store Lookup API，证据强度高。
- Shadowrocket 官方网站和官方 Telegram 公开内容没有相关声明，只能支持“未公开提及”，不能证明应用内部绝对没有 Xray。
- 未发现 Shadowrocket 官方公开源码仓库；GitHub 上的第三方规则、教程和 IPA 项目不能作为官方适配证据。

## 判断

如果问题是“能否据官方资料确认 Shadowrocket 已适配 Xray-core v26.7.28”，答案是：**不能确认，当前应按未获官方确认处理**。

如果需要实际确认二进制是否使用该内核，还需要 Shadowrocket 官方发布说明、开发者明确回复，或在获得授权的前提下对具体版本进行本地二进制/运行行为核验；公开 App Store 元数据本身无法完成这一判断。

## 来源

- [Apple App Store Lookup API：Shadowrocket](https://itunes.apple.com/lookup?id=932747118&country=us)
- [Shadowrocket App Store 页面](https://apps.apple.com/us/app/shadowrocket/id932747118)
- [Shadowrocket 官方网站](https://shadowlaunch.com/)
- [Shadowrocket 官方 Telegram 频道](https://t.me/ShadowrocketApp)
- [Xray-core 官方 release：v26.7.28](https://github.com/XTLS/Xray-core/releases/tag/v26.7.28)
- [Xray-core 官方 release API：v26.7.28](https://api.github.com/repos/XTLS/Xray-core/releases/tags/v26.7.28)
- [Xray-core 官方 tag API](https://api.github.com/repos/XTLS/Xray-core/tags)
- [Xray-core 官方 commit：v26.7.28](https://api.github.com/repos/XTLS/Xray-core/commits/5ca6f4b7d4dc20a881d4330e498892697627ec0c)
- [Xray-core 官方源码：core/core.go（v26.7.28）](https://github.com/XTLS/Xray-core/blob/v26.7.28/core/core.go)
- [Xray-core 官方源码 API：core/core.go（v26.7.28）](https://api.github.com/repos/XTLS/Xray-core/contents/core/core.go?ref=v26.7.28)
- [Xray-core 官方 tag 前提交列表](https://api.github.com/repos/XTLS/Xray-core/commits?sha=v26.7.28&per_page=8)
