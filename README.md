# Aztec Path | SDSU Course Planner

Aztec Path turns a pasted five-column tab-separated or Markdown course history into a student-reviewed, conditional semester plan. C++17 handles parsing, academic credit, degree requirements, scheduling and validation. The default interface runs on the local computer in a browser. A terminal interface supports the same Markdown review workflow.

## Launch the packaged app with Docker

Start Docker Desktop in Linux containers mode on Windows, or start Docker Engine on Linux. Extract the entire ZIP. The included image is for Linux/amd64 (Intel and AMD 64-bit PCs). After Docker is installed, the image runs offline.

**Windows:** Double-click **Start Planner.cmd** in this folder. Keep the window open while working. It prints the browser address when the planner is ready. Press Ctrl+C to stop the app.

**PowerShell, macOS or Linux terminal:** In this folder, run:

~~~sh
docker load -i aztec-path-amd64.tar
docker run --rm --platform linux/amd64 -p 127.0.0.1:8765:8765 aztec-path:local
~~~

Open **http://127.0.0.1:8765/**. Use that exact address for history review and planning. If port 8765 is busy, stop the program using it and retry. To stop the planner, press Ctrl+C in the terminal. A new run starts with an empty session.

**Rebuild after editing the source:** Run the following from the same folder. Docker downloads the compiler image on the first build. The build selects your machine's architecture, including native ARM64 on Apple Silicon.

~~~sh
docker build -t aztec-path:rebuilt .
docker run --rm -p 127.0.0.1:8765:8765 aztec-path:rebuilt
~~~

To give someone a copy of your rebuilt image, run `docker save -o aztec-path-rebuilt.tar aztec-path:rebuilt`. They can load it with `docker load -i aztec-path-rebuilt.tar` and use the same run command on a compatible architecture.

## Build and run offline

The application requires a C++17 toolchain with standard filesystem support, a system socket library and a modern browser for the graphical interface. GCC 9 or newer, current Clang or Visual Studio 2022 are suitable. There are no third-party C++ libraries, JavaScript packages, CDNs, online services or runtime downloads. The course files and UI must stay beside the project. Run commands from this directory.

On Linux or macOS, install a C++ toolchain first, then use:

~~~sh
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic src/main.cpp -o course_planner
./course_planner
~~~

For CMake, install CMake 3.16 or newer, a compiler and build tool. Testing uses Python 3.8 or newer, standard library only. For an application-only configuration append -DBUILD_TESTING=OFF to the configure command.

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
~~~

From the project root, run the executable produced by your generator:

| Environment | Command |
| --- | --- |
| Unix, single-configuration CMake | ./build/course_planner |
| Windows, Visual Studio CMake / PowerShell | .\build\Release\course_planner.exe |
| Windows, MinGW / PowerShell | g++ -std=c++17 -O2 src/main.cpp -o course_planner.exe -lws2_32, then .\course_planner.exe |

The server binds to 127.0.0.1 and prints its URL. If your browser does not open, use the printed address. Press Ctrl+C in the terminal to stop it. Use --server-only to suppress automatic browser launch. Use --cli for a paste-and-confirm terminal session. Windows and macOS builds have configuration support; the checked build and tests ran on Linux.

## Try the recorded case

1. Click **Load fictional example**. It supplies nine synthetic rows and selects Statistics, catalog 2026. Leave the cap at 15.
2. Click **Review course history**. Inspect the twenty modeled earned units and four IP units. Expand **Original lines and credit interpretation** to see the failure and repeat. SDSU entry is FA26 and the first open semester is FA27, after the SP27 enrollment.
3. Choose **Edit history** to change any row or setting. Submit the new version for review. Choose **Confirm and generate plan** to create a plan. **Cancel** clears the current review.
4. Open a semester course for its prerequisite evidence, offering evidence, and downstream courses. Compare a delay for STAT551A, entering SP29. Both estimates finish in Fall 2030 for this example, with different course placements. Use **Show original plan** to restore the baseline, or **Print plan** for a paper/PDF copy.
5. Selecting Computer Science, B.S. opens its term-by-term roadmap. Other catalog years require separate rules.

The default browser and terminal interfaces keep histories in memory and issue no history logs. Each browser tab has a separate session. A new paste, edit or cancellation invalidates the prior confirmation. Session IDs expire after two hours of inactivity when new sessions are created. Use print only when you intend to make a local copy of a plan.

Use **＋ Add course or lab** from the history, review or plan screen to search the bundled catalog and append an SDSU course. Each selected lab has its own grade. The revised history requires confirmation. Course details and semester cards identify possible uses within the modeled degree. The scheduler tries lower term budgets and keeps lighter distributions that preserve the completion term and validation results.

## Full degree audits

In the SDSU degree evaluation, expand all sections, copy the page, and paste it in Course history. Review the imported attempts, then confirm to see SDSU’s reported needs, course applications, totals, in-progress work, and exception text. Course listings under requirements supply context. The Academic Coursework and final in-progress lists supply attempts. An audit reports its own catalog years and overlapping unit requirements. For the supported Statistics major, confirmation opens a conditional semester plan. Expand the source audit below the upcoming semester cards for the original findings. The table-based planner remains available for independent scheduling scenarios. Unsupported formats or grades require review.

## Choosing another course

Select **Course choice** beneath an eligible recommendation to replace it in the same semester. Options use modeled credit equivalencies and offering evidence. The server checks the revised schedule. Open course details for the offering evidence or a message when no eligible option is available. Rebuild the catalog indexes with `python3 tools/import_database.py` followed by `python3 tools/build_swaps.py`.

## Input

~~~text
| Course Term | Course | Units | Grade | Title or source |
|-------------|---------|-------|-------|-------------------------|
| FA26        | CS 150L | 1.00  | B+    | Fictional computing lab |
| SP27        | MATH 151| 4.00  | IP    | Calculus II             |
~~~

You can start directly with your first course. A header-only table is a valid empty history. Optional “Program:” and “Catalog year:” lines may precede the header. Explicit form selections take precedence. A Course List caption, repeated headers, Markdown alignment rows, bold labels, escaped pipes and spacing are accepted. Paste Term, Course, Units, Grade and Title or source. The optional sixth Status field is preserved in the original input, but the grade controls classification. IP reserves units in the entered term. A failing grade is a finished attempt with no earned credit. Optional [Line N] prefixes are accepted. A malformed data row stays in the review and blocks confirmation until corrected.

Term codes are WI, SP, SU or FA followed by a two-digit or four-digit year. The eight-semester window uses fall and spring. Existing summer or winter records retain their own dates. The course field carries the posted SDSU equivalent or the original unmatched code. Name the origin explicitly with “SDSU:”, “Transfer:” or “AP:”. A colon such as “Fictional College : COMP 11” proposes transfer origin. A plain course title proposes SDSU. Both inferences appear in the row interpretation. A [CCC] label or “community college” in a transfer title applies the community-college limit. Other institution types and general transfer credit need review.

Completed transfer coursework and AP awards appear in a separate section with their original terms and posted units. Raw values remain visible. Failed and zero-unit attempts earn zero. A passing grade may earn units without clearing a higher prerequisite grade. Repeats and cross-listed aliases count once. The engine recognizes the listed Calculus AB/BC posted equivalencies, including a full-unit, course-specific award shown without a score, in data/2026/exam_equivalents.tsv. It does not guess an exam score or translate an arbitrary source-course number into an SDSU equivalent. Two posted U.S. History AP rows remain distinct. California government still needs qualifying coursework or an official certification/exam review.

## Academic data and limits

The catalog-year field 2026 selects the 2026–27 Statistics B.S. with Emphasis in Data Science. The snapshot includes 55 named courses, the 35-unit preparation set, eight upper-division core statistics courses, database and language options, and a modeled pair of adviser-approved upper-division electives. GE uses one set of eligible courses and selected alternatives covering the 34 lower-division and nine upper-division units. AI, GWAR and degree/residence floors have separate checks. A course may cover more than one permitted group while adding its degree units once. Courses outside this subset can remain unmatched even when an adviser could apply them.

The 120-unit minimum, 40 upper-division units and SDSU residence floors of 30 overall, 24 upper division, and 12 upper-division major units are evaluated. Known community-college credit is limited to 70 numerical degree units and does not earn upper-division units. Unknown origin, broader credit exclusions, CSU GE/Cal-GETC certification, program admission, GPA, major-plan approvals, unit exceptions and all campus-specific residence details require the official degree evaluation. The model cannot certify graduation.

| Offering label | Meaning |
| --- | --- |
| Confirmed | A published SDSU source identifies the specific course and term in offerings.tsv. The snapshot includes STAT 250 in Summer and Fall 2025. |
| Projected | A course listing reports a typical season, or a mirror of a published class search shows a corresponding season. An empty season is no proof of exclusivity. |
| Unknown | No supporting seasonal evidence is bundled. The scheduler defers a new named course. A student-entered IP remains in its original term. Open elective reservations still need specific offerings. |

The supplied 2026–27 catalog CSV and nested major-roadmap JSON are bundled in data/imports. Run `python3 tools/import_database.py` to rebuild the local indexes. Roadmap mode supports every supplied major and compares named courses to reviewed history. Only Statistics/Data Science has personalized constraint-based rescheduling. The supplied roadmap specifies a choice between STAT 580 and 585 and three upper-division elective slots. Catalog text preserves complex conditions; automated checks cover the structured Statistics rules. Blank term cells carry no offering evidence. Previously documented secondary projections remain labeled in the Statistics overlay where the CSV gives no season.

## Algorithms and source map

| Role | Implementation | Cost and reason |
| --- | --- | --- |
| Ordered courses and original rows | Semester::items in src/schedule.hpp and History::rows in src/history.hpp | A vector appends in amortized O(1) and iterates in display order in O(n). Middle insertions cost O(n). |
| Eligible and deferred work | schedule and bundleFor in src/schedule.hpp | FIFO push/pop are O(1). Rechecking deferred work supports same-term corequisite bundles. Priority changes can require another pass. |
| Lookup indices | Catalog::courses, aliases, Ledger in src/degree.hpp | Normalized hash lookup is average O(1), worst O(n). A course keeps its separate attempt list. |
| Degree requirement tree | Catalog::need, satisfied; Selector::choose | All, any and choose-N nodes evaluate distinct children. A single full tree walk visits O(R) nodes plus leaf lookups. Option ranking can revisit subtrees. |
| Directed prerequisite graph | Catalog::descendants and checkCycles in src/degree.hpp | Breadth-first search costs O(V+E) per start. Cached reachability counts can cost O(V(V+E)) to build. Iterative reachability admits grounded alternatives and joint corequisites. |
| Term ranking and validation | orderedBefore, schedule and validate in src/schedule.hpp | Stable sorting generally uses O(K log K) comparisons per pass for K candidates with auxiliary storage. Eligibility also depends on bundle size and evidence scans. The validator independently replays every proposed term. |

Each regular semester considers due courses, scarce seasonal evidence, downstream reach, sequencing hints and canonical ID. Credit earned in a later semester cannot satisfy an earlier prerequisite. Fixed IP units reserve capacity and assume a qualifying future pass. The search extends up to eight additional regular semesters. The earliest completion found is a heuristic result. A partial plan names the blocked course and any unmet degree-unit totals. Untitled flexible elective reservations are capacity estimates and need real selections.

The original three-column CSV demonstration remains under --sample-cli. Explicit legacy positional CLI fixtures also work. Its six example courses are a data-structures regression fixture and carry their own illustrative label.

## Reproduce the evidence

~~~sh
python3 -m unittest discover -s tests -p 'test_*.py' -v
python3 examples/capture.py build/course_planner
~~~

Without PLANNER_BINARY the test modules compile a temporary executable with g++. To use your existing executable, set PLANNER_BINARY to its absolute path. The CMake test target does this automatically. For Windows use Python's py launcher and the actual executable path. CTest also runs with the Visual Studio multi-configuration build.

The optional browser acceptance script uses Playwright and Chromium. Install these once, then it runs offline:

~~~sh
python3 -m pip install playwright
python3 -m playwright install chromium
python3 tests/browser_workflow.py build/course_planner
~~~

You can select an already installed Chromium with the CHROMIUM_BINARY environment variable. The runtime application and ordinary 25-test suite do not depend on Playwright.

The examples directory includes the fictional Markdown input, a printed plan, a captured baseline/delay session, and actual test outputs.
