"use strict";
const byId = id => document.getElementById(id);
const state = { session: "", revision: 0, catalog: new Map(), baseline: null, stage: "edit" };
const units = n => (n / 100).toLocaleString("en-US", { maximumFractionDigits: 2 });
function el(tag, text, cls) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (cls) node.className = cls;
  return node;
}
function list(items) {
  const ul = el("ul");
  for (const text of items) ul.append(el("li", text));
  return ul;
}
function message(text = "") {
  byId("error").hidden = !text;
  byId("error").textContent = text;
  if (text) byId("error").scrollIntoView({ block: "center" });
}
function action(id, fn) {
  byId(id).addEventListener("click", async event => {
    event.preventDefault(); message();
    const btn = event.currentTarget;
    if (btn.dataset.busy) return;
    btn.dataset.busy = "yes";
    try { await fn(); } catch (e) { message(e.message); }
    finally { delete btn.dataset.busy; }
  });
}
async function api(endpoint, method = "GET", params = {}, body) {
  const query = new URLSearchParams({ ...params, session: state.session });
  const res = await fetch("/api/" + endpoint + "?" + query, { method, body, cache: "no-store" });
  const text = await res.text();
  let data;
  try { data = JSON.parse(text); } catch { throw Error(text || "The local planner stopped responding."); }
  if (!res.ok) throw Error(data.error);
  return data;
}
function show(view, scroll = true) {
  byId("audit-results").hidden = view !== "audit-results";
  for (const name of ["history", "plan", "catalog"]) {
    byId(name + "-view").hidden = name !== view;
    const button = byId("nav-" + name);
    if (name === view || (view === "audit-results" && name === "plan")) button.setAttribute("aria-current", "page");
    else button.removeAttribute("aria-current");
  }
  if (scroll) window.scrollTo(0, 0);
}
function metrics(id, items) {
  const root = byId(id); root.replaceChildren();
  for (const [label, value] of items) {
    const cell = el("div", undefined, "metric");
    cell.append(el("small", label), el("b", value)); root.append(cell);
  }
}
function config() {
  const extras = [...byId("extra").selectedOptions].map(a => a.value);
  if (extras.length > 3) throw Error("Choose at most three upper-division elective preferences.");
  return {
    program: byId("program").value, year: byId("year").value, entry: byId("entry").value.trim(),
    first: byId("first").value.trim(), cap: byId("cap").value,
    choices: [byId("db").value, byId("ling").value, ...extras].filter(Boolean).join(","),
    assume: [...document.querySelectorAll(".check input:checked")].map(a => a.value).join(",")
  };
}
function stage(isReview) {
  state.stage = isReview ? "review" : "edit";
  byId("review-view").hidden = !isReview;
  byId("edit-view").hidden = isReview;
  show("history");
}
function resetPlan() {
  state.baseline = null; byId("nav-plan").disabled = true;
  for (const id of ["years", "outstanding", "audit", "comparison"]) byId(id).replaceChildren();
  byId("comparison").hidden = true;
}
async function edit(drop) {
  await api(drop ? "cancel" : "edit", "POST"); resetPlan(); stage(false);
  if (drop) {
    state.historyRows=[];drawRoadmap();
    byId("history-form").reset(); byId("plain-history").textContent = "";
    byId("row-details").replaceChildren(); byId("notices").replaceChildren();
  }
  byId("history").focus();
}
function drawReview(data) {
  state.firstTerm = data.first;
  state.auditPaste = data.isAudit;
  byId("confirm").textContent = data.isAudit && !data.supported ? "Confirm and view audit results" : data.isRoadmap ? "Confirm and view major roadmap" : "Confirm and generate plan";
  state.historyRows = data.rows; drawRoadmap();
  state.revision = data.revision; resetPlan();
  byId("review-sub").textContent = data.program + " · Catalog " + data.year + " · SDSU entry " + data.entry +
    " · First term to schedule " + data.first + " · " + units(data.cap) + "-unit cap";
  metrics("review-metrics", [["Imported rows", data.rows.length], ["Finished attempt units", units(data.finishedUnits)],
    ["Reported earned units¹", units(data.reportedUnits)], ["Modeled earned units", units(data.modeledUnits)], ["In progress", units(data.ipUnits)]]);
  if (data.isAudit) {
    byId("review-sub").textContent = data.program + " · Degree catalog " + data.year;
    metrics("review-metrics", [["Distinct course attempts",data.rows.length],["Reported passing units",units(data.reportedUnits)],["In-progress units",units(data.ipUnits)]]);
  }
  const lines = ["Term | Course | Units | Grade | Title or source | Status"];
  for (const r of data.rows) lines.push(r.values.length === 6 ? r.values.join(" | ") : r.raw);
  byId("plain-history").textContent = lines.join("\n");
  const notices = byId("notices"); notices.replaceChildren(el("p", "¹ Before repeat and equivalency checks.", "hint"));
  if (data.isAudit) notices.replaceChildren();
  for (const warning of data.warnings) notices.append(el("p", warning, "notice"));
  const rows = byId("row-details"); rows.replaceChildren();
  for (const r of data.rows) {
    const box = el("div", undefined, "row-note");
    box.append(el("strong", "Line " + r.line + " · " + (r.origin || "Unparsed") + " · " + r.state),
      el("pre", r.raw, "raw"));
    if (r.warnings.length) box.append(list(r.warnings));
    rows.append(box);
  }
  byId("interpretation").open = data.rows.some(r => !r.valid);
  byId("confirm").disabled = !data.canConfirm; stage(true);
}
function courseLink(id, text) {
  const b = el("button", text, "course-link"); b.type = "button";
  b.onclick = () => detail(id); return b;
}
function detail(id) {
  const c = state.catalog.get(id); if (!c) return;
  byId("detail-code").textContent = c.label + " · " + (c.unitsText || units(c.units)) + " units";
  byId("detail-title").textContent = c.title;
  const d = byId("detail-body"); d.replaceChildren();
  for (const [label, value] of [
    ["Credit requirements this course can fulfill", c.uses.join(" · ") || "Degree units only in the bundled rules"],
    ["Catalog prerequisites", c.prerequisite || (c.unitsText !== undefined ? "No prerequisite text supplied" : c.prior.join(" and ") || "None modeled")], ["Corequisites", c.co.join(" and ") || "None modeled"],
    ["Modeled grade", c.minimum === "PASS" ? "Passing grade" : c.minimum + " or higher"],
    ["Unlocks", c.unlocks.join(", ") || "No downstream courses in this dataset"],
    ["Offering evidence", c.evidence]]) {
    d.append(el("strong", label), el("p", value));
  }
  const a = el("a", "Course listing and source details"); a.href = c.url; a.target = "_blank"; a.rel = "noreferrer"; d.append(a);
  if (!byId("course-dialog").open) byId("course-dialog").showModal();
}
function drawRoadmap(destination, selectedMajor) {
  const major=state.database?.majors[selectedMajor || byId("road-major").value];
  if (!major) return;
  const root=destination instanceof HTMLElement ? destination : byId("road-terms"); root.replaceChildren();
  const source=el("a","SDSU catalog roadmap"); source.href=major.source_url;root.append(source);
  for (const [year,group] of Object.entries(major.years)) {
    const box=el("details"); box.append(el("summary",year));
    for (const [termName,term] of Object.entries(group.terms)) {
      box.append(el("h3",term.term_label || termName));
      for (const row of term.courses) {
        const id=(row.course_number||"").replace(/\s/g,"").toUpperCase();
        const line=el("p");
        if(row.preceding_text) line.append(row.preceding_text+" ");
        if (state.catalog.has(id)) line.append(courseLink(id,row.course_number)); else if(id) line.append(row.course_number);
        line.append(" "+(row.course_name||"")+" · "+(row.units||"unspecified")+" units");
        if(row.notes)line.append(" · "+row.notes);
        const matches=(state.historyRows||[]).filter(r=>r.valid && r.id===id && id);
        if(matches.length)line.append(" · History: "+matches.map(r=>r.state+" ("+r.grade+")").join(", "));
        box.append(line);
      }
      if(term.closing_note)box.append(el("p",term.closing_note));
    }
    root.append(box);
  }
}
function drawCatalog() {
  const q = byId("search").value.trim().toLowerCase();
  const root = byId("catalog-list");root.replaceChildren();
  for (const c of state.catalog.values()) {
    if (!(c.label + " " + c.id + " " + c.title).toLowerCase().includes(q)) continue;
    const row = el("div", undefined, "catalog-row");
    row.append(courseLink(c.id, c.label + " · " + c.title),
      el("span", (c.unitsText || units(c.units)) + " units" + (c.required ? " · Required for major" : ""), "caption"));
    root.append(row);
    if(root.childElementCount>=120){root.append(el("p","Refine your search to see more matches."));break;}
  }
  if (!root.childElementCount) root.append(el("p", "No matching courses."));
}
function drawCourse(i, term, editable) {
  const d = el("details", undefined, "course"), s = el("summary"), head = el("span", undefined, "course-heading");
  head.append(el("strong", i.label), el("span", units(i.units) + " units", "caption"));
  s.append(head, el("span", i.title, "course-title"));
  const meta = el("span", i.kind + " · " + i.offering, "course-meta");
  if (i.required) meta.append(el("span", " · Required for major", "tag"));
  s.append(meta);d.append(s);
  const b = el("div", undefined, "course-body"); b.append(el("p", i.proof), el("p", i.evidence));
  const data = state.catalog.get(i.id);
  if (data) {
    b.prepend(el("p", i.kind === "Finished attempt" ? "No earned credit" : "Possible credit use: " + (data.uses.join(" · ") || "Degree units"), "course-meta"));
    const text = "Unlocks: " + (data.unlocks.join(", ") || "no further modeled course");
    b.append(el("p", text), courseLink(i.id, "Course and prerequisite details"));
  }
  if (i.url) {const link = el("a", "Offering source");link.href=i.url;link.target="_blank";link.rel="noreferrer";const p=el("p");p.append(link);b.append(p);}
  d.append(b);
  if(!editable || i.required || !["Planned","Elective reservation"].includes(i.kind))return d;
  const wrap=el("div",undefined,"course-choice");
  wrap.append(d);
  const params={revision:state.revision,course:i.id,term};
  api("replacements","GET",params).then(ids=>{
    if(!wrap.isConnected)return;
    if(!ids.length){b.append(el("p","No eligible same-term replacement in the current data.","hint"));return;}
    const label=el("label","Course choice");
    if(data?.uses.length)wrap.append(el("small",data.uses.join(" · "),"slot-label"));
    const select=document.createElement("select");
    select.setAttribute("aria-label","Replace "+i.label+" in "+term);
    select.add(new Option(i.label+" · Current selection",""));
    for(const id of ids){
      const c=state.catalog.get(id);
      if(c)select.add(new Option(c.label+" · "+c.title,id));
    }
    select.onchange=async()=>{
      if(!select.value)return;
      select.disabled=true;
      try{
        const result=await api("replace","POST",{...params,replacement:select.value});
        state.revision=result.revision;state.baseline=result.plan;
        byId("comparison").hidden=true;
        configureDelay(result.plan);drawPlan(result.plan);
        byId("swap-feedback").textContent=i.label+" changed to "+state.catalog.get(select.value).label+". Semester plan updated.";
      }catch(e){message(e.message);select.value="";select.disabled=false;}
    };
    label.append(select);wrap.append(label);
  }).catch(e=>{if(wrap.isConnected)b.append(el("p",e.message,"hint"));});
  return wrap;
}
function drawAuditResults(p) {
  const root = byId("audit-content"); root.replaceChildren();
  byId("audit-sub").textContent = p.program + " · Catalog " + p.year + " · " + p.rows.length + " course attempts";
  const roadmap=p.isRoadmap ? p.program : (p.program.startsWith("Statistics") ? "Statistics, Emphasis in Data Science, B.S." : p.program);
  byId("audit-results").querySelector("h1").textContent=p.isAudit?"Your degree audit":"Your major roadmap";
  if(state.database.majors[roadmap]){
    const box=el("details");box.open=!p.isAudit;box.append(el("summary","Recommended terms · "+roadmap));
    const terms=el("div");drawRoadmap(terms,roadmap);box.append(terms);root.append(box);
  }
  if(!p.isAudit){show("audit-results");return;}
  const needs = [];
  for (const group of p.auditSections)
    for (const line of group.details) if (line.includes("NEEDS:")) needs.push(group.name + " · " + line);
  root.append(el("p","Unit requirements can overlap. The audit may already include in-progress courses in its totals. Manual additions update your reviewed roster; SDSU issues the requirement totals and exceptions."));
  if (needs.length) root.append(el("h2","Remaining requirements"),list(needs));
  const ip = p.rows.filter(r => r.state === "In progress");
  root.append(el("h2","In progress · " + units(p.ipUnits) + " units"),list(ip.map(r=>r.values.slice(0,5).join(" | "))));
  root.append(el("h2","Course assignments, totals and exceptions"));
  for (const group of p.auditSections) {
    const box = el("details");
    box.append(el("summary",group.name),list(group.details));
    if (group.name === "Approved program exceptions" || group.name === "TOTAL UNITS EARNED") box.open=true;
    root.append(box);
  }
  show("audit-results");
}
action("audit-edit",()=>edit(false));
action("audit-print",()=>window.print());
function drawPlan(p) {
  byId("plan-sub").textContent = "Statistics B.S., Data Science · 2026–27 · SDSU entry " + p.entry + " · Four-year target " + p.window;
  metrics("plan-metrics", [["Result", p.outcome], ["Earliest term found", p.finish || "Unresolved"], ["Degree units modeled", units(p.projectedUnits)],
    ["Earned at import", units(p.earnedUnits)], ["Semester cap", units(p.cap)]]);
  const root = byId("years"); root.replaceChildren();
  const history = el("details",undefined,"past-terms");
  history.append(el("summary","Earlier semesters and transfer credit"));
  if (p.externalHistory.length) {
    const sec = el("section", undefined, "year external-history");
    sec.append(el("h2", "Transfer coursework and AP awards"));
    const table = document.createElement("table");
    const header = table.createTHead().insertRow();
    for (const name of ["Term", "Course", "Origin", "Title or source", "Grade", "Posted units", "Possible credit use"]) {
      const th = el("th", name); th.scope = "col"; header.append(th);
    }
    const body = table.createTBody();
    for (const r of p.externalHistory) {
      const tr = body.insertRow();
      for (const value of [r.term, r.course, r.origin, r.source, r.grade, units(r.units),
          state.catalog.get(r.id)?.uses.filter(x => !x.includes("(SDSU coursework)")).join(" · ") ||
            (state.catalog.has(r.id) ? "Degree units" : "Equivalency review needed")])
        tr.insertCell().textContent = value;
    }
    sec.append(table); history.append(sec);
  }
  let prevYear = -1, grid;
  root.append(el("h2","Upcoming semesters"));
  let upcoming=false;
  for (const term of p.terms) {
    const starts = term.term === p.firstPlanningTerm;
    if (starts) upcoming=true;
    if (term.year !== prevYear || starts) {
      const sec = el("section", undefined, "year");grid = el("div", undefined, "years-grid");
      sec.append(el("h2", term.year > 4 ? "Beyond year four · Year " + term.year : "Year " + term.year), grid);
      (upcoming ? root : history).append(sec); prevYear = term.year;
    }
    const card = el("article", undefined, "termcard"), head = el("div", undefined, "termhead");
    head.append(el("h3", term.term), el("span", units(term.units) + " units"));card.append(head);
    for (const i of term.courses) card.append(drawCourse(i,term.code,p===state.baseline));
    if (!term.courses.length) card.append(el("p", "No enrollments scheduled.", "hint"));
    grid.append(card);
  }
  root.append(history);
  if(p.isAudit) {
    const details=el("details",undefined,"past-terms");
    details.append(el("summary","Source audit and approved exceptions"));
    for(const group of p.auditSections) details.append(el("h3",group.name),list(group.details));
    root.append(details);
  }
  const out = byId("outstanding");out.replaceChildren();
  out.append(el("p", p.checks.length ? "Schedule checks need attention." : "Semester validation passed.", "status-pill"));
  if (p.blockers.length || p.checks.length) out.append(list([...p.blockers, ...p.checks]));
  out.append(el("h3", "Conditions for the estimate"), list(p.conditions));
  const audit=byId("audit");audit.replaceChildren();
  for (const r of p.requirements) {
    const row=el("div",undefined,"rule-row");
    row.append(el("span",r.name),el("strong",r.earned?"Earned":r.projected?"Planned":"Outstanding",r.earned?"yes":"pending"));audit.append(row);
  }
  show("plan");
}
function configureDelay(plan) {
  const select = byId("delay-course"); select.replaceChildren();
  for (const t of plan.terms) for (const c of t.courses) if (c.kind === "Planned") {
    const op=el("option",c.label+" · "+t.term);op.value=c.id;select.append(op);
  }
  byId("delay-btn").disabled=!select.length;
}
async function init() {
  const session = await api("session","POST");state.session = session.session;
  const catalog=await api("catalog");state.catalog = new Map(catalog.map(c=>[c.id,c]));
  const res=await fetch("/database.json");
  if (!res.ok) throw Error("Course database unavailable.");
  state.database=await res.json();
  for (const row of state.database.courses) {
    const id=row.label.toUpperCase().replace(/\s/g,"");
    const item=state.catalog.get(id) || {id, prior:[],co:[],uses:[],labs:[],unlocks:[],minimum:"See catalog",evidence:"Typical terms: "+(row.terms||"Unknown"),url:state.database.source_url};
    Object.assign(item,row);
    if (item.units===undefined) item.units=/^\d+(\.\d+)?$/.test(row.unitsText)?Math.round(Number(row.unitsText)*100):null;
    state.catalog.set(id,item);
  }
  const select=byId("road-major");
  for (const major of Object.keys(state.database.majors)) select.add(new Option(major,major));
  const programs=byId("program");
  programs.querySelector('option[value="cs"]')?.remove();
  for (const major of Object.keys(state.database.majors))
    if(major !== "Statistics, Emphasis in Data Science, B.S.") programs.add(new Option(major,major));
  select.value="Statistics, Emphasis in Data Science, B.S.";
  select.onchange=drawRoadmap;drawRoadmap();drawCatalog();
}
byId("history-form").addEventListener("submit",async event=>{
  event.preventDefault();message();
  const b=byId("review-btn");b.disabled=true;
  try { drawReview(await api("review","POST",config(),byId("history").value)); }
  catch(e){message(e.message);} finally{b.disabled=false;}
});
action("example",async()=>{
  const res=await fetch("/sample-history.md"); if(!res.ok)throw Error("Fictional example unavailable.");
  byId("history").value=await res.text();byId("program").value="stats";byId("year").value="2026";
  byId("entry").value="";byId("first").value="";byId("cap").value="15";
});
action("confirm",async()=>{
  const p=await api("confirm","POST",{revision:state.revision});state.baseline=p;
  byId("nav-plan").disabled=false;
  if (!p.terms) drawAuditResults(p); else {configureDelay(p);drawPlan(p);}
});
action("cancel",()=>edit(true));action("edit",()=>edit(false));
action("nav-history",()=>show("history"));action("brand",()=>show("history"));action("nav-catalog",()=>show("catalog"));
action("nav-plan",()=>show(!state.baseline?.terms ? "audit-results" : "plan"));action("close-dialog",()=>byId("course-dialog").close());
action("print",()=>window.print());byId("search").addEventListener("input",drawCatalog);
action("delay-btn",async()=>{
  const delta=await api("delay","POST",{revision:state.revision,course:byId("delay-course").value,to:byId("delay-to").value});
  drawPlan(delta.scenario);const box=byId("comparison");box.hidden=false;box.replaceChildren();
  box.append(el("h3","Delay comparison"),el("p","Original completion: "+(delta.baseline||"unresolved")+
    ". Revised completion: "+(delta.scenario.finish||"unresolved")+"."),list(delta.changes.length?delta.changes:["No planned course changed term."]));
  const restore=el("button","Show original plan");restore.onclick=()=>{box.hidden=true;drawPlan(state.baseline);};box.append(restore);
});
const grades = ["", "IP", "A+", "A", "A-", "B+", "B", "B-", "C+", "C", "C-", "D+", "D", "D-", "F", "CR", "P", "NC", "W", "I"];
function gradeOptions(select) {
  for (const grade of grades) select.add(new Option(grade || "Select grade", grade));
}
gradeOptions(byId("add-grade"));
function pickerLabs() {
  const root = byId("add-labs"); root.replaceChildren();
  const course = state.catalog.get(byId("add-choice").value);
  byId("add-units").value = course?.units == null ? "" : course.units/100;
  for (const id of course?.labs || []) {
    const lab = state.catalog.get(id);
    const label = el("label", "Include " + lab.label + " · " + lab.title + " (" + units(lab.units) + " units)");
    const check = document.createElement("input"); check.type = "checkbox"; check.value = id;
    const grade = document.createElement("select"); gradeOptions(grade); grade.disabled = true;
    grade.setAttribute("aria-label", lab.label + " grade");
    check.onchange = () => {grade.disabled = !check.checked; grade.required = check.checked;};
    label.prepend(check); root.append(label, grade);
  }
}
function pickerSearch() {
  const query = byId("add-search").value.trim().toLowerCase();
  const select = byId("add-choice"); select.replaceChildren();
  for (const c of state.catalog.values())
    if ((c.label + " " + c.id + " " + c.title).toLowerCase().includes(query))
      select.add(new Option(c.label + " · " + c.title, c.id));
  if (select.length) select.selectedIndex = 0;
  pickerLabs();
}
for (const id of ["add-input","add-review","add-plan"]) action(id, async () => {
  byId("add-form").reset(); byId("add-error").textContent = "";
  const first = id === "add-input" ? (await api("review","POST",config(),byId("history").value)).first : state.firstTerm;
  byId("add-term").value = first || "";
  pickerOrigin(); pickerSearch(); byId("add-dialog").showModal(); byId("add-search").focus();
});
function pickerOrigin() {
  const external = byId("add-origin").value !== "SDSU";
  byId("add-source-label").hidden = !external;
  byId("add-source").required = external;
}
byId("add-origin").onchange = pickerOrigin;
byId("add-search").oninput = pickerSearch;
byId("add-choice").onchange = pickerLabs;
byId("add-cancel").onclick = () => byId("add-dialog").close();
byId("add-form").onsubmit = async event => {
  event.preventDefault();
  const button = event.submitter;
  if (button.disabled) return;
  button.disabled = true;
  try {
    const term = byId("add-term").value.toUpperCase();
    const rows = [];
    function append(id, grade) {
      const c = state.catalog.get(id);
      const origin = byId("add-origin").value;
      const source = origin === "SDSU" ? c.title : byId("add-source").value.trim().replace(/\s+/g," ");
      if (!source) throw Error("Enter the institution and course, or AP exam.");
      rows.push([term,c.label,(id===byId("add-choice").value ? Number(byId("add-units").value) : c.units/100).toFixed(2),grade,origin + ": " + source].join("\t"));
    }
    append(byId("add-choice").value,byId("add-grade").value);
    for (const check of byId("add-labs").querySelectorAll("input:checked"))
      append(check.value,check.parentElement.nextElementSibling.value);
    const history = byId("history");
    const marker = /ACADEMIC COURSEWORK|Audit Result Details/i.test(history.value) && !history.value.includes("--- ADDED COURSES ---") ? "--- ADDED COURSES ---" : "";
    const updated = [history.value.trimEnd(),marker,...rows].filter(Boolean).join("\n");
    const reviewed = await api("review","POST",config(),updated);
    history.value = updated; byId("add-dialog").close(); drawReview(reviewed);
  } catch (e) { byId("add-error").textContent = e.message; }
  finally { button.disabled = false; }
};
init().catch(e=>message(e.message));
