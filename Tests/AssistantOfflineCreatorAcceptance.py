from pathlib import Path
import json, shutil, socket, sqlite3, subprocess, sys, tempfile, time
from urllib.request import urlopen
from contextlib import ExitStack
import argparse
parser = argparse.ArgumentParser(description="Exercise the bundled local Qwen and companion against a fresh Git-free knowledge stage.")
parser.add_argument("--runtime", type=Path, required=True, help="Approved extracted AssistantRuntime directory")
parser.add_argument("--database", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
out = args.output.resolve()
out.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,str(root/'Tools/assistant_knowledge'))
import knowledge, package_source_identity
runtime = args.runtime.resolve()
db = args.database.resolve()
for port in (18384,18386):
    with socket.socket() as sock:
        sock.bind(('127.0.0.1',port))
def ready(port,proc):
    for _ in range(620):
        if proc.poll() is not None: raise RuntimeError(f'service {port} exited {proc.returncode}')
        try:
            with urlopen(f'http://127.0.0.1:{port}/health',timeout=.5) as response:
                if response.status==200:return
        except OSError:pass
        time.sleep(.35)
    raise RuntimeError(f'{port} failed to become ready')
def stop(proc):
    if proc.poll() is None:
        proc.terminate()
        proc.wait(timeout=45)
with tempfile.TemporaryDirectory(prefix='creator-offline-',dir=out) as tmp, ExitStack() as stack:
    work=Path(tmp)
    for name in ('assistant_knowledge','assistant_presence/chat'):
        src=root/'Tools'/name
        dst=work/'Tools'/name
        dst.mkdir(parents=True)
        for f in src.iterdir():
            if f.is_file():shutil.copy2(f,dst/f.name)
    source=work/'KnowledgeSource'
    copied=work/'BUILD/assistant_knowledge.sqlite'
    copied.parent.mkdir()
    shutil.copy2(db,copied)
    refs={'docs/FEATURE_MATRIX.csv','Tools/assistant_knowledge/workflows.json'}
    def collect(rec):
        if isinstance(rec,dict):
            for k,v in rec.items():
                if k in ('path','manual_path','receipt_path') and isinstance(v,str):refs.add(v)
                else:collect(v)
        elif isinstance(rec,list):
            for v in rec:collect(v)
    with sqlite3.connect(db) as cx:
        for ev, in cx.execute("select evidence from facts where authority='source_verified'"):collect(json.loads(ev))
    for f in (root/'Tools/assistant_knowledge').glob('*.json'):
        refs.add(f.relative_to(root).as_posix())
        collect(json.loads(f.read_text(encoding='utf-8')))
    for rel in refs:
        if (root/rel).is_file():
            dst=source/rel
            dst.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(root/rel,dst)
    package_source_identity.write_identity(root,source,copied)
    # Dedicated subprocesses and fresh data. Never launch into an occupied production port.
    backend=runtime/'llama/llama-server.exe'
    models=runtime/'models'
    def launch(name,cmd,cwd):
        log=stack.enter_context(open(out/f'assistant-creator-{name}.log','wb'))
        proc=subprocess.Popen(cmd,cwd=cwd,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
        stack.callback(stop,proc)
        return proc
    backend_proc=launch('llama',[backend,'-m',models/'qwen4b-q5_k_m.gguf','--lora-scaled','../models/character-v6.gguf:0.65','-ngl','99','-t','2','-c','4096','--parallel','1','--flash-attn','on','--host','127.0.0.1','--port','18386','--jinja'],backend.parent)
    ready(18386,backend_proc)
    proc=launch('bridge',[runtime/'python-voice/python.exe',work/'Tools/assistant_knowledge/bridge_server.py','--repo',source,'--db',copied,'--port','18384','--evidence-model-port','18386'],work)
    ready(18384,proc)
    sample=[
      ("how do i setup a weapon for the player?",["Wizard","Back to Studio"]),
      ("Where is the guided setup for a first-person rifle?",["Wizard"]),
      ("My imported skin looks wet. Which slider?",["Roughness"]),
      ("How can I set a safety beam on a garage door?",["Beam"]),
      ("Can the player pick up the gun simply by walking over it?",["touch"]),
      ("How do I turn on path tracing in Studio?",["Start Path Trace Preview"]),
      ("How can I keep the picture with the same hint when I shuffle the loading screen?",["caption"]),
      ("What file contains the controls for jumping?",["GameplayInput"]),
      ("Can a Lua script pause an effect and restart it?",["pause","restart"]),
      ("How do I fit a rifle to an NPC?",["Open Weapon Setup"]),
      ("How do I make the stalks solid without blocking the tree canopy?",["capsule"]),
      ("What does the Rising Garage Door script expose?",["Speed"]),
    ]
    tests=root/'Tests/assistant_knowledge'
    questions=json.loads((tests/'readiness_questions.json').read_text())
    expected=json.loads((tests/'readiness_answer_terms.json').read_text())
    for feature, question in questions.items():
        sample.append((question,expected[feature]))
    sample.extend([
      ("What do I choose to keep my item when I move to another level?", ["carry over", "travel with"]),
      ("How do I give a guard a gun?", ["Open Weapon Setup"]),
      ("How do I make a health potion?", ["Restore Health"]),
      ("How do I preview a whole day of sunlight?", ["PLAY DAY"]),
      ("Search the local docs for grass presets", ["reference excerpts"]),
    ])
    # Existing catalogue cases accept any documented synonym. Additional user journeys
    # require every independent fact and retain the actual preceding assistant reply.
    cases = [dict(q=q, any_of=terms) for q,terms in sample]
    cases.extend([
        dict(q="Where exactly is that guide button again?", previous=0, all_of=["Wizard","Back to Studio"]),
        dict(q="I need the rifle at spawn and another copy to collect from the floor. How do I author both?",
             all_of=["Starting Equipment","pickup"]),
        dict(q="Where are my tester's standalone startup diagnostics after they exit the game?",
             all_of=["LOCALAPPDATA","RuntimeBootstrap.log"]),
        dict(q="Which events does the supplied Win Zone script receive and send?",
             all_of=["zone.win.enter","zone.complete"]),
    ])
    j=work/'smoke.cjs'
    j.write_text("""const fs=require('node:fs');
const {askQwenStream}=require('./Tools/assistant_presence/chat/stream-client');
(async()=>{
  const rows=[], sessions=[];
  for(const c of JSON.parse(fs.readFileSync('questions.json'))){
    const turns=c.previous===undefined ? [] : [...sessions[c.previous]];
    turns.push({role:'user',content:c.q});
    const a=await askQwenStream(turns,{naturalConversation:true});
    sessions.push([...turns,{role:'assistant',content:a.answer}]);
    const contains=t=>a.answer.toLowerCase().includes(t.toLowerCase());
    const matched=c.all_of ? c.all_of.every(contains) : c.any_of.some(contains);
    rows.push({...c,answer:a.answer,sources:a.sources,policy:a.policy,ms:a.elapsedMs,passed:matched&&!!a.sources?.length});
  }
  fs.writeFileSync('result.json',JSON.stringify(rows,null,2));
})().catch(e=>{console.error(e);process.exitCode=1;});""")
    (work/'questions.json').write_text(json.dumps(cases),encoding='utf-8')
    subprocess.run([runtime/'node/node.exe',j],check=True,cwd=work,timeout=240)
    result=out/'assistant-creator-model-smoke.json'
    shutil.copy2(work/'result.json',result)
    rows=json.loads(result.read_text(encoding="utf-8"))
    for row in rows:
        if not row['passed']:
            print("FAIL",row['q'],ascii(row['answer'][:220]))
    print(f"{sum(row['passed'] for row in rows)}/{len(rows)} answers cited a source and contained an expected term.")
    if not all(row['passed'] for row in rows):
        raise SystemExit(1)
