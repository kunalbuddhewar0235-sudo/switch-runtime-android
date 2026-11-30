#!/usr/bin/env python3
import json, os, pathlib, subprocess, sys, time, urllib.error, urllib.request
REPO=os.environ.get("TERMUX_AGENT_REPO","kunalbuddhewar0235-sudo/switch-runtime-android")
ISSUE=int(os.environ.get("TERMUX_AGENT_ISSUE","11")); TRUSTED=os.environ.get("TERMUX_AGENT_TRUSTED_USER","")
TOKEN=os.environ.get("TERMUX_AGENT_TOKEN","")
ROOT=pathlib.Path(os.environ.get("TERMUX_AGENT_PROJECT",str(pathlib.Path.home()/"switch-runtime-android"))).expanduser().resolve()
STATE=pathlib.Path(os.environ.get("TERMUX_AGENT_STATE",str(pathlib.Path.home()/".termux-agent-state.json"))).expanduser()
POLL=max(10,int(os.environ.get("TERMUX_AGENT_POLL_SECONDS","20")))
LIMIT=max(60,int(os.environ.get("TERMUX_AGENT_MAX_SECONDS","2400"))); API="https://api.github.com"
def api(method,path,payload=None):
    data=None if payload is None else json.dumps(payload).encode()
    req=urllib.request.Request(API+path,data=data,method=method,headers={"Accept":"application/vnd.github+json","Authorization":"Bearer "+TOKEN,"X-GitHub-Api-Version":"2022-11-28","User-Agent":"TermuxRemoteBuildAgent/1.0","Content-Type":"application/json"})
    with urllib.request.urlopen(req,timeout=30) as r:
        b=r.read(); return json.loads(b) if b else None
def reply(body): api("POST",f"/repos/{REPO}/issues/{ISSUE}/comments",{"body":body[:60000]})
def state_read():
    try: return json.loads(STATE.read_text())
    except (OSError,ValueError): return {"last_comment_id":0}
def state_write(s):
    STATE.parent.mkdir(parents=True,exist_ok=True); t=STATE.with_suffix(".tmp"); t.write_text(json.dumps(s)); os.replace(t,STATE)
def run(args,timeout=LIMIT):
    p=subprocess.run(args,cwd=ROOT,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=timeout,check=False)
    return p.returncode,p.stdout[-18000:]
def ndk():
    p=os.environ.get("ANDROID_NDK_HOME") or os.environ.get("ANDROID_NDK_ROOT")
    if p: return pathlib.Path(p).expanduser()
    sdk=os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME")
    ds=sorted((pathlib.Path(sdk)/"ndk").glob("*")) if sdk else []
    return ds[-1] if ds else None
def execute(action):
    if not (ROOT/".git").exists(): return 2,"Project checkout missing."
    if action=="status":
        out=[f"project={ROOT}",f"repo={REPO}",f"issue={ISSUE}"]
        for k in ("ANDROID_HOME","ANDROID_SDK_ROOT","ANDROID_NDK_HOME","ANDROID_NDK_ROOT","JAVA_HOME"): out.append(f"{k}={os.environ.get(k,'(not set)')}")
        for cmd in (["git","status","--short","--branch"],["git","rev-parse","HEAD"],["java","-version"],["cmake","--version"],["ninja","--version"]):
            try:
                rc,log=run(cmd,30); out.append("$ "+" ".join(cmd)+"\n"+log+f"\nexit={rc}")
            except Exception as e: out.append(str(e))
        return 0,"\n".join(out)
    if action=="native_configure":
        n=ndk()
        if not n: return 2,"Android NDK not found; set ANDROID_NDK_HOME."
        tc=n/"build/cmake/android.toolchain.cmake"
        if not tc.is_file(): return 2,f"NDK toolchain missing: {tc}"
        return run(["cmake","-S","app/src/main/cpp","-B","build/termux-android","-G","Ninja",f"-DCMAKE_TOOLCHAIN_FILE={tc}","-DANDROID_ABI=arm64-v8a","-DANDROID_PLATFORM=android-26","-DANDROID_STL=c++_shared","-DCMAKE_BUILD_TYPE=Debug"])
    if action=="native_build":
        if not (ROOT/"build/termux-android/build.ninja").is_file(): return 2,"Run native_configure first."
        return run(["cmake","--build","build/termux-android","--parallel","2"])
    if action=="build_apk":
        if not (ROOT/"gradlew").is_file(): return 2,"Gradle wrapper missing."
        if not (os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME")): return 2,"Android SDK missing; set ANDROID_SDK_ROOT."
        return run(["bash","./gradlew","--no-daemon",":app:assembleDebug"])
    return 2,"Unsupported action."
def main():
    if not TOKEN or not TRUSTED: print("Set TERMUX_AGENT_TOKEN and TERMUX_AGENT_TRUSTED_USER.",file=sys.stderr); return 2
    if not ROOT.is_dir(): print(f"Missing project: {ROOT}",file=sys.stderr); return 2
    print(f"Agent online: {REPO} issue #{ISSUE}; trusted author={TRUSTED}",flush=True); s=state_read()
    while True:
        try:
            cs=api("GET",f"/repos/{REPO}/issues/{ISSUE}/comments?per_page=100")
            for c in cs:
                cid=int(c["id"])
                if cid<=int(s.get("last_comment_id",0)): continue
                s["last_comment_id"]=cid; state_write(s)
                if c.get("user",{}).get("login","").lower()!=TRUSTED.lower(): continue
                body=c.get("body") or ""
                if not body.startswith("/agent "): continue
                try:
                    j=json.loads(body[7:])
                    if set(j)-{"action","request_id"}: raise ValueError("Unexpected fields")
                    action=j.get("action")
                    if action not in {"status","native_configure","native_build","build_apk"}: raise ValueError("Action not allowlisted")
                    rid=str(j.get("request_id","unspecified"))[:80]; print(f"Running {action} {rid}",flush=True)
                    rc,out=execute(action); fence=chr(96)*3
                    reply(f"Termux agent {'SUCCEEDED' if rc==0 else 'FAILED'} | {rid} | {action}\nExit: {rc}\n\n{fence}text\n{out}\n{fence}")
                except subprocess.TimeoutExpired: reply(f"Termux agent timeout at comment {cid}; limit {LIMIT}s.")
                except Exception as e: reply(f"Termux agent rejected/failed comment {cid}: {type(e).__name__}: {e}")
            time.sleep(POLL)
        except KeyboardInterrupt: print("Stopped."); return 0
        except Exception as e: print(f"Polling error: {e}",file=sys.stderr,flush=True); time.sleep(POLL)
if __name__=="__main__": raise SystemExit(main())
