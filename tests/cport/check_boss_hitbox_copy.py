#!/usr/bin/env python3
"""Boss-table collision tuples must use an unaligned-safe SH-2 load."""
import ast
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


class BossHitboxCopy(unittest.TestCase):
    def setUp(self):
        tree = ast.parse((ROOT / 'tools/cport_prep.py').read_text())
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef)
                  and n.name == '_boss_hitbox_copy')
        self.count = [0]
        self.env = {
            're': re,
            '_BOSS_HITBOX_HELPERS': {'FUN_00017774', 'FUN_000180c2'},
            '_boss_hitboxes': self.count,
        }
        exec(compile(ast.Module(body=[fn], type_ignores=[]),
                     'boss-hitbox-copy', 'exec'), self.env)

    def test_both_ten_byte_record_helpers_use_ld32u(self):
        src = '''
uint FUN_00017774(int p_A4,undefined2 *p_A5)
{
  ST32((unaff_A6 + 0x18), (*(undefined4 *)(p_A5 + 3)));
}
uint FUN_000180c2(int p_A4,undefined2 *p_A5)
{
  ST32((unaff_A6 + 0x18), (*(undefined4 *)(p_A5 + 3)));
}
'''
        out = self.env['_boss_hitbox_copy'](src)
        self.assertEqual(out.count('LD32U((p_A5 + 3))'), 2)
        self.assertNotIn('(*(undefined4 *)(p_A5 + 3))', out)
        self.assertEqual(self.count[0], 2)

    def test_other_functions_are_unchanged(self):
        src = '''
uint unrelated(undefined2 *p_A5)
{
  return (*(undefined4 *)(p_A5 + 3));
}
'''
        self.assertEqual(self.env['_boss_hitbox_copy'](src), src)
        self.assertEqual(self.count[0], 0)


if __name__ == '__main__':
    unittest.main()
