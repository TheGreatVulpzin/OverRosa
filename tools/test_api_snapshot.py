"""Tests of tools/api_snapshot.py. Run: python -I tools/test_api_snapshot.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import api_snapshot as sn  # noqa: E402

HEADER = """/* comment */
#ifndef X_H
#define X_H
#define LIMIT 10
#define SQUARE(a) ((a) * (a))
typedef struct Config { int a; /* note */ int b; } Config;
typedef enum Mode { MODE_A, MODE_B } Mode;
typedef int (*Callback)(void *user, int value);
int host_run(Config *config, Mode mode);
const char *host_name(void);
extern int shared_count;
#endif
"""


class SnapshotTests(unittest.TestCase):
    def test_every_kind_of_declaration_has_a_name(self):
        entries = sn.parse_header(HEADER)
        self.assertEqual(sorted(entries), ["data shared_count", "define LIMIT", "define SQUARE", "function host_name", "function host_run",
                                           "type Callback", "type Config", "type Mode"])
        self.assertEqual(entries["define LIMIT"], "#define LIMIT 10")
        self.assertEqual(entries["type Config"], "typedef struct Config { int a; int b; } Config;")

    def test_comments_and_spaces_do_not_change_the_text(self):
        spaced = HEADER.replace("int a;", "int   a;  // another note\n")
        self.assertEqual(sn.parse_header(HEADER), sn.parse_header(spaced))

    def compare(self, new_header):
        old = {f"h :: {k}": v for k, v in sn.parse_header(HEADER).items()}
        new = {f"h :: {k}": v for k, v in sn.parse_header(new_header).items()}
        return sn.compare(old, new)

    def test_a_removed_or_changed_name_is_a_break(self):
        broken, _, _ = self.compare(HEADER.replace("const char *host_name(void);", ""))
        self.assertEqual(broken, ["removed: h :: function host_name"])
        broken, _, _ = self.compare(HEADER.replace("Mode mode", "int mode"))
        self.assertEqual(broken, ["changed: h :: function host_run"])
        broken, _, _ = self.compare(HEADER.replace("#define LIMIT 10", "#define LIMIT 11"))
        self.assertEqual(broken, ["changed: h :: define LIMIT"])

    def test_a_member_in_the_middle_is_a_break_and_one_at_the_end_is_not(self):
        broken, grown, _ = self.compare(HEADER.replace("int b;", "int c; int b;"))
        self.assertEqual((len(broken), len(grown)), (1, 0))
        broken, grown, _ = self.compare(HEADER.replace("int b;", "int b; int c;"))
        self.assertEqual((broken, grown), ([], ["extended: h :: type Config"]))
        broken, grown, _ = self.compare(HEADER.replace("MODE_A, MODE_B", "MODE_A, MODE_B, MODE_C"))
        self.assertEqual((broken, grown), ([], ["extended: h :: type Mode"]))
        broken, grown, _ = self.compare(HEADER.replace("MODE_A, MODE_B", "MODE_B, MODE_A"))
        self.assertEqual(len(broken), 1)

    def test_a_new_name_is_added(self):
        broken, grown, added = self.compare(HEADER.replace("#endif", "int host_more(void);\n#endif"))
        self.assertEqual((broken, grown, added), ([], [], ["added: h :: function host_more"]))

    def test_the_headers_match_the_saved_snapshot(self):
        broken, _, _ = sn.compare(sn.load(sn.SNAPSHOT), sn.current())
        self.assertEqual(broken, [])


if __name__ == "__main__":
    unittest.main()
