import sys
from pathlib import Path
import pytest

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"ChatGPT/tools"))
import analyze_trigger_cadence as model


def test_native_stages_initial_delta_and_no_level_dependency():
    events = model.logical_events([4,3,32],3)
    assert events[0] == {"index":0,"start":0,"zero_active":6,"pulse":9}
    assert events[1] == {"index":1,"start":12,"zero_active":18,"pulse":21}
    assert events[2]["start"] == 24
    assert model.logical_events([4],2)[0]["pulse"] == 6
    # Initialization is delta2, not quantum3.
    assert model.logical_events([3],3)[0]["pulse"] == 9
    for invalid in ([],[0],[65536]):
        with pytest.raises(ValueError):
            model.logical_events(invalid,3)


def test_fixed_logical_timeline_no_accumulating_render_rounding():
    events = model.logical_events([4]*27+[17,32,1,128],3)
    for pattern in ([1],[2],[3],[2,1,3,2],[6]):
        delivered = model.render_delivery(events,pattern)
        assert [x["pulse"] for x in delivered] == [x["pulse"] for x in events]
        assert all(0 <= x["lateness"] < max(pattern) for x in delivered)
        assert len(delivered) == len(events)
        assert all(a["render_observed"] <= b["render_observed"]
                   for a,b in zip(delivered,delivered[1:]))
    with pytest.raises(ValueError):
        model.render_delivery(events,[0])


def samples(node, start, offset):
    def row(tick, seen, wait, active, init):
        return dict(node=node,tick=tick,stamp=tick,seen=seen,wait=wait,
                    duration=4,delta=2,active=active,init=init,cursor=offset+4,
                    frame_wait=0,latched=0,pulses=0,event=0,timer_b0=0,timer_b4=0)
    return [row(start,1,4,1,1),row((start+4)&model.MASK,3,0,1,0),
            row((start+6)&model.MASK,4,0,0,0)]


def test_audit_wrap_and_separate_stages():
    points=[{"node":8,"offset":100,"ticks":4},{"node":19,"offset":200,"ticks":4}]
    rows={8:samples(8,0xfffffffc,100),19:samples(19,4,200)}
    r=model.audit(rows,points)
    assert r["nominal"] == r["counter_observation_ticks"] == 8
    assert r["completion_ticks"] == 4 and r["activation_gap_ticks"] == 2
    assert r["first_to_last_inactive"] == 14
    rows[19][-1]["seen"] += 1
    with pytest.raises(ValueError):
        model.audit(rows,points)


def test_audit_rejects_bad_counter_and_frame_wait():
    points=[{"node":8,"offset":100,"ticks":4}]
    for key,value in (("wait",1),("frame_wait",1),("cursor",105),("active",0)):
        rows={8:samples(8,1000,100)}
        rows[8][1][key]=value
        with pytest.raises(ValueError):
            model.audit(rows,points)


def test_wait_trace_missing_or_cap_refused():
    with pytest.raises(ValueError):
        model.read_samples(["FPS-TIMING: trace_version=48;"])
    with pytest.raises(ValueError):
        model.read_samples(["FPS-TIMING: trace_version=48;",
                            "FPS-TRIGGER-WAIT: diagnostic cap reached"])
