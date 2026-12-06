"""Exact material body witnesses independent of serialized surface headers.

Retail header and factory readers are separately authenticated. Match original
same-name surfaces with matching active/inactive role, preserve target header
words verbatim. This is an offline legacy projection, not shader parity.
"""
from collections import defaultdict
from pc_breakable_collision_split_header import authenticate_split_reader


def keys(source, role):
    exact = (source['class_id'], source['body'])
    return [(30, exact, role, source['name'].lower()), (31, exact, role)]


class IndependentMaterialRoutes:
    def __init__(self, image):
        if not authenticate_split_reader(image):
            raise ValueError('original independent reader identity')
        self.options = defaultdict(set)
        self.failures = defaultdict(set)
        self.witnesses = defaultdict(set)

    def observe(self, model, source, native, source_role, native_role, route):
        if source['name'].lower() != native['name'].lower() or bool(source_role) != bool(native_role):
            return
        for key in keys(source, source_role):
            if route is None:
                self.failures[key].add(model)
            else:
                self.options[key].add(route)
                self.witnesses[key].add(model)

    def select(self, source, role):
        for key in keys(source, role):
            options = self.options.get(key, set())
            witnesses = self.witnesses.get(key, set())
            if len(options) == 1 and len(witnesses) >= 2 and not self.failures.get(key):
                return key[0], set(options), set(witnesses)
        return None, set(), set()
