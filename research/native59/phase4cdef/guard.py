"""Run one untimed task. On the Mac the existing queue takes precedence."""
from pathlib import Path
import os, sys, subprocess
def check():
    if sys.platform != "darwin" or os.environ.get("GITHUB_ACTIONS")=="true":
        return
    paths=list((Path.home()/"Kolmo-Reviews").glob("review-*/evidence/quiet-window.log"))
    if not paths: raise RuntimeError("Mac quiet-window log unavailable")
    last=max(paths,key=lambda p:p.stat().st_mtime).read_text().splitlines()[-1]
    if " end " not in last: raise RuntimeError("Mac timing might be active, stopping")
if __name__=="__main__":
    check()
    os.execvp(sys.argv[1],sys.argv[1:])
