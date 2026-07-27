# 驱动：UDP 发现广播（UDP Beacon）
# 每 2 秒向局域网广播 "AICUBE1 tcp=<port>"，摆件据此自动发现 daemon。

import socket
import threading
import time

from ... import config


def start_beacon():
    msg = f"{config.UDP_BEACON_MAGIC} tcp={config.TCP_PUSH_PORT}".encode()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)

    def loop():
        while True:
            try:
                sock.sendto(msg, ("255.255.255.255", config.UDP_BEACON_PORT))
            except OSError:
                pass
            time.sleep(config.UDP_BEACON_INTERVAL)

    threading.Thread(target=loop, daemon=True, name="udp-beacon").start()
