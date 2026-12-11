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
    assert report["targets"]["4"]["incoming"] == [{"node": 8, "type": 6, "offset": offsets[8]}]
    assert report["targets"]["191"]["incoming"] == [{"node": 9, "type": 6, "offset": offsets[9]}]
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
