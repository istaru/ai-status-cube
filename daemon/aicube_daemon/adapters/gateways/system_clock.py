# 驱动：系统时钟（System Clock）
# 实现 Clock 端口。读系统时间与阻塞睡眠这类「外部世界」的事，隔在最外层，
# 内层用例只认 Clock 端口，因此可被测试用假时钟替换。

import datetime
import time

from ...use_cases.interfaces import Clock


class SystemClock(Clock):
    def now(self) -> float:
        return time.time()

    def now_dt(self):
        return datetime.datetime.now()

    def sleep(self, seconds: float) -> None:
        time.sleep(seconds)
