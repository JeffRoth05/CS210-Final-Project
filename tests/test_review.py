"""Offline integration tests against the compiled C++ application and its local HTTP API."""
import csv
import json
import os
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen

ROOT = pathlib.Path(__file__).resolve().parents[1]
SAMPLE = (ROOT / "examples" / "fictional-history.md").read_text(encoding="utf-8")
HEADER = "| Course Term | Course | Units | Grade | Title | Status |\n|---|---|---|---|---|---|\n"
def row(term, code, units, grade, title="Fictional course", status="Complete Course"):
    return "| " + " | ".join((term, code, units, grade, title, status)) + " |\n"
def positions(plan):
    return {c["id"]: t["code"] for t in plan["terms"] for c in t["courses"] if c["kind"]=="Planned"}

class Server:
    def __init__(self, binary, cwd):
        self.process = subprocess.Popen([str(binary), "--server-only"], cwd=cwd, text=True,
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.url = re.search(r"http://127\.0\.0\.1:\d+/", self.process.stdout.readline())[0]
    def close(self):
        self.process.terminate()
        self.process.wait(timeout=4)
        self.process.stdout.close()
        self.process.stderr.close()
    def req(self, endpoint, options=None, body=None, method="POST"):
        request = Request(self.url+"api/"+endpoint+"?"+urlencode(options or {}),
                          method=method, data=None if body is None else body.encode("utf-8"))
        with urlopen(request, timeout=10) as response:
            return json.load(response)

class ReviewWorkflow(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory()
        cls.binary=pathlib.Path(os.environ.get("PLANNER_BINARY",str(pathlib.Path(cls.temp.name)/"planner"))).resolve()
        if not os.environ.get("PLANNER_BINARY"):
            subprocess.run(["g++","-std=c++17",str(ROOT/"src/main.cpp"),"-o",str(cls.binary)],check=True)
        cls.server=Server(cls.binary,ROOT)
    @classmethod
    def tearDownClass(cls):
        cls.server.close()
        cls.temp.cleanup()
    def setUp(self):
        self.opts={"session":self.server.req("session")["session"],"program":"stats","year":"2026","cap":"15"}
    def review(self, raw=SAMPLE, **options):
        result=self.server.req("review",dict(self.opts,**options),raw)
        self.opts["revision"]=result["revision"]
        return result
    def confirm(self):
        return self.server.req("confirm",self.opts)
    def rejected(self, status, ep, opts=None, method="POST"):
        with self.assertRaises(HTTPError) as error:self.server.req(ep,opts or self.opts,method=method)
        self.assertEqual(error.exception.code,status)

    def test_exact_review_rows_and_source_lines(self):
        v=self.review()
        expected=[("SP24","HIST 109","3.00","CR","AP: United States History","Complete Course"),
                  ("SP24","HIST 110","3.00","CR","AP: United States History","Complete Course"),
                  ("FA24","CS 150","0.00","F","Fictional Valley College : COMP 11","Complete Course"),
                  ("SP25","CS 150","3.00","B-","Fictional Valley College : COMP 11","Complete Course"),
                  ("SP25","CS 150L","1.00","A","Fictional Valley College : COMP 11L","Complete Course"),
                  ("FA26","MATH 150","4.00","A-","Calculus I","Complete Course"),
                  ("FA26","STAT 250","3.00","B","Statistical Principles and Practices","Complete Course"),
                  ("FA26","RWS 100","3.00","B+","Rhetoric of Written Argument","Complete Course"),
                  ("SP27","MATH 151","4.00","IP","Calculus II","In Progress Course")]
        self.assertEqual([tuple(r["values"]) for r in v["rows"]],expected)
        self.assertEqual([r["line"] for r in v["rows"]],list(range(5,14)))
        for r in v["rows"]: self.assertEqual(r["raw"],SAMPLE.splitlines()[r["line"]-1])
        self.assertEqual((v["modeledUnits"],v["ipUnits"],v["entry"],v["first"]),(2000,400,"FA26","FA27"))
        self.assertEqual([r["origin"] for r in v["rows"]],["AP"]*2+["Transfer"]*3+["SDSU"]*4)
        self.assertEqual(v["rows"][2]["state"],"Finished, no credit")

    def test_repeated_headers_formatting_and_unmatched_transfer(self):
        raw=HEADER+"\n"+row("FA25","**pol s 102**","3.00","B-","SDSU: Politics")+HEADER+row("SP26","ZZ 2T0888>U","0.00","F",r"Transfer: Lab \| studio","✓ Complete Course")
        v=self.review(raw);a,b=v["rows"]
        self.assertEqual((a["line"],a["values"][1],a["id"],a["grade"],a["units"]),(4,"pol s 102","POLS102","B-",300))
        self.assertIn("**pol s 102**",a["raw"]);self.assertEqual(a["originalFields"][1]," **pol s 102** ")
        self.assertEqual((b["values"][4],b["matched"],b["state"]),("Transfer: Lab | studio",False,"Finished, no credit"))
        self.assertTrue(v["canConfirm"])
    def test_grade_controls_status_in_tab_and_pipe_tables(self):
        raw = ("Term | Course | Units | Grade | Title or source | Status\n"
               "Course Term  | Course \tUnits \tGrade \tTitle \tStatus\n"
               "FA25 \tZZ 2T0111>U \t0.00 \tF \tTransfer: Sample attempt \t\n"
               "[Line 3] SP27\tMATH 151\t4.00\tIP\tExample calculus\tComplete Course\n"
               "| SU26 | ENV S101 | 2.00 | CR | AP : Fictional exam |\n"
               "FA26\tCS 150L\t1.00\tB-\tExample lab\tIn Progress Course")
        v = self.review(raw)
        self.assertTrue(v["canConfirm"])
        self.assertEqual(len(v["rows"]), 4)
        self.assertEqual(v["ipUnits"], 400)
        self.assertEqual(v["rows"][0]["state"], "Finished, no credit")
        self.assertEqual(v["rows"][1]["values"][5], "In Progress Course")
        self.assertEqual(v["rows"][2]["values"][1:5], ["ENV S101","2.00","CR","AP : Fictional exam"])
        self.assertEqual(v["rows"][3]["values"][5], "Complete Course")
        self.assertEqual(v["rows"][1]["raw"], raw.splitlines()[3])
        self.confirm()

    def test_headerless_transcript_and_markdown_breaks(self):
        finished = [["FA25",f"ZZ {100+i}","3.00","B","Example course"] for i in range(26)]
        finished += [["FA25","ZZ 2T0123>U","0.00","F","Transfer: Sample course"]]
        pending = [[term,f"ZZ {300+i}",units,"IP","Example field course"]
                   for i,(term,units) in enumerate([("FA26","3.00")]*5+
                       [("SP27","3.00")]*3+[("SP27","4.00")])]
        rows = finished + pending
        tabbed = "\n".join("\t".join(r)+"\t" for r in rows)
        pipes = ["Term | Course | Units | Grade | Title or source | Status"] + [
            " | ".join(r+["In Progress Course" if r[3]=="IP" else "Complete Course"]) for r in rows]
        for raw in (tabbed, ("\\"+"\n").join(pipes)):
            v=self.review(raw)
            self.assertEqual(len(v["rows"]),36)
            self.assertTrue(v["canConfirm"])
            self.assertEqual(v["ipUnits"],2800)
            self.assertEqual(v["rows"][26]["state"],"Finished, no credit")
            self.assertEqual(v["rows"][0]["values"][4],"Example course")
            self.confirm()
        self.assertFalse(self.review("")["canConfirm"])
        self.assertTrue(self.review(HEADER)["canConfirm"])
        self.assertFalse(self.review(tabbed+"\ninvalid line")["canConfirm"])
        self.rejected(422,"confirm")

    def test_bad_rows_retained_and_cannot_confirm(self):
        raw=HEADER+row("XX26","ZZ","1.50","A")+row("SP26","ZZ","bad","A")+row("SP26","ZZ","0","?","Synthetic","mystery")+"unknown fragment\n| | | | | | |\n"
        v=self.review(raw);self.assertEqual(len(v["rows"]),5);self.assertTrue(all(not r["valid"] for r in v["rows"]))
        self.assertIn("unknown fragment",[r["raw"] for r in v["rows"]]);self.rejected(422,"confirm")
    def test_future_ip_and_decimal_units_reserve_room(self):
        v=self.review(SAMPLE+row("SP27","UNMATCHED X","1.50","IP","Unassigned","In Progress"))
        self.assertEqual(v["ipUnits"],550);p=self.confirm();t=next(t for t in p["terms"] if t["code"]=="SP27")
        self.assertEqual(sum(c["units"] for c in t["courses"] if c["kind"]=="In progress"),550)
        self.assertLessEqual(t["units"],1500);self.assertNotIn("MATH151",positions(p))
    def test_review_confirm_edit_replace_and_cancel(self):
        v=self.review();self.rejected(409,"plan",method="GET");self.confirm();self.assertEqual(self.server.req("plan",self.opts,method="GET")["earnedUnits"],2000)
        self.server.req("edit",self.opts);self.rejected(409,"plan",method="GET")
        v2=self.review(SAMPLE.replace("4.00 | IP","3.50 | IP"));self.assertEqual(v2["ipUnits"],350)
        self.rejected(409,"confirm",dict(self.opts,revision=v["revision"]));self.confirm()
        self.review(SAMPLE);self.rejected(409,"plan",method="GET")
        self.server.req("cancel",self.opts);self.rejected(409,"confirm");self.rejected(409,"plan",method="GET")
    def test_unsupported_and_missing_program_still_preview(self):
        for program,year in [("cs","2026"),("stats","2025"),("","")]:
            v=self.review(program=program,year=year);self.assertEqual(len(v["rows"]),9)
            self.assertFalse(v["supported"]);self.rejected(422,"confirm")
    def test_metadata_and_entry_override(self):
        raw="Program: Statistics B.S. with Emphasis in Data Science\nCatalog year: 2026\n"+HEADER+row("SP20","HIST 109","3","CR","AP: U.S. History")
        v=self.review(raw,program="",year="",entry="SP27")
        self.assertTrue(v["canConfirm"]);self.assertEqual((v["entry"],v["first"]),("SP27","SP27"))
    def test_sample_on_time_and_independent_semester_invariants(self):
        self.review(first="SP27");p=self.confirm()
        self.assertEqual((p["finish"],p["window"],len(p["terms"])),("Spring 2030","Spring 2030",8))
        self.assertEqual((p["checks"],p["blockers"],p["projectedUnits"]),([],[],12000))
        when=positions(p);self.assertEqual(when["CS160"],when["CS160L"])
        self.assertEqual(when["STAT551A"],"FA28");self.assertEqual(when["STAT551B"],"SP29")
        planned=[i for t in p["terms"] for i in t["courses"] if i["kind"]=="Planned"]
        self.assertEqual(len(planned),len(set(i["id"] for i in planned)))
        for t in p["terms"]:
            self.assertEqual(t["units"],sum(i["units"] for i in t["courses"]));self.assertLessEqual(t["units"],p["cap"])
        self.assertTrue(all(i["offering"] in ("Projected","Confirmed") for i in planned))
        self.assertTrue(any("IP assumed passing" in i["proof"] for i in planned))
    def test_delayed_fall_chain_and_unchanged_baseline(self):
        self.review(first="SP27");before=self.confirm()
        d=self.server.req("delay",dict(self.opts,course="STAT551A",to="SP29"))
        self.assertEqual((d["baseline"],d["scenario"]["finish"]),("Spring 2030","Fall 2030"))
        self.assertEqual(positions(d["scenario"])["STAT551A"],"FA29");self.assertTrue(any("STAT 580 (downstream)" in s for s in d["changes"]))
        self.assertEqual(before,self.server.req("plan",self.opts,method="GET"))
    def test_elective_and_database_preference(self):
        self.review(choices="STAT575,STAT550,CS514");p=self.confirm();when=positions(p)
        self.assertTrue({"STAT575","STAT550","CS514"}<=when.keys())
        self.assertNotIn("STAT420",when)
        self.assertEqual(len({"STAT520","STAT550","STAT560","STAT575"} & when.keys()),3)
        self.assertEqual(len({"STAT580","STAT585"} & when.keys()),1)
    def test_calculus_grade_and_retake_credit(self):
        v=self.review(SAMPLE.replace("4.00 | A-","4.00 | C-").replace(row("SP27","MATH 151","4.00","IP","Calculus II","In Progress Course"),""),assume="CALCPLACE")
        self.assertEqual(v["modeledUnits"],2000);p=self.confirm();self.assertIn("MATH150",positions(p))
        self.assertEqual(p["earnedUnits"],2000);self.assertEqual(p["checks"],[])
    def test_weak_cap_and_fixed_overload(self):
        self.review(cap="2");p=self.confirm();self.assertEqual((p["outcome"],p["finish"]),("Partial plan",""))
        self.assertTrue(any("cap" in s.lower() for s in p["blockers"]));self.assertTrue(any("exceeds cap" in s for s in p["checks"]))
    def test_aliases_duplicate_credit_and_ap_california(self):
        v=self.review(HEADER+row("FA24","BDA 572","3","B","Transfer: Fictional University")+row("SP25","LING 572","3","A","Transfer: Fictional University"))
        self.assertEqual(v["modeledUnits"],300)
        self.review();p=self.confirm()
        state=next(n for n in p["requirements"] if n["name"].startswith("California state"))
        self.assertEqual((state["earned"],state["projected"]),(False,True))
    def test_posted_calculus_and_external_history(self):
        raw = HEADER + row("SU24","ZZ 111","0","F","Transfer: Fictional course")
        for code,exam in [("MATH 150","AB"),("MATH 151","BC")]:
            raw += row("FA25",code,"4.00","CR","AP : MATHEMATICS CALCULUS "+exam)
        raw += row("FA25","COMM 103","3","B")
        self.review(raw,entry="FA25"); plan=self.confirm()
        self.assertFalse({"MATH140","MATH141","MATH150","MATH151"} & positions(plan).keys())
        self.assertEqual([(r["course"],r["units"]) for r in plan["externalHistory"]],
                         [("ZZ 111",0),("MATH 150",400),("MATH 151",400)])
        fall=next(t for t in plan["terms"] if t["code"]=="FA25")
        self.assertEqual([c["id"] for c in fall["courses"]],["COMM103"])
        self.assertEqual((fall["units"],plan["earnedUnits"]),(300,1100))

    def test_full_audit_import(self):
        raw=(ROOT/"examples"/"fictional-audit.txt").read_text()
        result=self.review(raw,program="",year="")
        self.assertTrue(result["canConfirm"])
        self.assertEqual((result["year"],len(result["rows"]),result["reportedUnits"],result["ipUnits"]),("2026",4,400,300))
        audit=self.confirm()
        sections={g["name"]:g["details"] for g in audit["auditSections"]}
        self.assertEqual(sections["General education catalog"],["2025"])
        self.assertIn("NEEDS: 6 COURSES",str(sections["MAJOR REQUIREMENTS"]))
        self.assertIn("580 OR 585",str(sections["MAJOR REQUIREMENTS"]))
        self.assertIn("IN PREPARATION",str(sections["Approved program exceptions"]))
        self.assertNotIn("Fictional Example",str(audit))
        self.assertEqual(result["rows"][0]["grade"],"F")
        self.assertEqual(audit["firstPlanningTerm"],"Fall 2027")
        self.assertTrue(positions(audit))
        self.assertTrue(self.server.req("plan",self.opts,method="GET")["isAudit"])

    def test_same_requirement_replacement(self):
        self.review()
        plan=self.confirm()
        term=positions(plan)["RWS305W"]
        opts=dict(self.opts,course="RWS305W",term=term)
        candidates=self.server.req("replacements",opts,method="GET")
        self.assertIn("PUB350W",candidates)
        self.rejected(422,"replace",dict(opts,replacement="STAT410"))
        result=self.server.req("replace",dict(opts,replacement="PUB350W"))
        changed=result["plan"]
        self.assertEqual(positions(changed)["PUB350W"],term)
        self.assertNotIn("RWS305W",positions(changed))
        self.assertEqual((changed["checks"],changed["finish"]),(plan["checks"],plan["finish"]))
        self.rejected(409,"replace",dict(opts,replacement="PUB350W"))
        self.assertEqual(self.server.req("plan",self.opts,method="GET"),changed)

    def test_credit_uses_and_lab_pairings(self):
        catalog={c["id"]:c for c in self.server.req("catalog",method="GET")}
        self.assertIn("GE 2 · Quantitative reasoning",catalog["MATH150"]["uses"])
        self.assertIn("Preparation for the major (35 units)",catalog["MATH150"]["uses"])
        self.assertEqual(catalog["CS150"]["labs"],["CS150L"])
        self.assertEqual(catalog["ASTR101"]["labs"],["ASTR109"])

    def test_catalog_approved_exam_and_database_exclusion(self):
        raw=HEADER+row("SP25","MATH 150","4.00","CR","AP: Calculus AB (score 4)")+row("FA25","CS 503","3","A")+row("SP26","CS 514","3","A")
        v=self.review(raw);self.assertEqual(v["modeledUnits"],700);self.assertNotIn("MATH150",positions(self.confirm()))
    def test_two_tabs_keep_their_own_histories(self):
        self.review();self.confirm();second=self.server.req("session")["session"]
        self.server.req("review",dict(self.opts,session=second),HEADER)
        self.rejected(409,"plan",dict(self.opts,session=second),method="GET")
        self.assertEqual(self.server.req("plan",self.opts,method="GET")["earnedUnits"],2000)
    def test_real_cycle_and_escapable_alternative(self):
        with tempfile.TemporaryDirectory() as tmp:
            target=pathlib.Path(tmp)/"data/2026";shutil.copytree(ROOT/"data/2026",target)
            path=target/"courses.tsv"
            with path.open(encoding="utf-8") as f: rec=list(csv.reader(f,delimiter="\t"))
            for cr in rec[1:]:
                if cr[0]=="STAT 585":cr[3]="STAT580"
                if cr[0]=="STAT 580":cr[3]="STAT585"
                if cr[0]=="STAT 200":cr[3]="STAT200/CS150"
            with path.open("w",encoding="utf-8",newline="") as f:csv.writer(f,delimiter="\t",lineterminator="\n").writerows(rec)
            srv=Server(self.binary,tmp)
            try:
                opts=dict(self.opts,session=srv.req("session")["session"]);v=srv.req("review",opts,SAMPLE)
                p=srv.req("confirm",dict(opts,revision=v["revision"]))
                self.assertTrue(any("cycle" in x for x in p["blockers"] if "STAT 580" in x))
                self.assertIn("STAT200",positions(p));self.assertEqual(p["finish"],"")
            finally:srv.close()
    def test_auto_first_semester_from_latest_enrollment(self):
        for term,expected in [("WI28","SP28"),("SP28","FA28"),("SU28","FA28"),("FA28","SP29")]:
            v=self.review(HEADER+row(term,"CS 210","3","IP")+row("FA25","STAT 250","3","A"))
            self.assertEqual(v["first"],expected)
            self.assertEqual(v["entry"],"FA25")
        self.assertEqual(self.review(HEADER,entry="SP28")["first"],"SP28")
        self.assertEqual(self.review(SAMPLE,first="SP27")["first"],"SP27")

    def test_missing_header_and_distinct_offering_tiers(self):
        self.assertTrue(self.review(row("FA26","STAT 250","3","B"))["canConfirm"])
        self.review(HEADER+row("FA25","STAT 250","3","B"),entry="FA25",assume="CALCPLACE,WRITEPLACE")
        p=self.confirm();actual=next(x for t in p["terms"] for x in t["courses"] if x["id"]=="STAT250")
        self.assertEqual(actual["offering"],"Confirmed")
        self.assertTrue(any(x["offering"]=="Projected" for t in p["terms"] for x in t["courses"]))
        cat=self.server.req("catalog",method="GET");self.assertEqual(next(i["seasons"] for i in cat if i["id"]=="CS503"),"")
    def test_terminal_confirmation_gate(self):
        text=SAMPLE+".end\nstats\n2026\nFA26\n15\n\n\n"
        for cmd,planned in [("Cancel",False),("Confirm and generate plan",True)]:
            x=subprocess.run([str(self.binary),"--cli"],cwd=ROOT,input=text+cmd+"\n",text=True,capture_output=True,check=True)
            self.assertIn("Is this course history accurate?",x.stdout)
            self.assertEqual("Earliest conditional completion found" in x.stdout,planned)
