#!/usr/bin/env python3
"""Disposable synthetic HTTP fixture. Run only in a network-isolated test namespace.
No Moonraker, device access, or external calls. Only the expected name-only
command mutates this fixture's state file; all other writes fail."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import argparse,json,threading
parser=argparse.ArgumentParser()
parser.add_argument("--state",type=Path,required=True)
parser.add_argument("--log",type=Path,required=True)
parser.add_argument("--bind",default="127.0.0.1",choices=["127.0.0.1","192.168.77.30"])
parser.add_argument("--port",type=int,default=17788)
parser.add_argument("--external-ping",choices=["ok","unreachable","unsupported"],default="unsupported")
args=parser.parse_args()
lock=threading.Lock()
class Handler(BaseHTTPRequestHandler):
 def send_json(self,v,code=200):
    body=json.dumps(v).encode();self.send_response(code);self.send_header("Content-Type","application/json");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
 def do_GET(self):
    with lock:
      if self.path.startswith("/multiace/api/state"): self.send_json(json.loads(args.state.read_text()))
      elif self.path=="/multiace/api/spoolman/ping":
        with args.log.open("a",encoding="utf-8") as log:log.write(json.dumps({"path":self.path,"method":"GET"})+"\n")
        if args.external_ping=="ok":self.send_json({"ok":True,"version":"fixture"})
        elif args.external_ping=="unreachable":self.send_json({"ok":False,"reason":"fixture unavailable"})
        else:self.send_json({},404)
      elif self.path.startswith("/printer/objects/query"): self.send_json({"result":{"status":{"print_stats":{"state":"standby"},"display_status":{"progress":0}}}})
      else: self.send_json({})
 def do_POST(self):
    with lock:
      try: value=json.loads(self.rfile.read(min(int(self.headers.get("Content-Length","0")),4096)))
      except Exception: self.send_json({"error":"invalid JSON"},400);return
      with args.log.open("a",encoding="utf-8") as log:log.write(json.dumps({"path":self.path,"body":value})+"\n")
      if self.path!="/multiace/api/macro" or not isinstance(value,dict) or set(value)!={"name","args"} or value["name"]!="ACE_SPOOL_SET" or not isinstance(value["args"],dict) or set(value["args"])!={"ID","LABEL"}:
        self.send_json({"error":"fixture rejects all other commands"},403);return
      state=json.loads(args.state.read_text());sid=value["args"]["ID"];name=value["args"]["LABEL"]
      if state.get("spool_mode")!="local" or sid not in ("11","12") or not isinstance(name,str) or not name or len(name)>128 or state["printer_state"]!="idle":
        self.send_json({"error":"fixture rejects invalid name or state"},409);return
      state["spools"][sid]["label"]=name
      args.state.write_text(json.dumps(state),encoding="utf-8");self.send_json({"result":{"result":"ok"}})
ThreadingHTTPServer((args.bind,args.port),Handler).serve_forever()
