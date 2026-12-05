"""Offline production CLI. Run: python build.py --help. Outputs never overwrite input."""
import argparse
from concurrent.futures import ProcessPoolExecutor,ThreadPoolExecutor
from collections import defaultdict
from functools import partial
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import catalog
from surface import rebuild

def dump(path,obj):path.write_text(json.dumps(obj,indent=2,ensure_ascii=False,allow_nan=False)+"\n")

def texture_job(args):
    src,dst,rel,uses,maps,ref,size=args
    return rebuild(src,dst,rel,uses,sorted(maps.glob("*.png")),ref,size)

def worker(cmd,log):
    with log.open("w") as f:subprocess.run(cmd,check=True,stdout=f,stderr=subprocess.STDOUT)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--data",required=True,type=Path);ap.add_argument("--out",required=True,type=Path)
    ap.add_argument("--references",type=Path,help="optional directory of registered PNGs, e.g. Player/skin_wizard_01.png")
    ap.add_argument("--size",type=int,choices=(1024,2048),default=1024)
    ap.add_argument("--jobs",type=int,default=2);ap.add_argument("--blender",default="blender")
    ap.add_argument("--only",nargs="+",help="explicit Data-relative models for a labeled pilot")
    ax=ap.parse_args();src=ax.data.resolve();out=ax.out.resolve()
    if out==src or src in out.parents or out in src.parents or out.exists(): ap.error("fresh independent output required")
    if not 1<=ax.jobs<=16:ap.error("jobs must be between 1 and 16")
    out.mkdir(parents=True,mode=0o700);tree=out/"Data";tree.mkdir()
    manifest=catalog.scan(src);dump(out/"source.json",manifest)
    selected=[k for k,v in manifest.items() if v.get("slots") is not None]
    if ax.only:
        lookup={k.lower():k for k in selected}
        selected=[lookup[k.lower()] for k in ax.only]
    usage=defaultdict(list)
    meshes=[k for k in selected if manifest[k].get("slots")]
    for k in meshes:
        for slot in manifest[k]["slots"]:
            for rt in slot["routes"]:
                if rt.get("resolved"):usage[rt["resolved"]].append(k)
    for k,row in manifest.items():
        if (k in selected and not row.get("slots")) or (not ax.only and row["kind"] in ("skeleton-source-exception","item-table")):
            dest=tree/k;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(src/k,dest)
    priority=lambda n:0 if n.lower().startswith(("npc/smith01","npc/elfmerchant01","npc/snowmerchant01","item/axe01")) or "class0" in n.lower() else 1
    meshes.sort(key=lambda n:(priority(n),-sum(s["triangles"] for s in manifest[n]["slots"])))
    plans=[]
    for j in range(min(ax.jobs,len(meshes))):
        plan={"references":str(ax.references.resolve()) if ax.references else None,"root":str(src),"out":str(tree),"maps":str(out/"maps"),"models":meshes[j::ax.jobs],
              "catalog":str(out/"source.json"),"journal":str(out/f"mesh-{j}.jsonl")}
        pf=out/f"jobs-{j}.json";dump(pf,plan)
        plans.append(([ax.blender,"--background","--factory-startup","--threads","1","--python-exit-code","1","--python",str(HERE/"sculpt_blender.py"),"--",str(pf)],out/f"blender-{j}.log"))
    with ThreadPoolExecutor(max_workers=ax.jobs) as p:list(p.map(lambda t:worker(*t),plans))
    jobs=[]
    for k,row in manifest.items():
        if row["kind"]!="texture" or (ax.only and k not in usage):continue
        ref=ax.references/Path(k).with_suffix(".png") if ax.references else None
        if ref and not ref.is_file():ref=None
        jobs.append((src/k,tree/k,k,usage[k],out/"maps"/k,ref,2048 if ref else ax.size))
    with (out/"textures.jsonl").open("w") as f,ProcessPoolExecutor(max_workers=ax.jobs) as p:
        for result in p.map(texture_job,jobs,chunksize=2):f.write(json.dumps(result)+"\n");f.flush()
    dump(out/"complete.json",{"pilot":bool(ax.only),"mesh_files":len(meshes),"textures":len(jobs)})
if __name__=="__main__":main()
