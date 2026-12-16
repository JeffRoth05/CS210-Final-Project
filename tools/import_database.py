"""Rebuild offline browser indexes and the executable Statistics rule overlay."""
import csv
import json
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
imports = root / "data/imports"
catalog = list(csv.DictReader((imports/"SDSU_Catalog_2026-2027.csv").open(encoding="utf-8-sig")))
maps = json.loads((imports/"SDSU_Major_Roadmaps_2026-2027.json").read_text())
major = maps["majors"]["Statistics, Emphasis in Data Science, B.S."]
courses = []
for record in catalog:
    code,title = record["Course Title"].split(" - ",1)
    courses.append(dict(label=code,title=title,unitsText=record["Units"],prerequisite=record["Prerequisites"],terms=record["Terms offered"],department=record["Course Department"]))
def key(label):
    return "".join(label.upper().split())
by_id = {key(c["label"]): c for c in courses}
slots = {}
for y,year in enumerate(major["years"].values()):
    for t,term in enumerate(year["terms"].values()):
        for c in term["courses"]:
            if c.get("course_number"):
                slots.setdefault(key(c["course_number"]), 2*y+t+1)
path=root/"data/2026/courses.tsv"
with path.open() as source: rows=list(csv.DictReader(source,delimiter="\t"))
for row in rows:
    code=key(row["id"])
    if code in slots: row["sequence_hint"]=str(slots[code])
    c=by_id.get(code)
    if c:
        row["title"]=c["title"]
        # Compile unambiguous course-only clauses. Preserve curated rules for prose,
        # minimum grades, substitutions, placement and concurrent enrollment.
        text=c["prerequisite"].split("Proof of completion")[0].strip().rstrip(".")
        refs=re.split(r"\s+(and|or)\s+|,\s*",text,flags=re.I)
        ids=[key(x) for x in refs[::2]]
        operators={x.lower() for x in refs[1::2] if x}
        known={key(other["id"]) for other in rows}
        if ids and all(ref in known for ref in ids) and len(operators)<=1 and ":" not in row["prerequisite_groups"]:
            row["prerequisite_groups"]=("/" if operators=={"or"} else ",").join(ids)
        if c["terms"]:
            row["seasons"]=",".join({"Fall":"FA","Spring":"SP","Summer":"SU"}[s] for s in c["terms"].split("/"))
            row["offer_note"]="Typical terms from supplied 2026–27 catalog extract: "+c["terms"]
            row["source"]=maps["source_url"]
with path.open("w") as out:
    w=csv.DictWriter(out,rows[0].keys(),delimiter="\t",lineterminator="\n");w.writeheader();w.writerows(rows)
(root/"ui/database.json").write_text(json.dumps(dict(courses=courses,**maps),separators=(",",":")))
(root/"data/2026/majors.tsv").write_text("program\tsource\n"+"".join(name+"\t"+m["source_url"]+"\n" for name,m in maps["majors"].items()))
