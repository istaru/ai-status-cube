#!/usr/bin/env python3
"""固定喇叭诊断音的时长回归测试。"""

import unittest

import generate_speaker_test as generator


class SpeakerTestDurationTest(unittest.TestCase):
    def test_音频总长三十秒_前后静音另计(self):
        samples = generator.generate()
        active = [index for index, sample in enumerate(samples)
                  if abs(sample) > 100]

        self.assertEqual(len(samples), generator.SAMPLE_RATE * 30)
        # 离散采样的首尾最多差一个采样点，按 29.49 秒作为采样容差。
        self.assertGreaterEqual(
            (active[-1] - active[0] + 1) / generator.SAMPLE_RATE, 29.49)


if __name__ == "__main__":
    unittest.main()
