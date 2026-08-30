#!/usr/bin/env python3
# 构建期生成配网页头文件：web/portal_preview.html → main/portal_page.h
# 单一事实来源是 web/portal_preview.html（浏览器可直接预览的那份，见 CLAUDE.md
# 「UI 预览同步」约定）；固件里的副本由本脚本在每次编译前自动生成，禁止手改。
#
# 用法：gen_portal_page.py <src_html> <dst_header>
# 与 firmware/tools/gen_portal_page.py 输出格式逐字一致，只是改成独立 CLI，
# 供 ESP-IDF 的 CMake 调用（那边是 PlatformIO 的 extra_scripts 形态）。
import os
import sys

GUARD = "AICUBE_HTML"


def main(argv):
    if len(argv) != 3:
        sys.stderr.write("用法：gen_portal_page.py <src_html> <dst_header>\n")
        return 2

    src_html, dst_header = argv[1], argv[2]
    with open(src_html, "r", encoding="utf-8") as f:
        html = f.read()

    if ")" + GUARD + '"' in html:
        sys.stderr.write("配网页 HTML 中出现了原始字符串结束符，换一个 guard 名\n")
        return 1

    header = (
        "// 本文件由 tools/gen_portal_page.py 于编译前自动生成，请勿手改——\n"
        "// 改配网页去改 web/portal_preview.html（单一事实来源）。\n"
        "#pragma once\n\n"
        "static const char PORTAL_PAGE[] PROGMEM = R\"" + GUARD + "(" + html + ")" + GUARD + "\";\n"
    )

    old = None
    if os.path.exists(dst_header):
        with open(dst_header, "r", encoding="utf-8") as f:
            old = f.read()
    if old != header:
        os.makedirs(os.path.dirname(dst_header) or ".", exist_ok=True)
        with open(dst_header, "w", encoding="utf-8") as f:
            f.write(header)
        print("[gen_portal_page] 已重新生成 %s（%d 字节 HTML）" % (dst_header, len(html)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
