# SDSU course planner decisions
Updated December 15, 2026. This working record is for report preparation and private oversight.

| Decision | Reason and implementation consequence |
|---|---|
| Keep the project private. | The requester reserved publication for oversight and later excluded the report, slides and recording. Deliver source, runnable Docker package and this decision record. |
| Keep planning and validation in offline C++17. | A browser talks to a local server. Docker supplies a prebuilt Linux/amd64 executable. The native build also works from source. |
| Replace PDF import with pasted history, then support full audits. | Accept Markdown, tab-separated input, optional headers and optional line labels. Full audits have a different structure: read attempts from the coursework and final IP rosters and use repeated requirement listings as evidence of course application. |
| Let the grade determine enrollment state. | IP reserves units in its entered term. Preserve failures, repeats, zero-unit attempts, AP awards, suffixes, original rows and grade signs. Review and confirm each revision before producing results. |
| Give the student's evaluation priority for individual decisions. | Full-audit results show reported needs, totals, catalog years, options and approved exceptions. A substitution applies to that evaluation. Overlapping totals are displayed independently. |
| Separate outside work from SDSU semester loads. | Transfer and AP rows keep their original terms and posted units in a dedicated section. Qualifying posted calculus awards stop the planner from scheduling redundant precalculus and calculus courses. |
| Treat the semester cap as a ceiling. | Try lower term budgets while preserving dependencies, fixed IP loads, validation results and the completion horizon. Show a baseline and a one-course delay comparison in the Statistics scheduler. |
| Make corrections available within the workflow. | A labeled plus button searches courses and linked labs. Enter separate grades for lecture and lab and confirm the amended history. Show possible credit uses and unresolved mappings. |
| Use the supplied catalog and roadmaps as the planning database. | The CSV supplies 5,113 course records. The JSON supplies 184 major roadmaps with 1,497 term entries, named courses, requirement placeholders, alternatives, cross-listings and source links. Preserve raw inputs and regenerate the indexes locally. |
| Supersede the provisional Statistics elective and capstone interpretation. | The supplied Data Science roadmap shows three upper-division elective slots and STAT 580 **or** STAT 585. The earlier two-elective, both-capstones interpretation is superseded. |
| Distinguish a recommended semester from an actual section. | 3,360 CSV records have blank terms. Show the catalog prerequisite text and distinguish typical seasons, separately sourced projections and confirmed sections. |
| Keep verification reproducible. | Package fictional histories, an audit example, API and browser tests, and captured sample output. Keep student names and personal evaluations out of distributed fixtures and evidence. |

## December 15 update — first semester

Start new courses in the next fall or spring after the latest valid history row, including future IP enrollments. Keep the SDSU entry term as the start of the four-year window. Empty histories use the entry term. A browser override allows a student to fill an existing IP semester intentionally. The course picker proposes the same term and allows corrections for historical courses.

## December 15 update — audit planning workflow

Confirmation of a supported Statistics audit opens the calculated semester plan. Upcoming term cards appear first. Earlier enrollments, transfer credit and the source evaluation are disclosed below. Recognized audit-applied courses and supported exceptions are scoped to that student’s plan. Other majors retain roadmap guidance.

## December 15 update — eligible course choices and typography

Offer same-term alternatives from matching modeled requirement slots, preserving units, earned credit, prerequisites and the semester cap. Course choices update the confirmed plan. Required individual courses and entered history remain fixed. Manrope is bundled locally. Upcoming semesters use left-aligned headings, spacing and horizontal rules.

## Scope for the report

The multi-major view follows the supplied roadmap and marks matching history. The Statistics/Data Science table workflow additionally calculates a personalized schedule. Full-audit mode presents SDSU's recorded findings and exceptions. Free-text prerequisites involving standing, consent, placement and substitutions need interpretation. The application does not certify graduation or guarantee enrollment.

## Maintaining this record

When a decision changes, append its date, the reason, the superseded behavior and a relevant test or example. Keep program-wide rules separate from student-specific exceptions.
