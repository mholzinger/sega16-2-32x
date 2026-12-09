#!/usr/bin/env python3
"""The translated PRNG must publish the D0 value its 68K callers consume."""
import ast
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RngReturn(unittest.TestCase):
    def setUp(self):
        tree = ast.parse((ROOT / 'tools/cport_prep.py').read_text())
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef)
                  and n.name == '_rng_return')
        self.count = [0]
        self.env = {'re': re, '_rng_returns': self.count}
        exec(compile(ast.Module(body=[fn], type_ignores=[]),
                     'rng-return', 'exec'), self.env)

    def test_rng_publishes_folded_low_and_preserved_high_words(self):
        src = '''uint rng_next()
{
  if (_DAT_fffff014 == 0) {
    _DAT_fffff014 = 0x2a6d365a;
  }
  _DAT_fffff014 = _DAT_fffff014 * 0x29;
  _DAT_fffff014 =
       (uint)(ushort)((short)(_DAT_fffff014 >> 0x10) + (short)_DAT_fffff014) << 0x10 |
       _DAT_fffff014 & 0xffff;
  return 0;
}
'''
        out = self.env['_rng_return'](src)
        self.assertIn('uint old_state = _DAT_fffff014;', out)
        self.assertIn('product = old_state * 0x29;', out)
        self.assertIn('return (old_state & 0xffff0000) | folded;', out)
        self.assertEqual(self.count[0], 1)

    def test_void_spelling_and_blank_before_brace_are_accepted(self):
        src = '''uint rng_next(void)

{
  return 0;
}
'''
        out = self.env['_rng_return'](src)
        self.assertIn('uint rng_next(void)', out)
        self.assertIn('uint old_state = _DAT_fffff014;', out)
        self.assertEqual(self.count[0], 1)

    def test_unrelated_promoted_function_is_unchanged(self):
        src = 'uint unrelated()\n{\n  return 0;\n}\n'
        self.assertEqual(self.env['_rng_return'](src), src)
        self.assertEqual(self.count[0], 0)

    def test_generated_function_matches_68k_state_and_d0(self):
        stub = '''uint rng_next(void)
{
  return 0;
}
'''
        body = self.env['_rng_return'](stub)
        program = '''
typedef unsigned int uint;
typedef unsigned short ushort;
uint _DAT_fffff014;
%s
int main(void) {
  uint d0;
  _DAT_fffff014 = 0xf6a2372a;
  d0 = rng_next();
  return !(_DAT_fffff014 == 0x55b4d5ba && d0 == 0xf6a255b4);
}
''' % body
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / 'rng.c'
            exe = Path(td) / 'rng'
            src.write_text(program)
            subprocess.run(['clang', '-std=c99', '-Wall', '-Werror',
                            str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    unittest.main()
