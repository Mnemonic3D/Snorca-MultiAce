"""Entry point invoked inside the Windows AppContainer."""
import contextlib
from pathlib import Path
import sys

root = Path.cwd().parent
with (root / "out" / "report.txt").open("w", encoding="utf-8") as report:
    with contextlib.redirect_stdout(report):
        try:
            from snorca_converter import worker
            worker(sys.argv[1], root)
        except Exception as exc:
            print(str(exc).replace("\n", " ")[:400])
            sys.exit(1)
