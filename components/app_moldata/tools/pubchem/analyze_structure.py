"""Derive simple structure facts (rings, functional groups, bond counts) from atoms + bonds.

Works on the full (hydrogen-including) graph. Deliberately simple rules: good for small
everyday molecules, not a general cheminformatics toolkit.
"""
from collections import Counter, deque


def analyze(atoms, bonds):
    n = len(atoms)
    el = [a[0] for a in atoms]
    nb = [[] for _ in range(n)]          # (neighbour, order)
    for a, b, o in bonds:
        nb[a].append((b, o)); nb[b].append((a, o))
    heavy = [i for i in range(n) if el[i] != "H"]
    hcount = [sum(1 for j, _ in nb[i] if el[j] == "H") for i in range(n)]

    # --- rings: shortest cycle through each heavy-heavy bond, deduplicated ---
    hb = [(a, b) for a, b, _ in bonds if el[a] != "H" and el[b] != "H"]
    rings = set()
    for a, b in hb:
        prev = {a: None}; q = deque([a]); found = None
        while q and found is None:
            u = q.popleft()
            for v, _ in nb[u]:
                if el[v] == "H" or (u == a and v == b) or v in prev: continue
                prev[v] = u
                if v == b: found = v; break
                q.append(v)
        if found is not None:
            path = [b]; u = prev[b]
            while u is not None: path.append(u); u = prev[u]
            if len(path) <= 8: rings.add(frozenset(path))
    comps = _components(heavy, nb, el)
    n_rings = len(hb) - len(heavy) + comps  # cyclomatic number = true ring count
    ring_list = sorted(rings, key=len)
    # keep only as many smallest rings as the cyclomatic number says
    sssr = []
    for r in ring_list:
        if len(sssr) >= n_rings: break
        if not any(r == s for s in sssr): sssr.append(r)

    def has_double(i, within=None):
        return any(o == 2 and (within is None or j in within) for j, o in nb[i])

    benzene = sum(1 for r in sssr if len(r) == 6 and all(el[i] == "C" and has_double(i, r) for i in r))
    flat = sum(1 for r in sssr if all(has_double(i) or (el[i] in "NOS" and len(r) == 5) for i in r))
    in_arom = set()
    for r in sssr:
        if all(has_double(i) or (el[i] in "NOS" and len(r) == 5) for i in r): in_arom |= r

    g = Counter()
    carbonyl_c = {i for i in range(n) if el[i] == "C" and any(el[j] == "O" and o == 2 for j, o in nb[i])}
    for i in range(n):
        e = el[i]
        if e == "O":
            ns = [j for j, _ in nb[i]]
            if any(o == 2 for _, o in nb[i]):
                c = ns[0]
                if el[c] == "C":
                    others = [j for j, o in nb[c] if j != i]
                    if any(el[j] == "O" and hcount[j] for j in others): g["Carboxylic acid (–COOH)"] += 1
                    elif any(el[j] == "O" and not hcount[j] and len(nb[j]) == 2 for j in others): g["Ester (–COO–)"] += 1
                    elif any(el[j] == "N" for j in others): g["Amide (–CO–N)"] += 1
                    elif any(el[j] == "H" for j in others): g["Aldehyde (–CHO)"] += 1
                    elif el[c] == "C" and not (c in in_arom): g["Ketone (C=O)"] += 1
                    else: g["Carbonyl in ring (C=O)"] += 1
                elif el[c] == "S": g["Sulfoxide (S=O)"] += 1
                continue
            if hcount[i] == 1 and len(ns) == 2:
                c = [j for j in ns if el[j] != "H"][0]
                if el[c] == "C" and c in carbonyl_c: continue  # counted as acid
                if el[c] == "P": continue
                g["Phenol (ring –OH)" if c in in_arom and el[c] == "C" else "Hydroxyl (–OH)"] += 1
            elif hcount[i] == 0 and len(ns) == 2 and all(el[j] == "C" for j in ns) and not any(j in carbonyl_c for j in ns):
                g["Ether (C–O–C)"] += 1
        elif e == "N":
            ons = [j for j, _ in nb[i] if el[j] == "O"]
            if len(ons) >= 2:
                g["Nitrate (–O–NO₂)" if any(len(nb[j]) == 2 and any(el[k] == "C" for k, _ in nb[j]) for j in ons) else "Nitro (–NO₂)"] += 1
                continue
            if any(j in carbonyl_c for j, _ in nb[i]): continue  # amide N
            if i in in_arom: g["Ring nitrogen"] += 1; continue
            if any(o >= 2 for _, o in nb[i]): continue
            k = hcount[i]
            g["Amine (–NH₂)" if k == 2 else "Amine (–NH–)" if k == 1 else "Amine (–N<)" if k == 0 else "Ammonia (NH₃)"] += 1
        elif e == "P":
            if sum(1 for j, _ in nb[i] if el[j] == "O") >= 4: g["Phosphate (–PO₄)"] += 1
        elif e == "S":
            if any(el[j] == "S" for j, _ in nb[i]):
                if any(el[j] == "S" and j > i for j, _ in nb[i]): g["S–S bond"] += 1
            elif sum(1 for j, _ in nb[i] if el[j] == "C") == 2: g["Thioether (C–S–C)"] += 1
        elif e == "C":
            for j, o in nb[i]:
                if j > i and el[j] == "C" and o == 2 and not (i in in_arom and j in in_arom): g["Alkene (C=C)"] += 1
                if j > i and el[j] == "C" and o == 3: g["Alkyne (C≡C)"] += 1
    if benzene: g["Benzene ring"] = benzene
    orders = Counter(o for _, _, o in bonds)
    return dict(rings=n_rings, flatRings=flat, ringSizes=sorted(len(r) for r in sssr),
                groups=[[k, v] for k, v in g.most_common()],
                bonds=len(bonds), single=orders.get(1, 0), double=orders.get(2, 0), triple=orders.get(3, 0))


def _components(nodes, nb, el):
    seen = set(); c = 0
    for s in nodes:
        if s in seen: continue
        c += 1; st = [s]; seen.add(s)
        while st:
            u = st.pop()
            for v, _ in nb[u]:
                if el[v] != "H" and v not in seen: seen.add(v); st.append(v)
    return c
