"""Tests of tools/svs_manifest.py on a small tree."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import svs_manifest  # noqa: E402


class Manifest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        kit = "\n".join(f"add_executable({name} instrumentation/tests/{name}.c src/common/rules.c)" for name in svs_manifest.KIT)
        self.put("instrumentation/targets.cmake", kit)
        for name in svs_manifest.KIT:
            self.put(f"instrumentation/tests/{name}.c", '#include "golden.h"\n')
        self.put("instrumentation/tests/golden.h", "")
        self.put("src/common/rules.c", "")
        self.put("src/host/host.c", '#include "wire.h"\n#include <stdio.h>\n#include "files.h"\n')
        self.put("src/host/host_service.c", '#include "not_there.h"\n')
        self.put("src/common/wire.h", '#include "text.h"\n')
        self.put("src/common/wire.c", '#include "deep.h"\n')
        for name in ("text.h", "deep.h", "deep.c", "files.h", "files.c", "alone.c"):
            self.put(f"src/common/{name}", "")

    def tearDown(self):
        self.folder.cleanup()

    def put(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_closure(self):
        self.assertEqual(svs_manifest.closure(self.root), [
            "common/deep.c", "common/deep.h", "common/files.h", "common/rules.c", "common/text.h", "common/wire.c", "common/wire.h", "host/host.c"])

    def test_an_include_from_another_folder_is_refused(self):
        self.put("src/host/host.c", '#include "client.h"\n')
        with self.assertRaises(SystemExit):
            svs_manifest.closure(self.root)

    def test_the_kit_has_its_headers(self):
        tests, sources = svs_manifest.kit_sources(self.root)
        self.assertIn("instrumentation/tests/golden.h", tests)
        self.assertEqual(sources, ["src/common/rules.c"])

    def test_a_list_of_the_build_gives_its_sources(self):
        kit = "\n".join(f"add_executable({name} instrumentation/tests/{name}.c ${{MOD_RECORD_SOURCES}})" for name in svs_manifest.KIT)
        self.put("instrumentation/targets.cmake", kit)
        self.put("CMakeLists.txt", "set(MOD_RECORD_SOURCES src/common/alone.c\n    src/common/rules.c)\n")
        self.assertEqual(svs_manifest.kit_sources(self.root)[1], ["src/common/alone.c", "src/common/rules.c"])


if __name__ == "__main__":
    unittest.main()
