import os
import pathlib
import json
import re
import subprocess
import tempfile
import unittest
import urllib.error
import urllib.request


ROOT = pathlib.Path(__file__).resolve().parents[1]


class PlannerCliTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.binary = pathlib.Path(cls.temp.name) / "course_planner"
        if os.environ.get("PLANNER_BINARY"):
            cls.binary = pathlib.Path(os.environ["PLANNER_BINARY"]).resolve()
            return
        subprocess.run(
            ["g++", "-std=c++17", "-Wall", "-Wextra", "-Wpedantic",
             str(ROOT / "src/main.cpp"), "-o", str(cls.binary)],
            check=True,
        )

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_planner(self, *args, cwd=ROOT):
        return subprocess.run([str(self.binary), "--sample-cli", *map(str, args)], cwd=cwd,
                              text=True, capture_output=True, check=False)

    def test_default_sample_audit_and_plan(self):
        result = self.run_planner()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("CS150 — complete", result.stdout)
        self.assertIn("Fall 2026 (6 units): CS210 CS250", result.stdout)

    def test_default_data_from_src_working_directory(self):
        result = self.run_planner(cwd=ROOT / "src")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("DEGREE AUDIT", result.stdout)

    def test_unit_cap_defers_course_to_later_term(self):
        result = self.run_planner("data/catalog.csv", "data/history.csv",
                                  "data/requirements.csv", 2026, 3, 4)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Fall 2026 (3 units): CS210", result.stdout)
        self.assertIn("Fall 2027 (3 units): CS250", result.stdout)

    def test_prerequisite_must_be_completed_in_an_earlier_term(self):
        with tempfile.TemporaryDirectory() as directory:
            history = pathlib.Path(directory) / "history.csv"
            history.write_text("course_id,term,grade\nCS150,Fall 2025,A\n")
            result = self.run_planner("data/catalog.csv", history,
                                      "data/requirements.csv", 2026, 15, 4)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Fall 2026 (3 units): CS160", result.stdout)
        self.assertIn("Spring 2027 (3 units): CS210", result.stdout)

    def test_best_repeated_attempt_satisfies_minimum_grade_once(self):
        with tempfile.TemporaryDirectory() as directory:
            history = pathlib.Path(directory) / "history.csv"
            history.write_text(
                "course_id,term,grade\nCS150,Fall 2024,D\n"
                "CS150,Spring 2025,B\nCS160,Fall 2025,B\n"
            )
            result = self.run_planner("data/catalog.csv", history,
                                      "data/requirements.csv", 2026, 15, 2)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("CS150 — complete", result.stdout)
        self.assertEqual(result.stdout.count("CS150 — complete"), 1)

    def test_missing_input_fails_with_actionable_error(self):
        result = self.run_planner("data/catalog.csv", "data/history.csv",
                                  "data/no-such-requirements.csv")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Cannot open requirements", result.stderr)

    def test_gui_server_serves_ui_and_planner_api(self):
        server = subprocess.Popen([str(self.binary), "--server-only"], cwd=ROOT / "src",
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True)
        try:
            line = server.stdout.readline().strip()
            match = re.search(r"http://127\.0\.0\.1:(\d+)/", line)
            self.assertIsNotNone(match, line)
            base = f"http://127.0.0.1:{match.group(1)}"
            with urllib.request.urlopen(base + "/", timeout=3) as response:
                page = response.read()
            self.assertIn(b"Course history", page)
            self.assertIn(b"Graduation plan", page)
            self.assertIn(b"Course catalog", page)
            with urllib.request.urlopen(base + "/api/catalog", timeout=3) as response:
                catalog = json.load(response)
            self.assertIn("STAT585", [course["id"] for course in catalog])
            with self.assertRaises(urllib.error.HTTPError) as error:
                urllib.request.urlopen(base + "/api/plan", timeout=3)
            self.assertEqual(error.exception.code, 409)
        finally:
            server.terminate()
            server.wait(timeout=3)
            if server.stdout:
                server.stdout.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
