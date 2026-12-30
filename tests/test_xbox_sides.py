"""tools/xbox_sides.py's choice of each NONMATCHING side for the Xbox port."""

import unittest

import xbox_sides


def chosen(text, *rows):
    """the lines the choice keeps of text, without the empty ones"""
    kept = xbox_sides.choose('a.c', text, [[side, xbox_sides.plain(match), 'row', False] for side, match in rows])
    return [line for line in kept.split('\n') if line]


GUARDED = '#ifdef NONMATCHING\n{}\n#else\nshipped();\n#endif'


class Choose(unittest.TestCase):
    def test_keeps_a_repair(self):
        text = GUARDED.format('/* this side repairs the tag */\nrepaired();')
        self.assertEqual(chosen(text), text.split('\n'))

    def test_takes_the_shipped_side_of_a_speed_up(self):
        self.assertEqual(chosen(GUARDED.format('/* faster: once */\nonce();')), ['shipped();'])
        self.assertEqual(chosen(GUARDED.format('x = shz_sqrtf(y);')), ['shipped();'])

    def test_drops_a_speed_up_without_an_else(self):
        self.assertEqual(chosen('a;\n#ifdef NONMATCHING\nzam_f();\n#endif\nb;'), ['a;', 'b;'])

    def test_reads_no_sh4zam_in_a_comment(self):
        text = GUARDED.format('/* as shz_sqrtf does */\nplain();')
        self.assertEqual(chosen(text), text.split('\n'))

    def test_passes_over_what_only_the_dreamcast_compiles(self):
        text = GUARDED.format('#ifdef DREAMCAST\n/* faster: */\nshz_f();\n#else\nplain();\n#endif')
        self.assertEqual(chosen(text), text.split('\n'))

    def test_keeps_the_line_numbers(self):
        text = GUARDED.format('shz_f();') + '\nlast;'
        kept = xbox_sides.choose('a.c', text).split('\n')
        self.assertEqual(kept.index('last;'), text.split('\n').index('last;'))

    def test_a_row_overrides_the_rule(self):
        text = GUARDED.format('/* faster: and\n * safer */\nsafer();')
        self.assertEqual(chosen(text, ('port', 'faster: and safer')), text.split('\n'))
        self.assertEqual(chosen(GUARDED.format('wave();'), ('shipped', 'wave();')), ['shipped();'])

    def test_a_row_names_an_empty_side_by_its_else(self):
        self.assertEqual(chosen('#ifdef NONMATCHING\n#else\nint s;\n#endif', ('shipped', 'int s;')), ['int s;'])

    def test_a_row_that_names_nothing_fails(self):
        with self.assertRaises(SystemExit):
            chosen(GUARDED.format('a();'), ('shipped', 'gone();'))


if __name__ == '__main__':
    unittest.main()
