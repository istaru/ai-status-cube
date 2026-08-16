#pragma once

#include "pages/page_id.h"

// 「此刻该显示哪一页」的唯一裁决处。
//
// 在此之前这条优先级链是靠 main.cpp 里 if-else 的书写顺序隐式表达的，其中
// 「升级页压过等待页」还依赖一个 early return——改动 loop() 时很容易在不知情
// 的情况下把顺序碰坏，而且没有任何测试会发现。抽成一个纯函数是为了让顺序本身
// 变成可以断言的东西。
//
// 刻意只认 PageId 和两个布尔，不认 OtaPhase / ConnectionPhase：那两个枚举都住在
// 依赖 Arduino.h 的头文件里，认了就没法在主机端测。把「什么算升级中」「什么算
// 连接健康」留给各自的模块去判，这里只管排序。
//
// 不含配网：provisioningRun() 是个不返回的阻塞循环，自带一套 UI 驱动
//（见 network/wifi_provisioning.cpp），压根不经过 loop()，因此不参与仲裁。
// 刻意不给成员默认值：固件按 gnu++11 编译，带默认成员初始化器的结构体在那下面
// 不算聚合类型，`arbitratePage({a, b, c})` 会编不过。三个字段本来也都得显式给。
struct PageArbitration {
  bool otaActive;         // 升级中，或刚回滚失败还在交代原因
  bool connectionHealthy;
  PageId browsingPage;    // 临时浏览/自动展示已经决出的页
};

// 优先级：升级页 > 等待页 > 浏览/自动展示决出的页。
//
// 升级页排在等待页前面是有意的：下载中途采集器掉线（ConnectionPhase 转为不健康）
// 是常事，但那几十秒里唯一该看到的就是进度和「别拔电」，不能被一张失联页顶掉。
PageId arbitratePage(const PageArbitration &in);
