# Runs a script in the editor; if it fails, logs why and closes the editor instead of leaving it open.
import sys
import traceback
import unreal

path = sys.argv[1]
try:
    exec(compile(open(path, encoding="utf-8").read(), path, "exec"), {"__name__": "__main__", "__file__": path})
except BaseException:
    unreal.log_error(traceback.format_exc())
    unreal.SystemLibrary.quit_editor()
