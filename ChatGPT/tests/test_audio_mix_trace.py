"""Scope and native-call checks for the temporary #202 positional-loop trial."""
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
        self.assertEqual(len(addresses), 11)
        self.assertEqual(len(calls), 11)
        self.assertEqual(len(set(addresses)), 11)
        self.assertEqual([a + 5 + struct.unpack("<i", c[1:])[0]
                          for a, c in zip(addresses, calls)],
                         [0x472490, 0x472490, 0x471D40] + [0x5042F0] * 6 + [0x4E6D90] * 2)
        self.assertTrue(all(c[0] == 0xE8 and len(c) == 5 for c in calls))

    def test_combined_trial_independent_switches(self):
        source = (ROOT / "audio_mix_trace.h").read_text()
        self.assertIn("near_distance!=far_distance/8", source)
        self.assertIn("return far_distance/2;", source)
        self.assertIn("mix_trial_ready=!coefficient_original && lut_ready;", source)
        self.assertIn("SPIDERMAN2K1FIX_AUDIO_COEFFICIENT_ORIGINAL", source)
        self.assertIn("coefficient trial OFF (baseline switch)", source)
        self.assertIn("SPIDERMAN2K1FIX_AUDIO_DISTANCE_ORIGINAL", source)
        self.assertIn("0x4e6d90u)(position,near_distance,applied);", source)
        self.assertIn("0x471f4au,0x47204du", source)

    def test_scoped_trial_and_log_gate(self):
        source = (ROOT / "audio_mix_trace.h").read_text()
        self.assertEqual(source.count("(code,pitch,left,right,param,coeff);"), 2)
        self.assertEqual(source.count("0x5042f0u)(slot,applied);"), 1)
        self.assertIn("kind==MIX_TRIAL_MUTE", source)
        self.assertIn("(coeff!=1024u && coeff!=2048u)", source)
        self.assertIn("mix_trial_pending.code!=code", source)
        self.assertIn("owner->code!=code", source)
        self.assertIn("(packed>>16)!=coeff", source)
        self.assertIn("adjusted=((unsigned)gain*coeff)>>12;", source)
        self.assertIn("volume!=mix_trial_byte((adjusted*global)>>14)", source)
        self.assertIn("return mix_trial_byte(adjusted);", source)
        self.assertIn("if(kind==MIX_TRIAL_START)memset(owner,0,sizeof(*owner));", source)
        self.assertEqual(source.count("0x471d40u)(mask,left,right);"), 1)
        self.assertIn("if(debug_log_enabled)mix_trace_install(log_line);",
                      (ROOT / "spiderman2k1fix.c").read_text())
        self.assertIn("original calls restored", source)


if __name__ == "__main__":
    unittest.main()
