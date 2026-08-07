# 交接记录：中文唤醒词训练（2026-08-07）

> 本文件是「关机走人、下次接着干」的交接快照。任务完成后删除或归档本文件。

## 一、当前在做什么

训练正式中文唤醒词，替换固件里的过渡模型 Okay Nabu。
完整方案见 docs/技术方案/技术方案-中文唤醒词训练指南.md，
先训「你好佑伊」，再训对比变体「佑伊佑伊」，真机对比后定正式词。

训练在 **Google Colab**（官方 microWakeWord basic_training_notebook）里进行，
由本机 playwright-mcp 驱动的浏览器操作。已复制并改名为
`microWakeWord-你好佑伊训练.ipynb`：
https://colab.research.google.com/drive/165i0fgbQg5nYhzmCTcI2dRTZgVwmF9Cu

## 二、已完成的

- 2026-08-07 续跑（本次会话）：
  - 运行时仍连接（GPU，磁盘 53.54 GB 已用，/content 数据完好）。
  - 单元格 5（定义 clips / augmenter / negative_clips）已执行成功
    （执行号 [15]，约 7 秒，无输出属正常）。
  - 单元格 7 第一次执行失败：`SyntaxError: invalid non-printable character
    U+00A0`，原版 notebook 代码里混入了 505 个不换行空格。已在云端编辑器
    里全部替换为普通空格并确认清零（**注意：单元格 8~11 可能也有同样问题，
    执行前先用同样方法清理**：`v.replace(/ /g, ' ')`）。
  - 单元格 7 第二次执行失败：跑到约 830 条时抛
    `LibsndfileError: Error opening 'generated_samples/2001.wav':
    Format not recognised.` —— 正样本里有损坏的 wav（至少 2001.wav，
    可能还有更多）。**下次必须先扫描并清除坏文件再重跑单元格 7**，
    扫描修复脚本见「三、未完成」第 3 项。
- 2026-08-07 续跑进展：
  - 用户已确认三个音色（huayan / chaowen / xiao_ya）发音全部正确，三音色全部放行。
  - 正样本补齐完成：`generated_samples/` 共 6002 条 wav（huayan 2002 + chaowen
    2000 + xiao_ya 2000），云端已打包 `nihaoyouyi_positive_v2_20260807.tar.gz`
    （165.7 MB，4000 个文件），已下载到项目根目录并核对 SHA-256 一致：
    `ea3f55aefc1d2ab8c31ce7e00257d4f9fbeb1558ce6b036ccbb394ca034daf88`。
  - Colab 已 `pip install datasets==3.6.0` 并重启会话（降级生效，磁盘文件保留），
    重启后确认 `datasets 3.6.0`、`generated_samples` 6002 条、
    `negative_similar` 四组各 1002 条均在。
  - 云端笔记本完整副本已下载到本机
    `.playwright-mcp/microWakeWord-你好佑伊训练.ipynb`（单元格结构以此为准）。
  - 单元格 4（下载 mit_rirs / audioset / fma 增强音频）正在执行；mit_rirs 已有，
    缺 audioset 与 fma，会重新下载，耗时较长。
  - 单元格 4 踩坑修复：mit_rirs / audioset 空目录触发了 `os.path.exists` 跳过逻辑，
    已删除空目录重跑；mit_rirs 270 条、fma_16k 210 条已完成。
    agkphysics/AudioSet 仓库已把 tar 改为 parquet 分片，bal_train09.tar 404，
    且 datasets 3.6.0 读不了新 parquet 的 List 元数据；改用在单元格 13（临时
    scratch）里 pyarrow + soundfile 解码 bal_train 前几个分片到 audioset_16k，
    每个分片 500 条，目标 3000 条。单元格 4 源码已同步改为 parquet 方案（重跑幂等）。
- 代码审查与修复已提交并推送到 GitHub（HEAD = d2a57b8），含：
  状态帧清空唤醒提示、录音静音截断、daemon 用例层 PcmClip 重构、
  /audio 负数 chunk 修复、IDF 5.5 升级。
- 训练指南文档已写好（未提交）：docs/技术方案/技术方案-中文唤醒词训练指南.md。
- 开发计划加了一行指向训练指南（未提交）：docs/产品/开发计划-语音.md。
- 全局规则已写明：验证只在 macOS 做，Windows 不跑构建/测试/烧录。
- 已恢复旧 T4 运行时并从 IPython 历史核清实际进度：
  - 已生成 `huayan` 正样本 2002 条；
  - 已生成四组易混负样本，每组 1002 条（共 4008 条），也只来自 `huayan`；
  - `chaowen`、`xiao_ya` 起初因缺少 `g2pw` 等依赖失败，修复后各成功试生成
    3 条，但尚未放量；不能把当前状态算成三音色完成。
- 三个音色的试听文件已下载并播放：`wake-sample-0.wav`、
  `wake-sample-chaowen.wav`、`wake-sample-xiaoya.wav`，正在等用户确认发音。
- 不可重建的样本已拆成五个归档下载到项目根目录，并逐个核对 SHA-256：
  - `nihaoyouyi_positive_20260807.tar.gz`：2002 条，SHA-256
    `6c22cc37358025da5b96c4382681ee5ccf12b18ae3e8fc698e67575335b97d6b`；
  - `negative_youyige_20260807.tar.gz`：1002 条，SHA-256
    `d59eab3806ae3df6227a0219e228347d748cebb8b46ee111f368b0afc2b14a95`；
  - `negative_niyouyuyi_20260807.tar.gz`：1002 条，SHA-256
    `fd75120332ea10812ee0d061951d99c0655d2ad1a650cc64ae83111c4dbe3eda`；
  - `negative_nihaoyouyi_homophone_20260807.tar.gz`：1002 条，SHA-256
    `26ef8317a5518f177db6308e8edad583f6d9f72deab82041de5830e3eb3713d7`；
  - `negative_youyou_20260807.tar.gz`：1002 条，SHA-256
    `e2f58b51ef38ee1464e936685b458993e3bfc2e999b197aa27ddc449f89ead4e`。
- 云端副本已保存以下修改，但尚未执行：中文 ONNX 三音色试听、只补
  `chaowen` / `xiao_ya` 各 2000 条、易混负样本递归读取、负样本特征生成、
  YAML 以 `truth=False` 接入硬负样本。

## 三、未完成 / 下次要做的

1. ~~单元格 4（下载增强音频）~~：已完成（mit_rirs / fma_16k / audioset_16k 3000 条）。
2. ~~单元格 5（定义增强器）~~：已完成（[15]，7 秒）。
3. **先修复坏 wav，再重跑单元格 7**：`generated_samples/2001.wav` 损坏
   （可能不止一个）。在临时 scratch 单元格（单元格 13）跑下面的扫描脚本，
   列出并删除所有 soundfile 读不了的 wav；删完直接重跑单元格 5（重建 clips，
   秒级）再跑单元格 7。注意：删除文件会让正样本变少，若删得多需评估是否
   补生成（补生成方法见训练指南）。

   ```python
   import soundfile as sf, glob, os
   bad = []
   for p in sorted(glob.glob('generated_samples/*.wav')):
       try:
           info = sf.info(p)
           if info.frames == 0:
               bad.append(p)
       except Exception:
           bad.append(p)
   print('bad files:', bad)
   for p in bad:
       os.remove(p)
   print('removed', len(bad))
   ```

   单元格 7 产出 `generated_augmented_features` 与 `generated_negative_features`，
   耗时 1~2 小时，需轮询。
4. **跑单元格 8**：下载 negative_datasets 预生成特征（dinner_party / speech /
   no_speech 等，数 GB）。
5. **跑单元格 9** 写 training_parameters.yaml，然后**跑单元格 10 训练**看指标：
   FA/h < 1、测试集准确率 ≥ 95%，不达标按指南第五节调参。
6. **跑单元格 11 下载 nihaoyouyi.tflite**，再同样流程训 youyiyouyi.tflite。
7. **替换进固件**：按指南第六节改 firmware/tools/fetch_wake_model.py、
   voice_wake_model.cpp 三处、检查 tensor arena。
8. **验证回 macOS**：编译烧录、真机验收（指南第七节清单）都在 Mac 上做。
9. **收尾**：更新 开发计划-语音.md 进度段；提交训练指南文档和模型文件
   （firmware/models/）到 GitHub；删除本交接文件和根目录的
   Colab 截图、orig_cell4_augment_download.py、wake-sample-0.wav 等临时文件。

## 四、注意

- 当前工作区有未提交改动和约 238 MiB 的五份样本归档，开始前先
  `git status` 确认。归档是训练中间产物，未决定是否纳入 Git。
- Colab 免费版会话有时长限制，中间产物建议存 Google Drive，避免重跑。
- 本轮尝试挂载 Drive 时出现可修改/删除整个云盘的新增授权，已取消；没有代用户
  授权。当前使用本地拆分归档保存样本。
- 不要在 Windows 本机跑任何构建/测试/烧录。

## 五、建议技能

- `mattpocock-skills:diagnosing-bugs`：Colab 生成、特征转换或训练指标出现异常时，
  用诊断循环定位，不要直接重跑全部步骤。
- `mattpocock-skills:research`：需要核对 Piper 中文音色、microWakeWord 参数或
  上游 notebook 行为时，查高可信原始资料并记录结论。
- `writing-for-agents`：只有再次修改 `AGENTS.md` / `CLAUDE.md` 时才使用；本轮已
  在 `AGENTS.md` 记录 PowerShell 批量对象先收集再管道化的教训。
- 浏览器相关操作继续统一使用 `playwright-mcp`；验证构建、烧录和真机验收继续放回
  macOS。

## 六、下一次会话入口

**用户 2 小时后换一台电脑继续**（Windows → 另一台机器）。下一次会话：

1. 在新机器上 `git pull` 拿到本文件；浏览器登录同一 Google 账号打开 Colab
   笔记本（URL 见「一」），确认运行时仍连接（若已断开重连，磁盘文件可能
   被清空，需要先用单元格 13 检查 `generated_samples` 等目录是否还在；
   不在了就从本地归档上传恢复，归档 SHA-256 见「二」）。
2. 从「三、未完成」第 3 项开始：先用 scratch 单元格扫描删除坏 wav
   （脚本已备好），再重跑单元格 5、单元格 7，然后依次 8、9、10。
3. 不要重跑单元格 2、3（会重复生成样本），不要删除六份归档；每次新增
   样本都用新时间戳归档并记录 SHA-256。
4. 训练完成后再进入模型下载、固件替换和 macOS 真机验收，最后才删除
   本文件及临时资产。

浏览器操作技巧（新机器同样适用）：列单元格用
`document.querySelectorAll('[aria-label^="单元格"][aria-label*="代码单元格"]')`；
改代码用 `window.monaco.editor.getEditors()` 找到对应编辑器后 `ed.setValue()`，
**不要用粘贴**；运行先 `ed.focus()` 再按 `Control+Enter`；编辑器未实例化时先
`cell.querySelector('code').click()`；输出从
`browser_snapshot target='[aria-label="单元格 N 的输出"]'` 读。
