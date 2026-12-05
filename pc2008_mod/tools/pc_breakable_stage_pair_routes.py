"""Offline two-stage collision-material witnesses; never a live shader admission."""
from collections import defaultdict
import math
import struct

COLLISION_CLASS = 0x5dba1685


def collision_key(material):
    """Exact body/name/seven words; word 3 is separately read as a float."""
    if material["class_id"] != COLLISION_CLASS or material["ids"]:
        return None
    if material["body"] != bytes.fromhex("000000010000000000000000"):
        return None
    w = material["w"]
    if len(w) < 8:
        raise ValueError("surface header extent")
    return ((material["class_id"], material["body"]),
            w[:3] + w[4:8], material["name"].lower())


def collect_stage_witnesses(pairs, unreferenced_by_model):
    """Pairs are typed original QuickData ID -> (first model, second model)."""
    agreement, witnesses, conflicts = defaultdict(set), defaultdict(set), set()
    for qid, (a, b) in pairs.items():
        if a == b or a not in unreferenced_by_model or b not in unreferenced_by_model:
            continue
        first, second = unreferenced_by_model[a], unreferenced_by_model[b]
        for key in first.keys() & second.keys():
            if key[0][0] != COLLISION_CLASS:
                continue
            if len(first[key]) != 1 or len(second[key]) != 1 or first[key] != second[key]:
                conflicts.add(key)
                continue
            agreement[key].update(first[key])
            witnesses[key].add((qid, a, b))
    return agreement, witnesses, conflicts


def select_stage_collision(first, second, first_used, second_used, i,
                           tables, full_route, exact_name_routes):
    """Refine only an unreferenced first-stage surface using a unique second-stage witness."""
    if i < 0 or i >= len(first) or i in first_used:
        return set(), set()
    m = first[i]
    key = collision_key(m)
    if key is None or full_route(m, False):
        return set(), set()
    agreement, witnesses, conflicts = tables
    if key in conflicts or len(agreement.get(key, ())) != 1:
        return set(), set()
    matches = [n for j, n in enumerate(second) if j not in second_used and collision_key(n) == key]
    if len(matches) != 1 or sum(collision_key(n) == key for n in first) != 1:
        return set(), set()
    n = matches[0]
    scalar = struct.unpack("<f", struct.pack("<I", m["w"][3]))[0]
    if not math.isfinite(scalar) or not 0 < scalar < 1e9 or n["w"][3] != 0:
        return set(), set()
    route = full_route(n, False)
    if route != agreement[key] or not route <= exact_name_routes(m):
        return set(), set()
    return set(route), set(witnesses[key])
