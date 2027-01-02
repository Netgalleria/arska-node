import os
import subprocess
import time

Import("env")

def run_git(args):
    try:
        return subprocess.check_output(["git", *args], stderr=subprocess.DEVNULL, text=True).strip()
    except Exception:
        return ""

version = os.environ.get("FW_VERSION") or os.environ.get("TAG") or run_git(["describe", "--tags", "--always", "--dirty"]) or "dev"
sha = run_git(["rev-parse", "--short=7", "HEAD"]) or "nogit"
if run_git(["status", "--porcelain"]):
    sha += "-dirty"

build_num_start = 1798761600 # 1.1.2027
build_num = os.environ.get("BUILD_NUMBER") or str(int(time.time()-build_num_start) // 3600)
build_utc = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())

def q(val):
    escaped = val.replace("\\", "\\\\").replace('"', '\\"')
    return f'\\"{escaped}\\"'

env.Append(CPPDEFINES=[
    ("ARSKA_FW_VERSION", q(version)),
    ("ARSKA_GIT_SHA", q(sha)),
    ("ARSKA_BUILD_NUM", build_num),
    ("ARSKA_BUILD_UTC", q(build_utc)),
])

FILENAME_VERSION_FS = 'data/data/version2.txt'
hffs = """{}/{}/{}/{}
""".format(q(version), q(sha),build_num, q(build_utc))
with open(FILENAME_VERSION_FS, 'w+') as f:
    f.write(hffs)
