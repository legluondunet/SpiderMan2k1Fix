"""Source-level checks for the debug switch and permanent virtual hooks."""
from pathlib import Path
import configparser

ROOT = Path(__file__).resolve().parents[2]
example = (ROOT / 'ChatGPT/tests/fixtures/SpiderMan2k1Fix.generated-example.ini').read_text()
virtual = (ROOT / 'virtual_spidey_cfg.c').read_text()
core = (ROOT / 'spiderman2k1fix.c').read_text()
proxy = (ROOT / 'winmm_proxy.c').read_text()
source_ini = (ROOT / 'ChatGPT/tests/fixtures/SpiderMan2k1Fix.ini').read_text()


def test_debug_example_and_exact_display_help():
    parser = configparser.ConfigParser(interpolation=None)
    parser.read_string(example)
    assert parser['Debug']['Log'] == '0'
    assert 'Resolution=' not in example
    assert 'AspectRatio=Auto\n' in example
    assert 'FPSLimit=30\n' in example
    assert '[Debug]\\r\\n' in virtual
    assert 'Log=0\\r\\n' in virtual
    assert 'VirtualSpideyCfg=' not in example
    assert 'BootstrapGameConfig=' not in example
    assert 'VirtualSpideyCfg=' not in source_ini
    assert 'BootstrapGameConfig=' not in source_ini


def test_logging_is_gated_in_both_dlls():
    assert 'GetPrivateProfileIntA("Debug","Log",0,path)==1' in core
    assert 'if(!debug_log_enabled)return;' in core
    assert 'GetPrivateProfileIntA("Debug","Log",0,ini)!=1' in proxy
    assert 'SpiderMan2k1Fix-proxy.log' not in proxy
    assert 'spider_path_log_a(path,sizeof(path))' in proxy
    assert 'debug_log_load_setting();' in core


def test_virtual_cfg_and_bootstrap_always_attempted_but_guarded():
    assert 'SpiderCfg_Install(ini_path,log_line);' in core
    assert 'GetPrivateProfileIntA("GameConfig","VirtualSpideyCfg"' not in core
    assert 'GetPrivateProfileIntA("GameConfig","BootstrapGameConfig"' not in virtual
    assert 'bootstrap_enabled' not in virtual
    assert 'if(!ready || !image ||' in virtual
    assert 'memcmp(image+' in virtual


def test_script_wait_cadence_is_builtin_without_ini_switch():
    assert "ScriptWaitCadenceTrial=" not in example
    assert "ScriptWaitCadenceTrial=" not in source_ini
    assert "ScriptWaitCadenceTrial=" not in virtual
    assert '"ScriptWaitCadenceTrial"' not in core
    # Both functional wait corrections use the validated limiter cap, not
    # a separate raw INI read or a 30-FPS-only boolean.
    timing = (ROOT / 'fps_timing_trace.h').read_text()
    assert core.count('SpiderFPSTiming_Init(') == 1
    init_call = core.split('SpiderFPSTiming_Init(', 1)[1].split(');', 1)[0]
    assert init_call.rstrip().endswith('(unsigned)fps,log_line')
    assert core.index('number>=0 && number<=240') < core.index('SpiderFPSTiming_Init(')
    assert 'int script_trial=spider_effect_wait_requested(fps_cap);' in timing
    assert 'fps_timing_script_trial=script_trial;' in timing
    assert 'fps_timing_script_cap=fps_cap;' in timing
