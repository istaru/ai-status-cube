// 本文件由 tools/gen_portal_page.py 于编译前自动生成，请勿手改——
// 改配网页去改 web/portal_preview.html（单一事实来源）。
#pragma once

static const char PORTAL_PAGE[] PROGMEM = R"AICUBE_HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>YOY（佑伊） · 配网</title>
<style>
  /* 配色/字体与 cube_preview.html 完全同源：暖纸色外壳 + 深色 LED 点阵屏。
     这个页面最终会嵌进固件、由摆件的配网热点（无外网）直接提供，
     因此零外部依赖：无网络字体、无 CDN、无图片，全部内联。 */
  :root {
    --bg: #efe8d8;
    --bg-2: #e3d8bf;
    --ink: #241f16;
    --ink-dim: #7d7361;
    --card: #fbf6ea;
    --line: #ddd0ac;
    --accent: #c9762f;
    --accent-ink: #fffaf0;
    --good: #33e07a;
    --amber: #ffb454;
    --danger: #ff4d5e;
    --ease-out: cubic-bezier(0.23, 1, 0.32, 1);
    --font-sans: "Segoe UI", ui-sans-serif, -apple-system, BlinkMacSystemFont, "PingFang SC", "Microsoft YaHei", sans-serif;
    --font-mono: ui-monospace, "Cascadia Mono", "Segoe UI Mono", Consolas, "SFMono-Regular", Menlo, monospace;
  }
  @media (prefers-color-scheme: dark) {
    :root {
      --bg: #171208;
      --bg-2: #201808;
      --ink: #ede4d0;
      --ink-dim: #948a72;
      --card: #211a0f;
      --line: #3b2f1c;
      --accent: #e08a45;
      --accent-ink: #171208;
    }
  }

  * { box-sizing: border-box; }
  body {
    margin: 0;
    min-height: 100vh;
    background:
      radial-gradient(900px 460px at 50% -8%, var(--bg-2), transparent),
      var(--bg);
    color: var(--ink);
    font-family: var(--font-sans);
    display: flex;
    justify-content: center;
    padding: 28px 16px 48px;
  }
  .wrap { width: 100%; max-width: 420px; display: flex; flex-direction: column; gap: 18px; }

  header { text-align: center; display: flex; flex-direction: column; gap: 6px; }
  .eyebrow {
    font-size: 11px; letter-spacing: .14em; text-transform: uppercase;
    color: var(--accent); font-weight: 700;
  }
  h1 { margin: 0; font-size: 20px; font-weight: 700; }
  .sub { margin: 0; color: var(--ink-dim); font-size: 12.5px; line-height: 1.6; }

  /* ---- 顶部迷你像素屏：与摆件屏幕同款质感（固定深色，不随主题变），
     机器人表情 + 呼吸的「等待配网」琥珀字，一眼认出是那台摆件 ---- */
  .mini-screen {
    border-radius: 10px;
    background:
      radial-gradient(circle, rgba(255,255,255,.055) 1px, transparent 1.3px) 0 0 / 4px 4px,
      radial-gradient(130% 100% at 50% 6%, #171a22, #030405 70%);
    box-shadow: 0 0 0 1px #000, inset 0 0 20px rgba(0,0,0,.65);
    font-family: var(--font-mono);
    color: #cfd8e6;
    padding: 14px 16px;
    display: flex; align-items: center; gap: 12px;
    position: relative; overflow: hidden;
  }
  .mini-screen::after {
    content: "";
    position: absolute; inset: 0;
    background: repeating-linear-gradient(to bottom, rgba(0,0,0,.12) 0 1px, transparent 1px 3px);
    pointer-events: none;
  }
  .ms-face {
    width: 44px; height: 44px; border-radius: 4px; flex: none;
    display: flex; align-items: center; justify-content: center;
    font-size: 15px; font-weight: 700; letter-spacing: -1px;
    background: #0e1118; color: var(--amber);
    border: 1px solid rgba(255,180,84,.5);
    text-shadow: 0 0 6px var(--amber), 0 0 14px rgba(255,180,84,.6);
    box-shadow: 0 0 10px -1px var(--amber);
  }
  .ms-text { display: flex; flex-direction: column; gap: 4px; }
  .ms-title {
    font-size: 14px; font-weight: 700; letter-spacing: .28em; color: var(--amber);
    text-shadow: 0 0 9px rgba(255,180,84,.7);
  }
  .ms-state { font-size: 10px; letter-spacing: .12em; color: #8891a1; }
  .ms-state .blink { color: var(--amber); animation: blink 1.1s steps(1) infinite; }
  @keyframes blink { 50% { opacity: .25; } }

  /* ---- 纸质卡片 ---- */
  .card {
    background: var(--card);
    border: 1px solid var(--line);
    border-radius: 14px;
    padding: 16px;
    display: flex; flex-direction: column; gap: 12px;
    box-shadow: 0 12px 28px -18px rgba(35,24,6,.35);
  }
  .card-head { display: flex; align-items: center; justify-content: space-between; }
  .card-label {
    font-size: 11px; letter-spacing: .1em; text-transform: uppercase;
    color: var(--ink-dim); font-weight: 700;
  }
  .rescan {
    font-family: var(--font-mono); font-size: 11px; font-weight: 700;
    padding: 5px 10px; cursor: pointer; border-radius: 6px;
    border: 1px solid var(--line); background: transparent; color: var(--ink);
    transition: border-color .12s ease, transform .12s ease;
  }
  .rescan:hover { border-color: var(--accent); }
  .rescan:active { transform: translateY(1px); }
  .rescan.spinning { color: var(--ink-dim); pointer-events: none; }

  /* ---- WiFi 列表：信号强度用摆件同款 LED 分段条 ---- */
  .net-list { display: flex; flex-direction: column; gap: 6px; min-height: 120px; }
  .net {
    display: flex; align-items: center; gap: 10px;
    padding: 10px 12px; border-radius: 9px; cursor: pointer;
    border: 1px solid var(--line); background: transparent;
    font-family: inherit; font-size: 14px; color: var(--ink); text-align: left;
    transition: border-color .12s ease, background .12s ease;
  }
  .net:hover { border-color: var(--accent); }
  .net.sel {
    border-color: var(--accent);
    background: color-mix(in srgb, var(--accent) 10%, transparent);
    box-shadow: inset 0 0 0 1px var(--accent);
  }
  .net-ssid { flex: 1; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; font-weight: 600; }
  .net-lock { flex: none; font-size: 11px; color: var(--ink-dim); }
  .led-bar { display: flex; gap: 2px; flex: none; }
  .led-bar i {
    width: 4.5px; height: 10px; border-radius: 1px; display: block;
    background: color-mix(in srgb, var(--ink) 12%, transparent);
  }
  .led-bar i.on { background: var(--good); box-shadow: 0 0 5px var(--good); }
  .led-bar.weak i.on { background: var(--amber); box-shadow: 0 0 5px var(--amber); }
  .net-empty {
    display: flex; align-items: center; justify-content: center; min-height: 120px;
    color: var(--ink-dim); font-size: 12.5px; font-family: var(--font-mono);
  }

  /* ---- 密码输入 ---- */
  .field { display: flex; flex-direction: column; gap: 6px; }
  .field label { font-size: 11px; letter-spacing: .1em; text-transform: uppercase; color: var(--ink-dim); font-weight: 700; }
  .pw-row { display: flex; gap: 6px; }
  .pw-row input {
    flex: 1; min-width: 0; font-family: var(--font-mono); font-size: 15px;
    padding: 10px 12px; border-radius: 9px;
    border: 1px solid var(--line); background: var(--bg); color: var(--ink);
    outline: none; transition: border-color .12s ease;
  }
  .pw-row input:focus { border-color: var(--accent); }
  .pw-row .eye {
    flex: none; width: 44px; cursor: pointer; border-radius: 9px;
    border: 1px solid var(--line); background: transparent; font-size: 15px;
    color: var(--ink-dim);
  }
  .pw-row .eye:hover { border-color: var(--accent); }

  .submit {
    font-family: inherit; font-size: 15px; font-weight: 700; letter-spacing: .06em;
    padding: 12px; cursor: pointer; border-radius: 10px; border: none;
    background: var(--accent); color: var(--accent-ink);
    transition: filter .12s ease, transform .12s ease;
  }
  .submit:hover { filter: brightness(1.06); }
  .submit:active { transform: translateY(1px); }
  .submit:disabled { opacity: .45; cursor: default; transform: none; filter: none; }

  /* ---- 提交后的状态屏：复用迷你像素屏质感 ---- */
  .status {
    display: none;
    opacity: 0;
    transform: scale(.97);
    transition: opacity 200ms var(--ease-out), transform 200ms var(--ease-out), display 0s allow-discrete;
    border-radius: 10px; flex-direction: column; align-items: center; gap: 8px;
    background:
      radial-gradient(circle, rgba(255,255,255,.055) 1px, transparent 1.3px) 0 0 / 4px 4px,
      radial-gradient(130% 100% at 50% 6%, #171a22, #030405 70%);
    box-shadow: 0 0 0 1px #000, inset 0 0 20px rgba(0,0,0,.65);
    font-family: var(--font-mono); color: #cfd8e6;
    padding: 18px 16px; text-align: center;
  }
  .status.show { display: flex; opacity: 1; transform: scale(1); }
  @starting-style {
    .status.show { opacity: 0; transform: scale(.97); }
  }
  .st-face { font-size: 20px; font-weight: 700; color: var(--good); text-shadow: 0 0 8px var(--good); }
  .st-face.err { color: var(--danger); text-shadow: 0 0 8px var(--danger); }
  .st-msg { font-size: 12.5px; line-height: 1.7; }
  .st-msg b { color: var(--amber); font-weight: 700; }

  footer { color: var(--ink-dim); font-size: 11px; text-align: center; line-height: 1.7; }
  code { font-family: var(--font-mono); background: var(--card); border: 1px solid var(--line); border-radius: 4px; padding: 0 4px; font-size: 10.5px; }

  @media (prefers-reduced-motion: reduce) {
    .ms-state .blink { animation: none; }
    .status { transition: opacity 200ms ease, display 0s allow-discrete; transform: none; }
    .status.show { transform: none; }
  }
</style>
</head>
<body>

<div class="wrap">
  <header>
    <p class="eyebrow">YOY · 佑伊 · 配网</p>
    <h1>把摆件连上你的 WiFi</h1>
    <p class="sub">选择下方扫描到的网络，输入密码提交；摆件会自动重启并连接，之后这个热点就会消失。</p>
  </header>

  <div class="mini-screen" aria-hidden="true">
    <span class="ms-face" id="msFace">•_•?</span>
    <span class="ms-text">
      <span class="ms-title">YOY</span>
      <span class="ms-state">等待配网<span class="blink">▍</span></span>
    </span>
  </div>

  <form class="card" id="form">
    <div class="card-head">
      <span class="card-label">附近的 WiFi</span>
      <button type="button" class="rescan" id="rescan">↻ 重新扫描</button>
    </div>
    <div class="net-list" id="netList">
      <div class="net-empty" id="netEmpty">扫描中…</div>
    </div>

    <div class="field" id="pwField" hidden>
      <label for="pw">WiFi 密码</label>
      <div class="pw-row">
        <input id="pw" type="password" autocomplete="off" autocapitalize="off" placeholder="输入密码">
        <button type="button" class="eye" id="eye" aria-label="显示/隐藏密码">👁</button>
      </div>
    </div>

    <button type="submit" class="submit" id="submit" disabled>连接</button>

    <div class="status" id="status">
      <span class="st-face" id="stFace">◕‿◕</span>
      <span class="st-msg" id="stMsg"></span>
    </div>
  </form>

  <footer>
    连不上时摆件会在约 1 分钟后重新打开热点 <code>YOY-SETUP</code>，
    重新连接热点即可再次进入本页面修改。
  </footer>
</div>

<script>
  // 真机上由固件提供两个接口：GET /scan 返回扫描结果 JSON，POST /save 保存并重启。
  // 本地预览打开时 fetch 会失败，自动退回下面这份演示数据，交互流程完全一致。
  var MOCK = [
    { ssid: "Julian's iPhone14", rssi: -48, secure: true },
    { ssid: 'CMCC-5G-Home', rssi: -60, secure: true },
    { ssid: 'TP-LINK_8F2A', rssi: -71, secure: true },
    { ssid: 'ChinaNet-kx3w', rssi: -80, secure: true },
    { ssid: '访客网络', rssi: -85, secure: false }
  ];

  var netList = document.getElementById('netList');
  var pwField = document.getElementById('pwField');
  var pw = document.getElementById('pw');
  var submit = document.getElementById('submit');
  var status_ = document.getElementById('status');
  var stFace = document.getElementById('stFace');
  var stMsg = document.getElementById('stMsg');
  var rescan = document.getElementById('rescan');
  var msFace = document.getElementById('msFace');
  var selected = null;
  var previewMode = false;

  // rssi → 4 格信号条：≥-55 满格，每差 10dB 少一格，最少 1 格；≤2 格算弱信号（琥珀色）
  function signalBar(rssi) {
    var n = rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;
    var bar = '<span class="led-bar' + (n <= 2 ? ' weak' : '') + '">';
    for (var i = 0; i < 4; i++) bar += '<i class="' + (i < n ? 'on' : '') + '"></i>';
    return bar + '</span>';
  }

  function render(nets) {
    netList.innerHTML = '';
    if (!nets.length) {
      netList.innerHTML = '<div class="net-empty">没扫到网络，试试重新扫描</div>';
      return;
    }
    nets.forEach(function (n) {
      var b = document.createElement('button');
      b.type = 'button';
      b.className = 'net';
      b.innerHTML = '<span class="net-ssid"></span>' +
        (n.secure ? '<span class="net-lock">🔒</span>' : '') + signalBar(n.rssi);
      b.querySelector('.net-ssid').textContent = n.ssid;
      b.addEventListener('click', function () { select(n, b); });
      netList.appendChild(b);
    });
  }

  function select(n, el) {
    selected = n;
    netList.querySelectorAll('.net').forEach(function (x) { x.classList.remove('sel'); });
    el.classList.add('sel');
    pwField.hidden = !n.secure;
    submit.disabled = false;
    submit.textContent = '连接「' + n.ssid + '」';
    if (n.secure) pw.focus();
  }

  function scan() {
    selected = null;
    submit.disabled = true;
    submit.textContent = '连接';
    pwField.hidden = true;
    netList.innerHTML = '<div class="net-empty">扫描中…</div>';
    rescan.classList.add('spinning');
    fetch('/scan').then(function (r) { return r.json(); })
      .then(function (nets) { render(nets); })
      .catch(function () {
        previewMode = true;
        setTimeout(function () { render(MOCK); }, 600); // 本地预览：模拟扫描耗时
      })
      .finally(function () { rescan.classList.remove('spinning'); });
  }

  rescan.addEventListener('click', scan);

  document.getElementById('eye').addEventListener('click', function () {
    pw.type = pw.type === 'password' ? 'text' : 'password';
  });

  document.getElementById('form').addEventListener('submit', function (e) {
    e.preventDefault();
    if (!selected) return;
    submit.disabled = true;
    submit.textContent = '正在保存…';
    stFace.className = 'st-face';
    stFace.textContent = '•‿•';
    stMsg.innerHTML = '已保存 <b></b>，摆件正在重启并连接…<br>热点即将消失，请把手机连回你自己的 WiFi。';
    stMsg.querySelector('b').textContent = selected.ssid;

    var body = 'ssid=' + encodeURIComponent(selected.ssid) +
               '&pass=' + encodeURIComponent(pw.value || '');
    var req = previewMode
      ? new Promise(function (res) { setTimeout(res, 800); }) // 本地预览：模拟提交
      : fetch('/save', { method: 'POST',
          headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: body });
    req.then(function () {
      status_.classList.add('show');
      stFace.textContent = '◕‿◕';
      msFace.textContent = '◕‿◕';
      submit.textContent = '已提交';
    }).catch(function () {
      status_.classList.add('show');
      stFace.className = 'st-face err';
      stFace.textContent = '>_<';
      stMsg.textContent = '提交失败了，请重试一次。';
      submit.disabled = false;
      submit.textContent = '重新连接';
    });
  });

  scan();
</script>
</body>
</html>
)AICUBE_HTML";
