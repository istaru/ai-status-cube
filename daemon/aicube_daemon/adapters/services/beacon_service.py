# 驱动：UDP 发现广播（UDP Beacon）
# 每 2 秒向局域网广播 "AICUBE1 tcp=<port>"，摆件据此自动发现 daemon。

import socket
import threading
import time


def start_beacon(magic, tcp_port, beacon_port, interval):
    msg = f"{magic} tcp={tcp_port}".encode()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)

    def loop():
        while True:
            try:
                sock.sendto(msg, ("255.255.255.255", beacon_port))
            except OSError:
                pass
            time.sleep(interval)

    threading.Thread(target=loop, daemon=True, name="udp-beacon").start()
