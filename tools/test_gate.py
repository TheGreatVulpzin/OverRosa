"""Tests of tools/gate.py. Run: python -I tools/test_gate.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gate  # noqa: E402

SAMPLE = """name: CI
jobs:
  repo:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - name: One
        run: python -I tools/a.py
      - name: Two
        shell: cmd
        run: build\\\\x.exe
  windows:
    steps:
      - uses: ilammy/msvc-dev-cmd@v1
        with:
          arch: x86
      - name: Block
        shell: pwsh
        run: |
          foreach ($x in 1, 2) {
            Write-Output $x
          }
      - name: Last
        run: echo done
"""


class GateTests(unittest.TestCase):
    def test_steps_come_from_the_workflow(self):
        steps = gate.parse_workflow(SAMPLE)
        self.assertEqual([(s[0], s[1]) for s in steps], [("repo", "One"), ("repo", "Two"), ("windows", "Block"), ("windows", "Last")])
        self.assertEqual(steps[0][3], "python -I tools/a.py")
        self.assertEqual(steps[1][2], "cmd")
        self.assertIn("foreach ($x in 1, 2) {", steps[2][3])
        self.assertEqual(steps[2][3].count("\n"), 2)

    def test_a_uses_step_is_left_out(self):
        self.assertTrue(all("checkout" not in s[3] and "msvc" not in s[3] for s in gate.parse_workflow(SAMPLE)))

    def test_jobs_are_selected(self):
        steps = gate.parse_workflow(SAMPLE)
        self.assertEqual(len(gate.select(steps, ["windows"])), 2)
        self.assertEqual(gate.select(steps, ["nothing"]), [])

    def test_the_real_workflow_has_the_default_jobs(self):
        steps = gate.parse_workflow(gate.WORKFLOW.read_text(encoding="utf-8"))
        jobs = {s[0] for s in steps}
        for job in gate.DEFAULT_JOBS:
            self.assertIn(job, jobs)
        self.assertGreater(len(steps), 30)
        self.assertTrue(any("test_media_check" in s[3] for s in steps))


if __name__ == "__main__":
    unittest.main()
