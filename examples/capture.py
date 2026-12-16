"""Reproduce the bundled fictional session. Run from any directory with a built executable."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urlencode
from urllib.request import Request, urlopen

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("binary", help="Path to the compiled course_planner executable")
args = parser.parse_args()
server = subprocess.Popen([str(Path(args.binary).resolve()), "--server-only"], cwd=root,
                          text=True, stdout=subprocess.PIPE)
try:
    base = re.search(r"http://127\.0\.0\.1:\d+/", server.stdout.readline())[0]
    def post(action, params, body=""):
        req = Request(base+"api/"+action+"?"+urlencode(params), data=body.encode(), method="POST")
        with urlopen(req, timeout=10) as response:
            return json.load(response)
    options = {"session": post("session", {})["session"], "program": "stats", "year": "2026", "cap": "15"}
    history = (root/"examples/fictional-history.md").read_text(encoding="utf-8")
    review = post("review", options, history)
    print("FICTIONAL HISTORY\nTerm | Course | Units | Grade | Title or source | Status")
    for row in review["rows"]:
        print(" | ".join(row["values"]))
    print(f'\n{len(review["rows"])} rows, {review["modeledUnits"]/100:g} modeled earned units, '
          f'{review["ipUnits"]/100:g} in progress. Entry {review["entry"]}, first open {review["first"]}.')
    print("\nIs this course history accurate?\nConfirm and generate plan\n")
    options["revision"] = review["revision"]
    plan = post("confirm", options)
    print(plan["outcome"],plan["finish"],sep=" | ")
    for term in plan["terms"]:
        courses = ", ".join(c["label"]+" ["+c["kind"]+"]" for c in term["courses"])
        print(f'{term["term"]} ({term["units"]/100:g} units)  {courses}')
    print(f'Projected total {plan["projectedUnits"]/100:g}. Upper division {plan["upperUnits"]/100:g}. '
          f'Residency {plan["residence"]/100:g}. Independent issues {len(plan["checks"])}.')
    print("\nDELAY SCENARIO")
    delay = post("delay",dict(options,course="STAT551A",to="SP29"))
    print("STAT 551A, earliest requested term SP29")
    for change in delay["changes"]:print(change)
    print("Original graduation",delay["baseline"],"| Revised graduation",delay["scenario"]["finish"])
    for condition in plan["conditions"]: print("Condition:",condition)
    review = post("review",dict(options,program="cs"),history)
    print("\nUNSUPPORTED PROGRAM");print(*review["warnings"],sep="\n")
    print(f'History rows: {len(review["rows"])}. Confirmation enabled: {review["canConfirm"]}.')
finally:
    server.terminate()
    server.wait()
    server.stdout.close()
