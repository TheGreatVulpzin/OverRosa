"""Tests of tools/benchmark/report.py: a fake results folder gives a report and charts."""
import csv
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import report  # noqa: E402

EXTRA = [c for c, _, _ in report.ch.STAGE_ROWS] + [c for c, _, _ in report.ch.CPU_ROWS]
HEADER = ["period_ms", "work_ms", "ticks_ms", "gpu_ms", "n_bonds", "phys_hash", "phase"] + [c for c in EXTRA if c not in ("gpu_ms",)]
PHASES = ["demo_first", "demo_third", "setup", "best", "median", "worst"]
SCALE = {"demo_first": 0.6, "demo_third": 0.7, "setup": 5.0, "best": 0.5, "median": 0.9, "worst": 6.0}  # the time of a frame by part


def write_log(folder, name, period, ticks, hashes=None, frames_per_part=60):
    with open(os.path.join(folder, name + ".csv"), "w", newline="") as handle:
        w = csv.writer(handle)
        w.writerow(HEADER)
        i = 0
        for phase, part in enumerate(PHASES, start=1):
            for _ in range(frames_per_part):
                row = {"period_ms": period * SCALE[part] + (i % 5) * 0.1, "work_ms": period * 0.6, "ticks_ms": ticks, "gpu_ms": 8, "n_bonds": 3000,
                       "phys_hash": (hashes or [0] * 10000)[i], "phase": phase}
                w.writerow([row.get(c, 0.5) for c in HEADER])
                i += 1


def make_folder(modes, hash_runs=()):
    folder = tempfile.mkdtemp()
    jobs = []
    for mode, workers, period, ticks in modes:
        job_id = "bench_%s_%d_h0_1" % (mode, workers)
        write_log(folder, job_id, period, ticks)
        jobs.append({"id": job_id, "scene": "bench", "mode": mode, "workers": workers, "seconds": 60, "ok": 1, "hash": 0})
    for mode, same in hash_runs:
        job_id = "bench_%s_0_h1_1" % mode
        write_log(folder, job_id, 50, 20, hashes=list(range(10000)) if same else list(range(1, 10001)))
        jobs.append({"id": job_id, "scene": "bench", "mode": mode, "workers": 0, "seconds": 60, "ok": 1, "hash": 1})
    with open(os.path.join(folder, "jobs.csv"), "w", newline="") as handle:
        w = csv.DictWriter(handle, fieldnames=["id", "scene", "mode", "workers", "seconds", "ok", "hash"])
        w.writeheader()
        w.writerows(jobs)
    meta = {"name": "Test", "date": "2026-12-17 10:00", "phases": PHASES,
            "hardware": {"cpu": "Test(R) CPU @ 3.0GHz", "cores": 8, "threads": 16, "ram_gb": 32.0, "gpu": "Test GPU", "os": "Windows 11"}}
    with open(os.path.join(folder, "meta.json"), "w") as handle:
        json.dump(meta, handle)
    return folder


class ReportTests(unittest.TestCase):
    def test_full_report(self):
        modes = [("vanilla", 0, 50.0, 25.0), ("plus", 0, 45.0, 20.0), ("multi", 0, 35.0, 20.0), ("multi", 2, 30.0, 12.0), ("multi", 4, 28.0, 8.0),
                 ("auto", 14, 27.0, 5.0)]
        folder = make_folder(modes, [("vanilla", True), ("multi", True), ("auto", False)])
        self.assertEqual(report.main(["report.py", folder]), 0)
        for name in ("REPORT.txt", "stats.csv", "chart_overall.png", "chart_stress.png", "chart_part_worst.png", "chart_timeline.png", "chart_threads.png",
                     "profile_vanilla_worst.png", "profile_auto_best.png"):
            self.assertTrue(os.path.exists(os.path.join(folder, name)), name)
        text = open(os.path.join(folder, "REPORT.txt")).read()
        self.assertIn("SAME in every frame", text)
        self.assertIn("differs from frame", text)
        self.assertIn("Test GPU", text)
        self.assertIn("PART WORST", text)
        self.assertIn("P98", text)
        self.assertNotIn("PART SETUP", text)  # the menus are not counted

    def test_no_worker_jobs_still_reports(self):
        folder = make_folder([("vanilla", 0, 50.0, 25.0), ("multi", 0, 35.0, 20.0)])
        self.assertEqual(report.main(["report.py", folder]), 0)
        self.assertTrue(os.path.exists(os.path.join(folder, "chart_overall.png")))
        self.assertFalse(os.path.exists(os.path.join(folder, "chart_threads.png")))

    def test_subtitle_is_one_line(self):
        meta = {"hardware": {"cpu": "Intel(R) Core(TM) i9-14900K CPU @ 3.20GHz", "cores": 24, "threads": 32, "ram_gb": 64.0, "gpu": "NVIDIA GeForce RTX 4090"}}
        line = report.machine_line(meta)
        self.assertNotIn("\n", line)
        self.assertIn("RTX 4090", line)
        self.assertNotIn("(R)", line)


if __name__ == "__main__":
    unittest.main()
