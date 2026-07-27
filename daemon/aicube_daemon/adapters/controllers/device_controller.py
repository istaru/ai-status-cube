# 适配器：设备上报控制器（Device Report Controller）
# 摆件开机/升级结果上报的呈现。现有 TCP 是单向的（daemon → 摆件），没有这条
# 上行就无法知道升级到底成没成、或者是不是悄悄回滚了。

class DeviceReportController:
    def report(self, payload: dict, peer: str):
        sha = (payload.get("sha256") or "")[:12] or "?"
        version = payload.get("version") or "?"
        if payload.get("rolled_back"):
            print(f"[ota] 摆件 {peer} 回滚了：新固件没通过健康检查，"
                  f"当前停在 {version} ({sha})")
        elif payload.get("just_upgraded"):
            print(f"[ota] 摆件 {peer} 已升级到 {version} ({sha})")
        else:
            print(f"[ota] 摆件 {peer} 上线，当前 {version} ({sha})")
        if payload.get("blacklisted"):
            print(f"[ota] 摆件 {peer} 已拉黑固件 {payload['blacklisted'][:12]}，"
                  f"发布新一版即可恢复升级")
