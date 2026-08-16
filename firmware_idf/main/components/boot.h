#pragma once
#include <lvgl.h>
#include <stdint.h>

// 定格期间每轮被问一次："可以收尾了吗？"返回 true 就结束定格、开始淡出。
// 由调用方（main.cpp）实现，boot 模块本身不认识网络。
using BootHoldFn = bool (*)();

// 开机动画（A11）：只有一个 YOY 字标，阻塞式播放。
// logoColor 同时作用于字色和辉光色。
//
// 缩放主戏跑完后进入「定格」——屏幕上只剩静止的字标，一个字都不加，
// 一直定到 until() 点头为止。开机等采集器首帧的那段时间就是被这里吃掉的，
// 所以正常开机流程再也见不到等待页（它只剩故障诊断用途）。
//   until == nullptr → 不等任何人，定格到 2600ms 就收尾（老的固定 3 秒行为，
//                      节日彩蛋补播走的就是这条：那时候数据早到了，没什么可等）
//   holdCapMs        → 定格封顶（自动画起点算起），到点强行淡出，避免永远挂着
void playBoot(uint16_t logoColor, BootHoldFn until = nullptr, uint32_t holdCapMs = 0);

// 上电时调用。设备没有 RTC，此刻多半还没拿到首帧，因此读 NVS 里
// "上次运行时见到的日期"：命中节日用节日色，否则纯白。
// 这条覆盖「节日当天重启」；当天第一次开机由 bootNoteDate 的补播覆盖。
// until / holdCapMs 语义同 playBoot。
void playBootFromLastSeenDate(BootHoldFn until = nullptr, uint32_t holdCapMs = 0);

// 每收到一帧 daemon 状态帧调用（每秒一帧）。month/day 为 0 表示帧里没有可用日期。
// - 日期与已记录的不同才写 NVS：日期一天才变一次，按秒写会磨穿 flash 扇区
// - 今天是彩蛋日且本次开机还没播过彩蛋版 → 当场补播一次彩蛋色开机动画
//   （会阻塞 loop 3 秒，期间收不到状态帧，这是已知且接受的代价）
void bootNoteDate(uint8_t month, uint8_t day);
