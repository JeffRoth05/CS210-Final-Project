"""End-to-end UI acceptance. Requires Playwright and an installed Chromium browser."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from playwright.sync_api import expect, sync_playwright

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("binary")
args = parser.parse_args()
server = subprocess.Popen([str(Path(args.binary).resolve()), "--server-only"], cwd=root,
                          stdout=subprocess.PIPE, text=True)
try:
    url = re.search(r"http://127\.0\.0\.1:\d+/", server.stdout.readline())[0]
    with sync_playwright() as pw:
        launch = {"args":["--disable-dev-shm-usage","--disable-gpu"]}
        if os.environ.get("CHROMIUM_BINARY"):
            launch["executable_path"]=os.environ["CHROMIUM_BINARY"]
        browser = pw.chromium.launch(**launch)
        page = browser.new_page(viewport={"width":1280,"height":720})
        errors = []
        page.on("pageerror",lambda error:errors.append(str(error)))
        page.goto(url)
        page.click("#example")
        expect(page.locator("#history")).to_have_value(re.compile(r"4\.00 \| A-"))
        source = page.input_value("#history")
        page.click("#review-btn")
        preview = page.locator("#plain-history")
        expect(preview).to_contain_text("3.00 | B-")
        assert len(preview.inner_text().splitlines())==10
        expect(page.locator("#nav-plan")).to_be_disabled()
        page.click("#cancel")
        expect(page.locator("#history")).to_be_empty()
        print("PASS  Original source order, copyable preview, cancel and blank import form")
        page.click("#example")
        expect(page.locator("#history")).to_have_value(re.compile(r"4\.00 \| A-"))
        # Emulate a plain tab-separated paste from an academic history screen.
        lines = [line.strip().strip("|").split("|")[:5] for line in source.splitlines()]
        pasted = "\n".join("\t".join(cell.strip() for cell in cells) for cells in lines[4:])
        page.fill("#history",pasted.replace("4.00\tA-", "4.00\tB+"))
        page.click("#review-btn")
        expect(preview).to_contain_text("4.00 | B+")
        page.click("#edit")
        page.fill("#history",pasted)
        page.click("#review-btn")
        expect(preview).to_contain_text("4.00 | A-")
        expect(page.locator("#nav-plan")).to_be_disabled()
        page.click("#confirm")
        expect(page.locator("#plan-metrics")).to_contain_text("Fall 2030")
        expect(page.locator(".termcard")).to_have_count(9)
        expect(page.locator(".external-history tbody tr")).to_have_count(5)
        expect(page.locator(".external-history")).to_contain_text("Fictional Valley College")
        print("PASS  Edit, replacement, fresh confirmation and nine semester cards")
        page.click("#compare-open summary")
        page.select_option("#delay-course","STAT551A")
        page.fill("#delay-to","SP29")
        page.click("#delay-btn")
        expect(page.locator("#comparison")).to_contain_text("Revised completion: Fall 2030")
        expect(page.locator("#comparison")).to_contain_text("STAT 580 (downstream)")
        page.get_by_role("button",name="Show original plan").click()
        expect(page.locator("#plan-metrics")).to_contain_text("Fall 2030")
        with tempfile.TemporaryDirectory() as directory:
            file=Path(directory)/"plan.pdf"
            page.pdf(path=str(file),format="Letter")
            assert file.read_bytes().startswith(b"%PDF-")
        print("PASS  Delay comparison, original restoration and browser print output")
        writing=page.get_by_role("combobox",name=re.compile("Replace RWS 305W"))
        writing.select_option("PUB350W")
        expect(page.locator("#swap-feedback")).to_contain_text("PUB 350W")
        expect(page.locator(".termcard")).not_to_have_count(0)
        assert page.evaluate("document.fonts.check('16px Manrope')")
        page.set_viewport_size({"width":390,"height":844})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        page.set_viewport_size({"width":1280,"height":720})
        print("PASS  Same-semester writing course substitution, offline typeface and mobile layout")
        page.click("#nav-history")
        page.click("#edit")
        page.select_option("#program","other")
        page.click("#review-btn")
        expect(page.locator("#notices")).to_contain_text("Degree rules unavailable")
        expect(preview).to_contain_text("CS 150L")
        expect(page.locator("#confirm")).to_be_disabled()
        assert not errors,errors
        print("PASS  Unsupported major retains all rows and disables planning; no uncaught browser errors")
        page.click("#add-review")
        expect(page.locator("#add-term")).to_have_value("FA27")
        page.fill("#add-search","CS150")
        page.select_option("#add-choice","CS150")
        page.fill("#add-term","FA25")
        page.select_option("#add-grade","B+")
        page.locator("#add-labs input").check()
        page.locator("#add-labs select").select_option("A-")
        page.get_by_role("button",name="Add to history",exact=True).click()
        expect(preview).to_contain_text("FA25 | CS 150 | 3.00 | B+")
        expect(preview).to_contain_text("FA25 | CS 150L | 1.00 | A-")
        expect(page.locator("#nav-plan")).to_be_disabled()
        print("PASS  Search and add a course with a separately graded lab and review the revised history")
        page.click("#edit")
        page.select_option("#program","")
        page.fill("#year","")
        page.fill("#history",(root/"examples"/"fictional-audit.txt").read_text())
        page.click("#review-btn")
        expect(preview).to_contain_text("ZZ 2T0111>U")
        page.click("#confirm")
        expect(page.locator("#plan-view")).to_be_visible()
        expect(page.locator("#years > .year .termcard").first).to_contain_text("Fall 2027")
        expect(page.locator("#years")).to_contain_text("NEEDS: 6 COURSES")
        expect(page.locator("#years")).to_contain_text("Approved program exceptions")
        print("PASS  Confirm a full audit, open Fall 2027 course cards, and retain source requirements and exceptions")
        page.click("#nav-history")
        page.click("#edit")
        page.click("#example")
        expect(page.locator("#program")).to_have_value("stats")
        page.select_option("#program","Computer Science, B.S.")
        page.click("#review-btn")
        page.click("#confirm")
        expect(page.get_by_role("heading",name="Your major roadmap")).to_be_visible()
        expect(page.locator("#audit-content")).to_contain_text("Year 4")
        print("PASS  Select Computer Science and open its official term-by-term roadmap")
        browser.close()
finally:
    server.terminate()
    server.wait()
    server.stdout.close()
