"""Run the exact patched provider's preview, rewrite, upload and guarded-start path on a two-slot slicer export.

Arguments are a standalone firmware backend directory, Installer 19 payload directory,
and a sliced two-slot G-code 3MF. Moonraker, spool sensors and the print mechanism are fixtures.
"""
import argparse
import ast
import asyncio
import hashlib
import json
import logging
import os
import re
import runpy
import tempfile
import time
from pathlib import Path
from types import ModuleType, SimpleNamespace
from zipfile import ZipFile

from test_snorca_paired_backend import patch_backend


def module(name, code):
    obj = ModuleType(name)
    exec(compile(code, name, "exec"), obj.__dict__)
    return obj


async def exercise(backend, payload, archive, folder, native_client=None, pa_retry=False):
    pa = runpy.run_path(str(payload / "pressure-advance.py"))
    profile = pa["BASE_RELEASES"]["2.00"]
    pressure = pa["split_patch"]((payload / "multiace-pressure-advance-2.00.patch").read_bytes(), profile)
    core_name = "preflight_core.py"
    core_bytes = pa["apply_patch"]((backend / core_name).read_bytes(), pressure[core_name], profile[core_name][1])
    core = module("preflight_core", core_bytes)
    processor = (backend / "post_process_virtual_toolheads.py").read_bytes()
    speed = json.loads((payload / "direct-feed-release.json").read_bytes())["2.00"]
    assert hashlib.sha256(processor).hexdigest() == speed["stock_sha256"]
    pp = module("post_processor", processor)
    body = ZipFile(archive).read("Metadata/plate_1.gcode")
    token = "1" * 32
    path = folder / (token + ".gcode")
    path.write_bytes(body)
    epoch = "3" * 32
    slots = [dict(ace=0, slot=i, material="PLA", color="#e0aa55") for i in (0, 1)]
    ctx = dict(mode="head", connected_aces=[0], ace_heads=[3], ace_head=3, head_ace={"3":0},
               feeders=[], pickup_cleaning=False, purge_floor=0)
    if pa_retry:
        slots = [dict(ace=a, slot=s, material="PLA", color="#e0aa55")
                 for a, count in enumerate((4, 4, 2)) for s in range(count)]
        ctx.update(connected_aces=[0,1,2], ace_heads=[1,2,3], head_ace={"1":2,"2":1,"3":0})
    with path.open() as stream:
        colors, types, ace_count, used, plan, meta = core.parse_meta(pp, stream)
    report = core.build_report(pp, slicer_colors=colors, slicer_types=types, num_aces=ace_count,
                               plan_proxy=plan, live_slots=slots, head_ctx=ctx, token=token,
                               filename="coupons.gcode", size=len(body), meta=meta)
    expected = {"3":"slot-2-1" if pa_retry else "slot-0-0", "4":"slot-0-1"}
    assert set(expected.values()) <= {s["id"] for s in report["targets"]}
    observed = {}
    async def get(path):
        assert path == "/printer/objects/query?print_stats=snorca_job_guard_epoch"
        return {"result":{"status":{"print_stats":{"snorca_job_guard_epoch":epoch}}}}
    async def start(path, data):
        assert path == "/printer/print/start" and data["snorca_epoch"] == epoch
        assert data["snorca_filename"] == observed["uploaded_path"]
        observed["job"] = data["snorca_job"]
        return {"result":"ok"}
    class Client:
        def __init__(self, **kwargs): pass
        async def __aenter__(self): return self
        async def __aexit__(self, *args): pass
        async def post(self, url, data, files):
            assert url == "http://fixture/server/files/upload" and data["print"] == "false"
            name, stream, mime = files["file"]
            observed["content"] = stream.read()
            observed["uploaded_path"] = data["path"] + "/" + name
            return SimpleNamespace(raise_for_status=lambda:None, json=lambda:{
                "item":{"root":"gcodes","path":observed["uploaded_path"]},
                "print_started":False,"print_queued":False})
    async def feeds(): return slots
    async def context(): return dict(ctx)
    previews = 0
    async def pa_available(): return not pa_retry or previews >= 3
    async def preferences(command): observed["preferences"] = command
    env = dict(VERSION="2.01+6f11b089", MOCK_MODE=False, os=os, UploadFile=object, File=lambda default:None,
               _prepend_print_prefs=core.prepend_print_prefs, _send_print_prefs=preferences,
               _PREFLIGHT_MAX_SIZE=110*1024*1024, _cleanup_preflight_dir=lambda:None,
               _ensure_swap_cost=lambda:None, _swap_cost_params=lambda:None, _snorca_pa_available=pa_available,_PreflightPrint=SimpleNamespace, Path=Path, time=time, asyncio=asyncio, re=re,
               preflight_core=core, _PREFLIGHT_DIR=folder, _PREFLIGHT_JOBS={}, _PREFLIGHT_FUZZY=30,
               _prune_old_jobs=lambda:None, _trace=logging.getLogger("qa"), _mr_get=get, _mr_post=start,
               MOONRAKER_URL="http://fixture", _live_slots_async=feeds, _head_mode_context=context,
               _load_post_processor=lambda:pp, httpx=SimpleNamespace(AsyncClient=Client))
    source = patch_backend((backend / "main.py").read_bytes(), payload)
    names = {"health","preflight","_run_preflight_pipeline","preflight_print","preflight_print_status","_set_stage","_stage_progress","_int_or"}
    functions = [f for f in ast.parse(source).body if getattr(f,"name",None) in names]
    for f in functions:
        f.decorator_list = []
    exec(compile(ast.Module(body=functions, type_ignores=[]), "pinned-backend", "exec"), env)
    request = SimpleNamespace(token=token, mode="head", deliver="print", queue=False, head_plan="loadout",
                              head_assignment=expected, remap=None, head_copies={}, head_scope="all",
                              bed_mesh=False, camera=False, flow_cal=False, flow_cal_heads=None, eject=False,
                              enclosure=False, snorca_job_guard=True, snorca_required_job_guard_epoch=epoch)
    if native_client:
        class Upload:
            filename = "coupons.gcode"
            async def read(self): return body
        client = await asyncio.create_subprocess_exec(str(native_client), "--provider-pipe", str(path),
            "192.168.77.30", *(["--pa-retry"] if pa_retry else []), stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE)
        try:
            async with asyncio.timeout(60):
                while True:
                    line = await client.stdout.readline()
                    assert line, "Native slicer send routine exited without a result"
                    event = json.loads(line)
                    if "result" in event:
                        assert event["result"] == 1, event["reason"]
                        assert event["job"] == ack["job_id"]
                        break
                    route = event["path"]
                    code = 200
                    if route == "multiace/api/health": reply = await env["health"]()
                    elif route == "multiace/api/state":
                        reply = {"mode":"head", "printer_state":"printing" if "job" in observed else "idle",
                                 "display_index_base":1, "toolheads":[], "aces":[{"idx":ace, "connected":True,
                                 "slots":[dict(slot, idx=slot["slot"], source="rfid", state="ready") for slot in slots if slot["ace"]==ace]} for ace in ctx["connected_aces"]]}
                    elif route == "multiace/api/preflight/livedata": reply = {"live_slots":slots, "head_ctx":ctx}
                    elif route == "multiace/api/preflight/gzip-v1": code, reply = 404, {}
                    elif route == "multiace/api/preflight":
                        previews += 1
                        reply = await env["preflight"](Upload())
                        assert reply["flow_cal_heads_supported"] is (not pa_retry or previews >= 3)
                        if pa_retry: assert len(reply["targets"]) == 10
                    elif route == "printer/objects/query?print_stats=snorca_job_guard_epoch": reply = await get("/"+route)
                    elif route == "multiace/api/preflight/print":
                        submitted = json.loads(event["body"])
                        assert submitted["head_assignment"] == expected, submitted
                        assert submitted["snorca_required_job_guard_epoch"] == epoch
                        if pa_retry:
                            assert previews == 3 and not env["_PREFLIGHT_JOBS"]
                            assert submitted["flow_cal"] is True and submitted["flow_cal_heads"] == [1,3]
                        request.__dict__.update(submitted)
                        ack = reply = await env["preflight_print"](request)
                    elif route == "multiace/api/preflight/print/status?job_id=" + ack["job_id"]:
                        status = reply = await env["preflight_print_status"](ack["job_id"])
                    else:
                        raise AssertionError(route)
                    client.stdin.write((json.dumps({"status":code,"body":reply})+"\n").encode())
                    await client.stdin.drain()
        finally:
            client.stdin.close()
            await client.wait()
    else:
        ack = await env["preflight_print"](request)
        assert ack["snorca_job_guard"]
        async with asyncio.timeout(60):
            while True:
                status = await env["preflight_print_status"](ack["job_id"])
                if status["done"]: break
                await asyncio.sleep(.01)
    assert not status["error"], status["error"]
    assert observed["job"] == ack["job_id"] and status["filename"] == observed["uploaded_path"]
    content = observed["content"].decode()
    markers = sorted({l.strip() for l in content.splitlines() if l.startswith(("ACE_CHANGE","ACE_SWAP","ACE_DELIVER","ACE_PREPARE","ACE_LOAD"))})
    if pa_retry:
        assert "FLOW_CALIBRATE_EXTRUDERS=1,3" in observed["preferences"], observed["preferences"]
        assert "SNORCA_CHECK_PA_HEADS HEADS=1,3" in content
        print("PASS 3 ACEs, 10 loaded slots, explicit false twice, no legacy fallback/start, one spool review, recovered mask 1,3")
    wanted_markers = {("1","2","1") if pa_retry else ("3","0","0"), ("3","0","1")}
    assert markers and {re.search(r"HEAD=(\d+) ACE=(\d+) SLOT=(\d+)", line).groups() for line in markers} == wanted_markers
    print("PASS exact provider preview, two-slot rewrite and guarded start in Moonraker fixture;",
          "output bytes",len(content), "sha256",hashlib.sha256(observed["content"]).hexdigest(), "markers",markers)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("backend","payload","archive"):
        parser.add_argument(name,type=Path)
    parser.add_argument("--native-client", type=Path)
    parser.add_argument("--pa-retry", action="store_true")
    args = parser.parse_args()
    if args.pa_retry and not args.native_client: parser.error("--pa-retry requires --native-client")
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(exercise(args.backend, args.payload, args.archive, Path(tmp), args.native_client, args.pa_retry))
