import unittest
from unittest.mock import patch
from pc_breakable_independent_material_routes import IndependentMaterialRoutes


class IndependentMaterialTests(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_independent_material_routes.authenticate_split_reader', return_value=True):
            self.r = IndependentMaterialRoutes(b'unit fixture')
        self.a = dict(class_id=1, body=b'body', name=b'mat', w=(0,)*11)
        self.b = dict(self.a, w=(1,)*11)
        self.route = (2, (0,), None, bytes(49))
        self.role = ((b'decl', 32, False),)

    def observe(self, model, route):
        self.r.observe(model, self.a, self.b, self.role, self.role, route)

    def test_header_not_material_argument(self):
        self.observe(1, self.route); self.observe(2, self.route)
        self.assertEqual(self.r.select(self.a, self.role), (30, {self.route}, {1, 2}))

    def test_single_owner_not_enough(self):
        self.observe(1, self.route); self.observe(1, self.route)
        self.assertEqual(self.r.select(self.a, self.role)[1], set())

    def test_conflict_and_failure(self):
        self.observe(1, self.route); self.observe(2, self.route)
        self.observe(3, None)
        self.assertEqual(self.r.select(self.a, self.role)[1], set())
        self.observe(4, (3, (), None, bytes(49)))
        self.assertEqual(self.r.select(self.a, self.role)[1], set())

    def test_body_and_role_are_exact(self):
        self.observe(1, self.route); self.observe(2, self.route)
        self.assertEqual(self.r.select(dict(self.a, body=b'other'), self.role)[1], set())
        self.assertEqual(self.r.select(self.a, ())[1], set())

    def test_wrong_image(self):
        with self.assertRaises(ValueError): IndependentMaterialRoutes(b'invalid')


if __name__ == '__main__': unittest.main()
