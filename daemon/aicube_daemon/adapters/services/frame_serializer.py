# 适配器：状态帧序列化（Frame Serializer）
# 把帧 dict 编成一行 JSON 字节（换行分隔），供 TCP 推送驱动写给摆件。
# 「推什么」是用例的事，「怎么编码上线」是这里的事。

import json


def to_line(frame: dict) -> bytes:
    return (json.dumps(frame, ensure_ascii=False) + "\n").encode("utf-8")
