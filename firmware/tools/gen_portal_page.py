# 构建期生成配网页头文件：web/portal_preview.html → src/portal_page.h
# 单一事实来源是 docs 里的 HTML（浏览器可直接预览的那份，见 CONTEXT.md
# UI 预览同步约定）；固件里的副本由本脚本在每次编译前自动生成，禁止手改。
import os

Import("env")

project_dir = env["PROJECT_DIR"]
src_html = os.path.join(project_dir, "..", "web", "portal_preview.html")
dst_header = os.path.join(project_dir, "src", "portal_page.h")

with open(src_html, "r", encoding="utf-8") as f:
    html = f.read()

guard = "AICUBE_HTML"
if ")" + guard + '"' in html:
    raise SystemExit("配网页 HTML 中出现了原始字符串结束符，换一个 guard 名")

header = (
    "// 本文件由 tools/gen_portal_page.py 于编译前自动生成，请勿手改——\n"
    "// 改配网页去改 web/portal_preview.html（单一事实来源）。\n"
    "#pragma once\n\n"
    "static const char PORTAL_PAGE[] PROGMEM = R\"" + guard + "(" + html + ")" + guard + "\";\n"
)

old = None
if os.path.exists(dst_header):
    with open(dst_header, "r", encoding="utf-8") as f:
        old = f.read()
if old != header:
    with open(dst_header, "w", encoding="utf-8") as f:
        f.write(header)
    print("[gen_portal_page] 已重新生成 src/portal_page.h（%d 字节 HTML）" % len(html))
