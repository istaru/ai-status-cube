# 适配器：调用本机 whisper.cpp，把已落盘的 WAV 转成中文文本。

import subprocess
import shutil
from pathlib import Path

from ... import config
from ...use_cases.interfaces import SpeechRecognizer


class WhisperCppRecognizer(SpeechRecognizer):
    def __init__(self, command=None, model_path: Path = None,
                 language: str = None, timeout_seconds: float = None):
        self._command = command or config.WHISPER_CPP_COMMAND
        self._model_path = Path(model_path or config.WHISPER_MODEL_PATH)
        self._language = language or config.WHISPER_LANGUAGE
        self._timeout_seconds = timeout_seconds or config.WHISPER_TIMEOUT_SECONDS

    def transcribe(self, audio_path: Path) -> str:
        if not self._model_path.exists():
            print(f"[asr] 模型不存在，跳过识别：{self._model_path}")
            return ""
        executable = self._resolve_command()
        if executable is None:
            print(f"[asr] 未找到 whisper.cpp 命令：{self._command}")
            return ""
        command = [executable, "-m", str(self._model_path), "-f",
                   str(audio_path), "-l", self._language, "-nt", "-np"]
        try:
            result = subprocess.run(command, capture_output=True, text=True,
                                    timeout=self._timeout_seconds, check=False)
        except subprocess.TimeoutExpired:
            print(f"[asr] 识别超时：{audio_path.name}")
            return ""
        if result.returncode != 0:
            detail = (result.stderr or result.stdout).strip().replace("\n", " ")
            print(f"[asr] 识别失败：退出码={result.returncode}，原因={detail[:240]}")
            return ""
        text = " ".join(line.strip() for line in result.stdout.splitlines()
                        if line.strip())
        print(f"[asr] 识别结果：{text or '（空）'}")
        return text

    def _resolve_command(self):
        """兼容终端与 launchd：后者通常不会把 Homebrew 放进 PATH。"""
        if Path(self._command).is_absolute():
            return self._command if Path(self._command).exists() else None
        found = shutil.which(self._command)
        if found:
            return found
        for candidate in (Path("/opt/homebrew/bin") / self._command,
                          Path("/usr/local/bin") / self._command):
            if candidate.exists():
                return str(candidate)
        return None
