"""Exercise the pinned Installer 19 backend handlers without a printer or network.

Arguments are the standalone firmware's stock main.py and Installer 19 src/payload.
The fixture substitutes Moonraker state and the physical pipeline boundary.
"""
import argparse
import ast
import asyncio
import json
import re
import runpy
import tempfile
import time
from pathlib import Path
from types import SimpleNamespace


def patch_backend(stock, payload):
    helper = runpy.run_path(str(payload / "pressure-advance.py"))
    guard = json.loads((payload / "job-guard-variants.json").read_bytes())["main"]["2.01"]
    assert helper["digest"](stock) == "f501dbdb9ec58989f464c4d2a2b34038b165291cd59dabed200efd4d69b3a24b"
    layers = helper["split_patch"]((payload / "multiace-pressure-advance-2.00.patch").read_bytes(),
                                   helper["BASE_RELEASES"]["2.00"])
    base = helper["apply_patch"](stock, layers["main.py"], guard["original"])
    return helper["apply_patch"](base, guard["patch"].encode(), guard["result"])


def verify_final_epoch(stock_driver, payload):
    """Execute the exact guarded Klipper command after the upload boundary."""
    ops = runpy.run_path(str(payload / "pressure-advance.py"))
    part = json.loads((payload / "firmware-platforms.json").read_bytes())["rolling-2.2.0"]["klipper"]["virtual_sdcard.py"]
    src = Path(stock_driver).read_bytes()
    assert ops["digest"](src) == part["original"]
    src = ops["apply_patch"](src, part["patch"].encode(), part["result"])
    command = next(f for f in ast.walk(ast.parse(src)) if getattr(f, "name", "") == "cmd_SNORCA_START_JOB")
    env = {"re":re}
    exec(compile(ast.Module(body=[command], type_ignores=[]), "pinned-klipper", "exec"), env)
    job = "d" * 32
    dispatch_epoch = "a" * 32
    current_epoch = "b" * 32
    started = []
    device = SimpleNamespace(get_snorca_guard_epoch=lambda:current_epoch, snorca_started_jobs=set(),
                             work_timer=None, print_stats=SimpleNamespace(state="standby"),
                             gcode=SimpleNamespace(create_gcode_command=lambda key, name, params:params),
                             _start_sdcard_print=lambda cmd, identity:started.append((cmd["FILENAME"],identity)))
    filename = f"Snorca_Jobs/{job}/coupons.gcode"
    args = {"JOB":job, "EPOCH":dispatch_epoch, "FILEHEX":filename.encode().hex()}
    gcmd = SimpleNamespace(get=args.get, error=ValueError)
    try:
        env[command.name](device, gcmd)
    except ValueError as error:
        assert "expired" in str(error)
    else:
        raise AssertionError("Klipper accepted an epoch rotated after upload")
    assert not started and not device.snorca_started_jobs
    current_epoch = dispatch_epoch
    env[command.name](device, gcmd)
    assert started == [(filename, job)]
    print("PASS exact Klipper final admission: changed epoch after upload produces zero SD starts")


async def exercise(source, folder):
    jobs = {}
    dispatched = []
    epoch = "f" * 32

    async def moonraker(path):
        assert path == "/printer/objects/query?print_stats=snorca_job_guard_epoch"
        return {"result": {"status": {"print_stats": {"snorca_job_guard_epoch": epoch}}}}

    async def pipeline(*args):
        dispatched.append(args)

    env = dict(_PreflightPrint=SimpleNamespace, _PREFLIGHT_DIR=folder, _PREFLIGHT_JOBS=jobs,
               _prune_old_jobs=lambda: None, _mr_get=moonraker, _run_preflight_pipeline=pipeline,
               preflight_core=SimpleNamespace(plan_scope=lambda scope: scope), re=re, time=time,
               asyncio=asyncio, MOCK_MODE=False, VERSION="2.01+6f11b089")
    module = ast.parse(source)
    names = {"health", "preflight_print", "preflight_print_status"}
    funcs = [f for f in module.body if getattr(f, "name", None) in names]
    assert len(funcs) == len(names)
    for f in funcs:
        f.decorator_list = []
    exec(compile(ast.Module(body=funcs, type_ignores=[]), "pinned-provider", "exec"), env)
    health = await env["health"]()
    assert health["snorca_required_job_guard"] == 1
    assert health["version"] == "2.01+6f11b089" and health["mock_mode"] is False
    token = "c" * 32
    (folder / (token + ".gcode")).write_text("; fixture\n")
    body = SimpleNamespace(flow_cal_heads=None, mode="head", token=token, deliver="print",
                           queue=False, flow_cal=False, snorca_job_guard=True, snorca_required_job_guard_epoch=epoch, head_plan="loadout",
                           bed_mesh=False, camera=False, remap=None, head_assignment={"0": "slot-2-1"},
                           head_copies={}, head_scope="loaded", eject=False, enclosure=False)
    class HTTPError(Exception):
        def __init__(self, status_code, detail):
            super().__init__(detail)
            self.status_code = status_code
    env["HTTPException"] = HTTPError
    for guarded in (True, False):
        if not guarded:
            for missing_or_rotated in (None, "e" * 32):
                epoch = missing_or_rotated
                try:
                    await env["preflight_print"](body)
                except HTTPError as err:
                    assert err.status_code == 409
                else:
                    raise AssertionError("Enqueued with a stale required epoch")
                assert len(dispatched) == 1 and len(jobs) == 1
            body.snorca_required_job_guard_epoch = None
            epoch = None
        ack = await env["preflight_print"](body)
        assert ack["snorca_job_guard"] is guarded
        status = await env["preflight_print_status"](ack["job_id"])
        assert status["job_id"] == ack["job_id"] and status["stage"] == "queued"
        assert jobs[ack["job_id"]]["snorca_job_guard_epoch"] == epoch
        await asyncio.sleep(0)
        assert dispatched[-1][7] == {"0": "slot-2-1"}
    print("PASS pinned backend health, selected third-ACE mapping at dispatch, guarded acknowledgement, "
          "queued status, zero enqueues on lost/rotated epoch, and legacy opt-out")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path)
    parser.add_argument("payload", type=Path)
    parser.add_argument("--stock-virtual-sd",type=Path)
    args = parser.parse_args()
    if args.stock_virtual_sd: verify_final_epoch(args.stock_virtual_sd, args.payload)
    patched = patch_backend(args.stock.read_bytes(), args.payload)
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(exercise(patched, Path(tmp)))
