"""Public synthetic checks of the recovered native QuickData relocation stream."""
import unittest
import breakable_codec as c


class Footer(unittest.TestCase):
    def test_all_footer_opcodes(self):
        self.assertEqual(c.footer_relocations((0,6,15,17,24),set(range(0,40,4))),
                         set(range(0,40,4)))

    def test_bad_footer_runs(self):
        for words in ((1,0),(5,), (5,1), (9,0,0), (9,4), (0,), (0xffffffff,0)):
            with self.subTest(words=words),self.assertRaises(ValueError):
                c.footer_relocations(words,{0,4})


if __name__=='__main__':
    unittest.main()
