"""Conservative exact material-body route refinement for PC2008 candidates."""
from collections import defaultdict
from stage_pc_breakable_rigid_models import material
from stage_pc_breakable_body_witness import body_family
from pc_material_texture_route import make_texture_route
import audit_pc_world_witnesses as ev


def flagged_family(raw, m):
    w, _, _ = material(raw, m, '>')
    return body_family(raw, m), w[2], w[6], m['name'].lower()


def build_flagged_routes(pc, xb, pa, xa, p, x):
    routes, flagged = defaultdict(set), defaultdict(set)
    witnesses, flagged_witnesses = defaultdict(set), defaultdict(set)
    for k in sorted(p.keys() & x.keys()):
        pr = ev.record(pa, pc['Models'], k)
        xr = ev.record(xa, xb['Models'], k)
        for a in x[k][2]:
            for b in p[k][2]:
                if a['name'].lower() != b['name'].lower():
                    continue
                bw, _, tail = material(pr, b, '<')
                try:
                    route = make_texture_route(tuple(a['texture_ids']), tuple(b['texture_ids']), tail)
                except ValueError:
                    continue
                value = (bw[10], route, b'')
                key, fk = body_family(xr, a), flagged_family(xr, a)
                routes[key].add(value)
                witnesses[key].add(k)
                flagged[fk].add(value)
                flagged_witnesses[fk].add(k)
    return routes, witnesses, flagged, flagged_witnesses


def select(raw, m, tables):
    routes, witnesses, flagged, flagged_witnesses = tables
    key = body_family(raw, m)
    choices = routes.get(key, set())
    if len(choices) == 1:
        return choices, witnesses[key]
    fk = flagged_family(raw, m)
    chosen = flagged.get(fk, set())
    if len(chosen) == 1 and chosen <= choices:
        return chosen, flagged_witnesses[fk]
    return set(), set()
