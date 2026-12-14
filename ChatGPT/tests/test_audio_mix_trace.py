"""The temporary #202 probe must not replace any audio gain or sample."""
from pathlib import Path
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]


class AudioMixTraceTests(unittest.TestCase):
    def test_exact_native_call_targets(self):
        source = (ROOT / "audio_mix_trace.h").read_text()
        sites = re.search(r"static const uintptr_t sites\[\]=\{(.*?)\};", source, re.S).group(1)
        signature = re.search(r"static const BYTE expected\[\]\[5\]=\{(.*?)\};", source, re.S).group(1)
        addresses = [int(x, 16) for x in re.findall(r"0x([0-9a-f]+)u", sites)]
        calls = [bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]+)", group))
                 for group in re.findall(r"\{([^{}]+)\}", signature)]
        self.assertEqual(len(addresses), 9)
        self.assertEqual(len(calls), 9)
        self.assertEqual(len(set(addresses)), 9)
        self.assertEqual([a + 5 + struct.unpack("<i", c[1:])[0]
                          for a, c in zip(addresses, calls)],
                         [0x472490, 0x472490, 0x471D40] + [0x5042F0] * 6)
        self.assertTrue(all(c[0] == 0xE8 and len(c) == 5 for c in calls))

    def test_passthrough_and_log_gate(self):
        source = (ROOT / "audio_mix_trace.h").read_text()
        self.assertEqual(source.count("(code,pitch,left,right,param,coeff);"), 2)
        self.assertEqual(source.count("0x5042f0u)(slot,volume);"), 1)
        self.assertEqual(source.count("0x471d40u)(mask,left,right);"), 1)
        self.assertIn("if(debug_log_enabled)mix_trace_install(log_line);",
                      (ROOT / "spiderman2k1fix.c").read_text())
        self.assertIn("original calls restored", source)


if __name__ == "__main__":
    unittest.main()
