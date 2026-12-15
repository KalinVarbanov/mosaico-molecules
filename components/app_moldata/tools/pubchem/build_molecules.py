"""Fetch 3D structures (PubChem, public domain) for the Molecules prototype.

Writes molecules.json: list of {key,name,cats,origin,found,does,facts,cid,formula,mw,atoms:[[el,x,y,z]],bonds:[[a,b,order]]}
Cached raw SDF/property responses go to tools/pubchem/pubchem_cache/ (git-ignored).
Output: ../../data/molecules.json, then run ../gen_moldata.py.
"""
import json, time, pathlib, urllib.request, urllib.parse, sys

here = pathlib.Path(__file__).parent
sys.path.insert(0, str(here))
from molecules_src import M, HIST, SHAPE
from analyze_structure import analyze

cache = here / "pubchem_cache"; cache.mkdir(exist_ok=True)  # git-ignored download cache
DATA = here.parent.parent / "data"
BASE = "https://pubchem.ncbi.nlm.nih.gov/rest/pug/compound"

def get(url, fname):
    f = cache / fname
    if f.exists(): return f.read_text(encoding="utf-8")
    time.sleep(0.3)
    try:
        with urllib.request.urlopen(url, timeout=30) as r: t = r.read().decode("utf-8")
    except Exception as e:
        print("  !", url, e); t = ""
    f.write_text(t, encoding="utf-8"); return t

def parse_sdf(t):
    L = t.splitlines()
    na, nb = int(L[3][0:3]), int(L[3][3:6])
    atoms = []
    for l in L[4:4 + na]:
        x, y, z = float(l[0:10]), float(l[10:20]), float(l[20:30])
        atoms.append([l[31:34].strip(), x, y, z])
    bonds = [[int(l[0:3]) - 1, int(l[3:6]) - 1, int(l[6:9])] for l in L[4 + na:4 + na + nb]]
    return atoms, bonds

# Hand-made fallbacks for molecules PubChem has no 3D conformer for (diatomics etc.)
FALLBACK = {
    "o2": ([["O", -0.604, 0, 0], ["O", 0.604, 0, 0]], [[0, 1, 2]]),
    "n2": ([["N", -0.549, 0, 0], ["N", 0.549, 0, 0]], [[0, 1, 3]]),
    "co": ([["C", -0.564, 0, 0], ["O", 0.564, 0, 0]], [[0, 1, 3]]),
    "co2": ([["C", 0, 0, 0], ["O", -1.16, 0, 0], ["O", 1.16, 0, 0]], [[0, 1, 2], [0, 2, 2]]),
    "ozone": ([["O", 0, 0.22, 0], ["O", -1.09, -0.44, 0], ["O", 1.09, -0.44, 0]], [[0, 1, 2], [0, 2, 1]]),
    "n2o": ([["N", -1.13, 0, 0], ["N", 0, 0, 0], ["O", 1.19, 0, 0]], [[0, 1, 2], [1, 2, 2]]),
    "water": ([["O", 0, 0.12, 0], ["H", -0.76, -0.47, 0], ["H", 0.76, -0.47, 0]], [[0, 1, 1], [0, 2, 1]]),
}

out = []
for m in M:
    k = m["key"]; q = urllib.parse.quote(m["q"])
    cj = get(f"{BASE}/name/{q}/cids/JSON", f"{k}_cid.json")
    try: cid = json.loads(cj)["IdentifierList"]["CID"][0]
    except Exception: print("no cid", k); continue
    pj = get(f"{BASE}/cid/{cid}/property/MolecularFormula,MolecularWeight,IUPACName/JSON", f"{k}_prop.json")
    p = json.loads(pj)["PropertyTable"]["Properties"][0]
    if k in FALLBACK:
        atoms, bonds = FALLBACK[k]
    else:
        sdf = get(f"{BASE}/cid/{cid}/SDF?record_type=3d", f"{k}_3d.sdf")
        if not sdf.strip(): print("NO 3D", k, cid); continue
        atoms, bonds = parse_sdf(sdf)
    cx = sum(a[1] for a in atoms) / len(atoms); cy = sum(a[2] for a in atoms) / len(atoms); cz = sum(a[3] for a in atoms) / len(atoms)
    atoms = [[a[0], round(a[1] - cx, 3), round(a[2] - cy, 3), round(a[3] - cz, 3)] for a in atoms]
    s2 = get(f"{BASE}/cid/{cid}/SDF?record_type=2d", f"{k}_2d.sdf")
    a2, b2 = parse_sdf(s2)
    xs = [a[1] for a in a2]; ys = [a[2] for a in a2]
    mx, my = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    a2 = [[a[0], round(a[1] - mx, 3), round(a[2] - my, 3)] for a in a2]
    xj = get(f"{BASE}/cid/{cid}/property/DefinedAtomStereoCount,RotatableBondCount,XLogP,HBondDonorCount,HBondAcceptorCount/JSON", f"{k}_prop2.json")
    x = json.loads(xj)["PropertyTable"]["Properties"][0]
    st = analyze(atoms, bonds)
    st.update(stereo=x.get("DefinedAtomStereoCount", 0), rot=x.get("RotatableBondCount", 0), logp=x.get("XLogP"),
              hbd=x.get("HBondDonorCount", 0), hba=x.get("HBondAcceptorCount", 0))
    if k in SHAPE: st["shape"] = SHAPE[k]; st["groups"] = []
    e = dict(m); e.pop("q")
    e.update(cid=cid, formula=p["MolecularFormula"], mw=round(float(p["MolecularWeight"]), 2),
             iupac=p.get("IUPACName", ""), atoms=atoms, bonds=bonds, a2=a2, b2=b2, st=st,
             hyear=HIST[k][0], hist=HIST[k][1])
    out.append(e)
    print(f"{k:14} {p['MolecularFormula']:13} r={st['rings']} flat={st['flatRings']} {[g[0].split(' (')[0]+'x'+str(g[1]) for g in st['groups']]}")

(DATA / "molecules.json").write_text(json.dumps(out, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
print(len(out), "molecules,", (DATA / "molecules.json").stat().st_size, "bytes")

