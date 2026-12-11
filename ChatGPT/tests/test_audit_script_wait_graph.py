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
    assert audit.linear_candidates(links,waits)==([],[4,5,6])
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


def test_cycles_through_non_wait_nodes_and_long_graph():
    # The source->target edge alone looks linear, but a different class
    # returns to the source. Never lose that cycle by filtering first.
    assert audit.linear_candidates({0:[1],1:[2],2:[0]},{0:4,1:4})==([],[0,1,2])
    assert audit.linear_candidates({0:[1],1:[2],2:[1,3],3:[4]},
                                   {0:4,1:4,2:4,3:4,4:4})==([[3,4]],[1,2])
    links={i:[i+1] for i in range(8191)}
    assert audit.cyclic_nodes(links)==set()
    links[8191]=[0]
    assert audit.cyclic_nodes(links)==set(range(8192))


def test_full_graph_cycles_match_reachability_oracle():
    import random
    rng=random.Random(9217)
    for n in range(1,12):
        for _ in range(30):
            links={i:[j for j in range(n) if rng.random()<0.16] for i in range(n)}
            expected=set()
            for v in links:
                stack=list(links[v])
                visited=set()
                while stack:
                    x=stack.pop()
                    if x==v:
                        expected.add(v)
                        break
                    if x not in visited:
                        visited.add(x)
                        stack.extend(links[x])
            assert audit.cyclic_nodes(links)==expected


def test_v50_duration_profile_short_waits_and_bounds():
    rows=audit.duration_profile({0:1,1:4,2:4,3:32,4:65535})
    assert rows[0]=={"duration":1,"count":1,"native_successor_span":6,
                     "reference_successor_span":9,"adjusted_literal":5,
                     "trial_successor_span":10,"trial_added_ticks":4,
                     "rounding_excess":1,"very_short_literal":True}
    assert rows[1]["count"]==2 and rows[1]["adjusted_literal"]==8
    assert rows[1]["trial_added_ticks"]==4 and rows[1]["rounding_excess"]==0
    assert rows[2]["trial_successor_span"]==40 and not rows[2]["very_short_literal"]
    assert rows[-1]["adjusted_literal"] is None
