from pathlib import Path
import sys
import struct
import pytest

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"ChatGPT/tools"))
import audit_script_wait_graph as audit


def fixture():
    # 3 aligned literal wait records, 1 final sentinel.
    offsets=[28,64,100,136]
    b=bytearray(138)
    struct.pack_into("<4sII4I",b,0,b"_TRG",0x10002,4,*offsets)
    for i,p in enumerate(offsets[:3]):
        struct.pack_into("<HHHHH",b,p,1,203,0,1,i+1)
        b[p+10]=255
        struct.pack_into("<HHH",b,p+30,0x4280,32,0x4100)
    struct.pack_into("<H",b,136,255)
    return b


def test_literal_layout_and_chain():
    b=fixture()
    r=audit.report(b)
    assert r["literal_wait_count"]==3
    assert r["duration_counts"]=={32:3}
    assert r["linear_candidates"]==[{"nodes":[0,1,2],"durations":[32]*3}]
    assert not r["malformed"]
    b[28+34]=1
    assert audit.report(b)["literal_wait_count"]==2


def test_branch_join_duplicate_and_cycles_refused():
    waits={i:32 for i in range(7)}
    links={0:[1,2],1:[3],2:[3],3:[4],4:[5],5:[4],6:[6]}
    assert audit.linear_candidates(links,waits)==([],[])
    assert audit.linear_candidates({0:[1],1:[0]},waits)==([],[0,1])
    assert audit.linear_candidates({0:[1,1]},waits)==([],[])
    assert audit.linear_candidates({0:[1],1:[2],2:[],3:[4]},waits)==([[0,1,2],[3,4]],[])


def test_bad_header_offsets_and_malformed_links():
    for offset,value in ((4,0),(8,1),(12,27),(16,28),(24,140)):
        b=fixture()
        struct.pack_into("<I",b,offset,value)
        with pytest.raises(ValueError):
            audit.report(b)
    b=fixture()
    struct.pack_into("<H",b,28+8,4)
    r=audit.report(b)
    assert r["malformed"]==[0] and r["literal_wait_count"]==2
    with pytest.raises(ValueError):
        audit.report(fixture()[:-1])
