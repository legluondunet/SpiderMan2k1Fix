import importlib.util
import struct
from pathlib import Path
import pytest

TOOL = Path(__file__).resolve().parents[2] / "ChatGPT/tools/inspect_catch_venom_links.py"
spec = importlib.util.spec_from_file_location("links", TOOL)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def fixture():
    data = bytearray(mod.SIZE)
    struct.pack_into("<4sII", data, 0, b"_TRG", 0x10002, mod.NODES)
    offsets = [mod.TABLE_END+16*i for i in range(mod.NODES)]
    struct.pack_into(f"<{mod.NODES}I", data, 12, *offsets)
    struct.pack_into("<H", data, offsets[-1], 255)
    struct.pack_into("<H", data, offsets[4], 1)
    struct.pack_into("<H", data, offsets[191], 7)
    struct.pack_into("<HHHH", data, offsets[8], 6, 2, 4, 4)
    struct.pack_into("<HHH", data, offsets[9], 6, 1, 191)
    struct.pack_into("<HHH", data, offsets[10], 6, 20, 4)
    struct.pack_into("<HHHH", data, offsets[11], 6, 2, 4, 65535)
    return data, offsets


def test_incoming_deduplicated_and_malformed_excluded():
    data, offsets = fixture()
    report = mod.report(mod.parse(data))
    assert [n["node"] for n in report["targets"]["4"]["incoming"]] == [8]
    assert [n["node"] for n in report["targets"]["191"]["incoming"]] == [9]
    assert report["counts"]["malformed"] == 2


def test_refuse_bad_table_and_header():
    for offset, value in ((12, 0), (16, mod.TABLE_END),
                          (12, mod.TABLE_END+1), (12, mod.SIZE), (4, 0)):
        data, _ = fixture()
        struct.pack_into("<I", data, offset, value)
        with pytest.raises(ValueError):
            mod.parse(data)
    data, offsets = fixture()
    data[offsets[-1]] = 0
    with pytest.raises(ValueError):
        mod.parse(data)
    with pytest.raises(ValueError):
        mod.parse(data[:-1])


def test_exact_simple_command_classification():
    data, offsets = fixture()
    for i, opcode, target in ((8, 10, 4), (9, 11, 191)):
        start = offsets[i]
        struct.pack_into("<HHH", data, start, 6, 1, target)
        struct.pack_into("<IHH", data, start+8, 0x12345678, opcode, 65535)
    parsed = mod.parse(data)
    assert parsed[8]["command_pattern"] == "SendSignal"
    assert parsed[9]["command_pattern"] == "SendKill"
    assert parsed[8]["command_hash"] == 0x12345678
    assert parsed[8]["command_offset"] == offsets[8]+12
    struct.pack_into("<H", data, offsets[8]+14, 0)
    assert mod.parse(data)[8]["command_pattern"] == "unclassified"


def test_constant_delta_model_for_observed_candidate_chain():
    waits = [32,128,256,128] + [4]*27 + [128,32,128]
    assert len(waits) == 34 and sum(waits) == 940
    assert mod.estimate_wait_ticks(waits,2,0) == 940
    assert mod.estimate_wait_ticks(waits,3,0) == 1002
    assert mod.estimate_wait_ticks(waits,2,2) == 1076
    assert mod.estimate_wait_ticks(waits,3,2) == 1206
    with pytest.raises(ValueError):
        mod.estimate_wait_ticks([0],2,2)
    with pytest.raises(ValueError):
        mod.wait_chain(*_invalid_chain())


def _invalid_chain():
    data, _ = fixture()
    return data, mod.parse(data)
