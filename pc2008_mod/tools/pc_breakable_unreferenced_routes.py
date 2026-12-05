"""Exact body/name witnesses for mesh-unreferenced material surfaces.

This refines offline PC compatibility only. A surface not referenced by any
mesh may still have other consumers; do not infer a rendering equivalence.
"""
from collections import defaultdict


def build_unreferenced_routes(pairs, route_factory, body_key):
    """Pairs: model ID, source surfaces, native surfaces, used ordinal sets."""
    unreferenced, observed_used, witnesses = defaultdict(set), defaultdict(set), defaultdict(set)
    for model, source, native, source_used, native_used in pairs:
        if not all(0 <= i < len(source) for i in source_used):
            raise ValueError("source surface ordinal")
        if not all(0 <= i < len(native) for i in native_used):
            raise ValueError("native surface ordinal")
        for i, a in enumerate(source):
            for j, b in enumerate(native):
                if a["name"].lower() != b["name"].lower():
                    continue
                route = route_factory(a, b)
                if route is None:
                    continue
                key = (body_key(a), a["name"].lower())
                if i in source_used or j in native_used:
                    observed_used[key].add(route)
                else:
                    unreferenced[key].add(route)
                    witnesses[key].add(model)
    return unreferenced, observed_used, witnesses


def select_unreferenced_route(material, active, existing, tables, body_key):
    """Existing unique proven route wins; never refine a referenced surface."""
    if len(existing) == 1:
        return existing
    if active:
        return set()
    unreferenced, observed_used, _ = tables
    key = (body_key(material), material["name"].lower())
    choices = unreferenced.get(key, set())
    if len(choices) == 1 and not observed_used.get(key, set()):
        return set(choices)
    return set()
