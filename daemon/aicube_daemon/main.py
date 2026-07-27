# 采集器入口的薄壳：真正的装配在 composition.run()（组合根）。
# 运行：python3 -m aicube_daemon  （在 daemon/ 目录下）

from .frameworks.dependencies import run

if __name__ == "__main__":
    run()
