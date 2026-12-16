#pragma once
#include "schedule.hpp"
#include <chrono>
#include <random>
namespace degree {
inline std::string flag(bool yes) { return yes ? "true" : "false"; }
inline std::string intOrNull(int value) {
  return value < 0 ? "null" : std::to_string(value);
}
struct Reply {
  int code;
  std::string content;
};
inline Reply error(int code, const std::string &s) {
  return {code, "{\"error\":" + quote(s) + "}"};
}
inline std::string nameProgram(const std::string &code) {
  return code == "stats" ? "Statistics B.S. with Emphasis in Data Science"
         : code == "cs"  ? "Computer Science B.S."
                         : code;
}
inline Options options(const Settings &f, const History &h) {
  Options o;
  o.program = get(f, "program");
  o.year = get(f, "year");
  if (o.program.empty() || (h.audit && !h.program.empty()))
    o.program = h.program;
  if (o.year.empty() || (h.audit && !h.year.empty()))
    o.year = h.year;
  o.cap = unitsOf(get(f, "cap", "15"));
  if (o.cap < 100 || o.cap > 3000)
    throw std::runtime_error("Set a per-term cap from 1 through 30 units.");
  o.entry = termOf(get(f, "entry"));
  int earliest = -1, latest = -1, latestFinishedSDSU = -1;
  for (const auto &r : h.rows)
    if (r.valid) {
      latest = std::max(latest, r.term);
      if (r.kind != "SDSU") continue;
      if (earliest < 0 || r.term < earliest)
        earliest = r.term;
      if (!r.ip)
        latestFinishedSDSU = std::max(latestFinishedSDSU, r.term);
    }
  if (get(f, "entry").empty()) {
    if (earliest >= 0)
      o.entry = regular(earliest) ? earliest : nextTerm(earliest);
    else {
      o.entry = termOf("FA" + o.year);
      if (o.entry < 0)
        o.entry = termOf("FA26");
    }
  }
  if (!regular(o.entry))
    throw std::runtime_error(
        "SDSU entry must be a fall or spring term such as FA26.");
  o.first = get(f, "first").empty()
                ? std::max(o.entry, latest < 0 ? o.entry : nextTerm(latest))
                : termOf(get(f, "first"));
  if (!regular(o.first) || o.first < o.entry)
    throw std::runtime_error(
        "First term to schedule must be a regular semester at or after entry.");
  if (latestFinishedSDSU >= o.first)
    throw std::runtime_error(
        "First term to schedule must follow the last finished SDSU term.");
  for (auto s : split(get(f, "assume"), ','))
    o.assumptions.insert("@" + s);
  for (auto s : split(get(f, "choices"), ','))
    o.choices.insert(key(s));
  return o;
}
inline std::string previewJson(const Catalog &c, const History &h,
                               const Options &o, const Settings &f,
                               int revision) {
  int completed = 0, ip = 0, postedUnits = 0, valid = 0;
  Strings notices = h.notices;
  auto bank = posted(c, h, false);
  auto supported =
      o.program == c.policy.at("program") && o.year == c.policy.at("catalog");
  std::ostringstream out;
  out << "{\"isAudit\":" << flag(h.audit) << ",\"isRoadmap\":" << flag(o.year=="2026" && c.roadmaps.count(o.program)) << ",\"auditSections\":" << auditJson(h) << ",\"revision\":" << revision << ",\"rows\":[";
  for (size_t i = 0; i < h.rows.size(); ++i) {
    const auto &r = h.rows[i];
    auto id = c.canonical(r.course);
    bool matched = c.courses.count(id);
    auto warn = r.warnings;
    if (r.valid) {
      ++valid;
      if (r.ip)
        ip += r.units;
      else {
        completed += r.units;
        if (earned(r.grade))
          postedUnits += r.units;
      }
      if (!matched)
        warn.push_back(
            "Course mapping unresolved. Excluded from modeled degree credit.");
      else if (r.units > 0 && r.units != c.courses.at(id).units)
        warn.push_back(
            "Entered and catalog units differ. Review credit allocation.");
      if (r.kind == "AP") {
        warn.push_back("Uses the posted SDSU equivalent and award units. "
                       "Verify the exam award total.");
        if (id == "HIST109" || id == "HIST110" || id == "POLS102")
          warn.push_back("AP credit does not satisfy California government.");
      }
      if (matched && !r.ip && r.units > 0 && earned(r.grade) &&
          !gradeMeets(r.grade, c.courses.at(id).minimum) &&
          !c.examEquivalent(r, id))
        warn.push_back(
            "Earned units; this grade does not clear the modeled requirement.");
    }
    if (h.audit) warn = r.warnings;
    if (i)
      out << ',';
    out << "{\"line\":" << r.line << ",\"raw\":" << quote(r.raw)
        << ",\"originalFields\":" << array(r.original)
        << ",\"values\":" << array(r.values) << ",\"id\":" << quote(id)
        << ",\"grade\":" << quote(r.grade)
        << ",\"units\":" << intOrNull(r.units)
        << ",\"origin\":" << quote(r.kind) << ",\"valid\":" << flag(r.valid)
        << ",\"matched\":" << flag(matched) << ",\"state\":"
        << quote(!r.valid ? "Needs correction"
                 : r.ip   ? "In progress"
                 : (r.units > 0 && earned(r.grade))
                     ? "Finished, credit reported"
                     : "Finished, no credit")
        << ",\"warnings\":" << array(warn) << "}";
  }
  if (o.program.empty() || o.year.empty())
    notices.push_back("Select a program and catalog year to enable planning.");
  else if (!supported && !(o.year=="2026" && c.roadmaps.count(o.program)))
    notices.push_back("Degree rules unavailable for " + nameProgram(o.program) +
                      ", catalog " + o.year +
                      ". Import and review are available.");
  if (get(f, "entry").empty())
    notices.push_back(
        "Proposed SDSU entry " + termName(o.entry) +
        ". Confirm or correct this term before generating the plan.");
  if (get(f, "first").empty())
    notices.push_back(
        "Automatically selected first term for new courses: " + termName(o.first) + ".");
  if (h.audit) notices = h.notices;
  if (valid != static_cast<int>(h.rows.size())) {
    Strings invalidLines;
    for (const auto &row : h.rows)
      if (!row.valid)
        invalidLines.push_back(std::to_string(row.line));
    notices.push_back("Correct the input on line(s) " + join(invalidLines, ", ") + " before confirming.");
  }
  const bool ok =
      (supported || h.audit || (o.year=="2026" && c.roadmaps.count(o.program))) && h.hasTable() && valid == static_cast<int>(h.rows.size());
  out << "],\"warnings\":" << array(notices)
      << ",\"program\":" << quote(nameProgram(o.program))
      << ",\"year\":" << quote(o.year)
      << ",\"entry\":" << quote(termCode(o.entry))
      << ",\"first\":" << quote(termCode(o.first)) << ",\"cap\":" << o.cap
      << ",\"finishedUnits\":" << completed
      << ",\"reportedUnits\":" << postedUnits
      << ",\"modeledUnits\":" << credits(c, bank, 99999).units
      << ",\"ipUnits\":" << ip << ",\"supported\":" << flag(supported)
      << ",\"canConfirm\":" << flag(ok) << "}";
  return out.str();
}
inline std::string catalogJson(const Catalog &c) {
  std::ostringstream out;
  out << "[";
  bool first = true;
  for (const auto &id : c.order) {
    const auto &x = c.courses.at(id);
    if (!first)
      out << ",";
    first = false;
    Strings prereq, co, unlock;
    for (const auto &g : x.prior) {
      Strings alternatives;
      for (const auto &a : g)
        alternatives.push_back(readableAtom(c, a));
      prereq.push_back(join(alternatives, " or "));
    }
    for (const auto &g : x.concurrent) {
      Strings alternatives;
      for (const auto &a : g)
        alternatives.push_back(readableAtom(c, a));
      co.push_back(join(alternatives, " or "));
    }
    std::set<std::string> uses, labs;
    for (const auto &entry : c.nodes) {
      const auto &parent = entry.second;
      for (const auto &child : parent.children) {
        const auto &leaf = c.nodes.at(child);
        if ((leaf.target == id || (c.swapGroups.count(child) && c.swapGroups.at(child).count(id))) && (leaf.mode == "LOCAL" || leaf.mode == "COURSE"))
          uses.insert((leaf.label == leaf.target ? parent.label : leaf.label) + (leaf.mode == "LOCAL" ? " (SDSU coursework)" : ""));
      }
    }
    for (const auto &other : c.order) {
      const auto &lab = c.courses.at(other);
      if (upper(lab.title).find("LABORATORY") == std::string::npos) continue;
      for (const auto &group : lab.concurrent)
        for (const auto &atom : group)
          if (baseId(atom) == id) labs.insert(other);
    }
    auto next = c.downstream.find(id);
    if (next != c.downstream.end())
      for (const auto &a : next->second)
        unlock.push_back(c.label(a));
    out << "{\"id\":" << quote(id) << ",\"label\":" << quote(x.label)
        << ",\"title\":" << quote(x.title) << ",\"units\":" << x.units
        << ",\"uses\":" << array(Strings(uses.begin(),uses.end()))
        << ",\"labs\":" << array(Strings(labs.begin(),labs.end()))
        << ",\"minimum\":" << quote(x.minimum) << ",\"prior\":" << array(prereq)
        << ",\"co\":" << array(co) << ",\"unlocks\":" << array(unlock)
        << ",\"required\":" << flag(c.required.count(id))
        << ",\"seasons\":" << quote(x.seasons)
        << ",\"evidence\":" << quote(x.evidence) << ",\"url\":" << quote(x.url)
        << "}";
  }
  out << "]";
  return out.str();
}
inline std::string planJson(const Catalog &c, const History &h,
                            const Options &o, const Result &p) {
  auto historic = posted(c, h, false);
  auto tt = credits(c, p.ledger, 99999);
  Strings cond = {
      "Planned courses and IP enrollments assume a passing grade that meets "
      "each rule. Projected offerings depend on future sections.",
      "Confirm the program master plan, upper-division electives, admission to "
      "the major, and the three minimum 2.00 GPAs with SDSU.",
      "GE uses a modeled course path. Check substitutions, articulated credit, "
      "credit ceilings, campus residence, and the official degree evaluation.",
      "Named course sequence hints follow the supplied 2026–27 roadmap. "
      "A roadmap term is advisory."};
  for (const auto &r : h.rows)
    if (r.valid && !c.courses.count(c.canonical(r.course))) {
      cond.push_back("Unmatched row " + std::to_string(r.line) + " (" +
                     r.values[1] + ") needs an equivalency decision.");
    }
  for (const auto &r : h.rows)
    if ((c.canonical(r.course)=="MATH150" || c.canonical(r.course)=="MATH151") && c.examEquivalent(r, c.canonical(r.course))) {
      cond.push_back("Calculus planning uses the AP course equivalents and units posted in your history. Confirm the awards on your SDSU degree evaluation.");
      break;
    }
  if(h.audit) cond.push_back("Reviewed audit course assignments inform this estimate. Verify substitutions, enrollment permissions and unresolved requirements with your adviser.");
  bool flex = false;
  for (const auto &sem : p.terms)
    for (const auto &i : sem.items)
      if (i.kind == "Elective reservation")
        flex = true;
  if (flex)
    cond.push_back("Choose approved courses for open elective reservations and "
                   "verify their sections, prerequisites and exact units.");
  std::ostringstream out;
  out << "{\"isAudit\":" << flag(h.audit) << ",\"auditSections\":" << auditJson(h) << ",\"firstPlanningTerm\":" << quote(termName(o.first)) << ",\"entry\":" << quote(termName(o.entry))
      << ",\"window\":" << quote(termName(p.window))
      << ",\"finish\":" << quote(termName(p.finish)) << ",\"outcome\":"
      << quote(p.finish < 0           ? "Partial plan"
               : p.finish <= p.window ? "Conditional, within four years"
                                      : "Conditional, beyond four years")
      << ",\"cap\":" << o.cap << ",\"projectedUnits\":" << tt.units
      << ",\"upperUnits\":" << tt.upper << ",\"residence\":" << tt.res
      << ",\"earnedUnits\":" << credits(c, historic, 99999).units
      << ",\"checks\":" << array(p.checks) << ",\"conditions\":" << array(cond)
      << ",\"externalHistory\":[";
  bool firstExternal = true;
  for (const auto &r : h.rows) {
    if (!externalAttempt(r))
      continue;
    if (!firstExternal) out << ",";
    firstExternal = false;
    out << "{\"term\":" << quote(termName(r.term)) << ",\"course\":" << quote(r.values[1])
        << ",\"id\":" << quote(c.canonical(r.course)) << ",\"source\":" << quote(r.values[4]) << ",\"origin\":" << quote(r.kind)
        << ",\"grade\":" << quote(r.grade) << ",\"units\":" << r.units << "}";
  }
  out << "],\"terms\":[";
  bool first = true;
  for (const auto &s : p.terms) {
    if (!first)
      out << ",";
    first = false;
    out << "{\"term\":" << quote(termName(s.term))
        << ",\"code\":" << quote(termCode(s.term))
        << ",\"year\":" << (std::max(0, s.term - o.entry) / 4 + 1)
        << ",\"units\":" << s.load << ",\"courses\":[";
    bool fc = true;
    for (const auto &i : s.items) {
      if (!fc)
        out << ",";
      fc = false;
      out << "{\"id\":" << quote(i.id) << ",\"label\":"
          << quote(i.kind == "Elective reservation" ? "Elective"
                                                    : c.label(i.id))
          << ",\"title\":" << quote(i.title) << ",\"kind\":" << quote(i.kind)
          << ",\"proof\":" << quote(i.proof)
          << ",\"offering\":" << quote(i.offer)
          << ",\"evidence\":" << quote(i.note) << ",\"url\":" << quote(i.url)
          << ",\"units\":" << i.units << ",\"required\":" << flag(i.required)
          << "}";
    }
    out << "]}";
  }
  out << "],\"blockers\":[";
  first = true;
  for (const auto &[id, why] : p.unmet) {
    if (!first)
      out << ",";
    first = false;
    out << quote(id + ": " + why);
  }
  out << "],\"requirements\":[";
  first = true;
  for (const auto &id : c.nodes.at(c.root).children) {
    const auto &n = c.nodes.at(id);
    if (!first)
      out << ",";
    first = false;
    out << "{\"name\":" << quote(n.label)
        << ",\"earned\":" << flag(satisfied(c, historic, id, 99999))
        << ",\"projected\":" << flag(satisfied(c, p.ledger, id, 99999)) << "}";
  }
  out << "]}";
  return out.str();
}
#include "audit_plan.hpp"
#include "swaps.hpp"
struct Session {
  std::optional<Catalog> personal;
  std::set<std::string> replacements;
  int revision = 0;
  bool reviewed = false, confirmed = false;
  History history;
  Options opt;
  Result baseline;
  std::chrono::steady_clock::time_point touched =
      std::chrono::steady_clock::now();
  void reset() {
    ++revision;
    reviewed = false;
    confirmed = false;
    replacements.clear(); personal.reset();
    history = {};
    baseline = {};
  }
};
class ReviewApi {
  Catalog catalog;
  std::unordered_map<std::string, Session> clients;
  std::mt19937_64 random{std::random_device{}()};

public:
  explicit ReviewApi(const fs::path &dir) : catalog(dir) {}
  Reply run(const std::string &method, const std::string &path,
            const Settings &q, const std::string &body) {
    if (method == "GET" && path == "/api/catalog")
      return {200, catalogJson(catalog)};
    if (method == "POST" && path == "/api/session") {
      const auto now = std::chrono::steady_clock::now();
      for (auto it = clients.begin(); it != clients.end();)
        if (now - it->second.touched > std::chrono::hours(2))
          it = clients.erase(it);
        else
          ++it;
      if (clients.size() >= 64)
        return error(429,
                     "Close unused sessions and restart the local planner.");
      std::ostringstream id;
      id << std::hex << random() << random();
      clients.emplace(id.str(), Session{});
      return {200, "{\"session\":" + quote(id.str()) + "}"};
    }
    auto client = clients.find(get(q, "session"));
    if (client == clients.end())
      return error(409, "Start a new review session.");
    auto &s = client->second;
    s.touched = std::chrono::steady_clock::now();
    if (path == "/api/review" && method == "POST") {
      s.reset();
      s.history = parseHistory(body);
      try {
        s.opt = options(q, s.history);
      } catch (const std::exception &e) {
        return error(400, e.what());
      }
      s.reviewed = true;
      return {200, previewJson(catalog, s.history, s.opt, q, s.revision)};
    }
    if ((path == "/api/edit" || path == "/api/cancel") && method == "POST") {
      s.reset();
      return {200, "{\"confirmed\":false}"};
    }
    const bool auditPlan=s.history.audit && s.opt.program==catalog.policy.at("program") && s.opt.year==catalog.policy.at("catalog");
    const bool summaryOnly=!auditPlan && (s.history.audit || (s.opt.year=="2026" && catalog.roadmaps.count(s.opt.program)));
    if(auditPlan && !s.personal) s.personal=auditCatalog(catalog,s.history);
    const Catalog &rules=s.personal ? *s.personal : catalog;
    if (path == "/api/confirm" && method == "POST") {
      if (!s.reviewed || get(q, "revision") != std::to_string(s.revision))
        return error(409, "Review the latest version first.");
      if (!s.history.audit && !(s.opt.year=="2026" && catalog.roadmaps.count(s.opt.program)) && (s.opt.program != catalog.policy.at("program") ||
          s.opt.year != catalog.policy.at("catalog")))
        return error(422, "Degree rules unavailable for this selection.");
      if (!s.history.hasTable() ||
          std::any_of(s.history.rows.begin(), s.history.rows.end(),
                      [](const Row &r) { return !r.valid; }))
        return error(422, "Correct flagged input before confirming.");
      if (summaryOnly) {
        s.confirmed = true;
        return {200, previewJson(catalog,s.history,s.opt,q,s.revision)};
      }
      s.baseline = schedule(rules, s.opt, s.history);
      s.confirmed = true;
      return {200, planJson(rules, s.history, s.opt, s.baseline)};
    }
    if (path == "/api/plan" && method == "GET") {
      if (!s.confirmed)
        return error(409,
                     "Confirm the reviewed history before generating a plan.");
      if (summaryOnly) return {200,previewJson(catalog,s.history,s.opt,q,s.revision)};
      return {200, planJson(rules, s.history, s.opt, s.baseline)};
    }
    if ((path=="/api/replacements" && method=="GET") || (path=="/api/replace" && method=="POST")) {
      if (!s.confirmed || summaryOnly || get(q,"revision")!=std::to_string(s.revision))
        return error(409,"Open the latest confirmed plan.");
      const auto old=key(get(q,"course")), requested=key(get(q,"replacement"));
      Strings available;
      for(size_t n=0;n<s.baseline.terms.size();++n){
        const auto &sem=s.baseline.terms[n];
        if(sem.term!=termOf(get(q,"term")))continue;
        for(size_t k=0;k<sem.items.size();++k){
          const auto &item=sem.items[k];
          if(item.id!=old)continue;
          auto pool=replacementPool(rules,item);
          for(const auto &candidate:pool){
            if(method=="POST" && candidate!=requested)continue;
            Catalog changed=rules;
            auto trial=s.baseline;
            if(!tryReplacement(changed,trial,s.history,s.opt,n,k,candidate))continue;
            bool loss=false;
            for(const auto &[nodeId,node]:rules.nodes)
              if(!node.children.empty() && satisfied(rules,s.baseline.ledger,nodeId,99999) &&
                 !satisfied(changed,trial.ledger,nodeId,99999))loss=true;
            if(loss)continue;
            if(method=="POST"){
              s.replacements.erase(old); s.replacements.insert(candidate);
              s.opt.choices.erase(old); s.opt.choices.insert(candidate);
              s.personal=std::move(changed);s.baseline=std::move(trial);++s.revision;
              return {200,"{\"revision\":"+std::to_string(s.revision)+",\"plan\":"+
                     planJson(*s.personal,s.history,s.opt,s.baseline)+"}"};
            }
            available.push_back(candidate);
          }
        }
      }
      return method=="GET"?Reply{200,array(available)}:error(422,"That course does not fit this requirement and semester.");
    }
    if (path == "/api/delay" && method == "POST") {
      if (summaryOnly) return error(400,"Audit results report the schedule and requirements in your evaluation.");
      if (!s.confirmed || get(q, "revision") != std::to_string(s.revision))
        return error(409, "Confirm the current review first.");
      auto id = key(get(q, "course"));
      auto from = s.baseline.when.find(id);
      int to = termOf(get(q, "to"));
      if (from == s.baseline.when.end() || !regular(to) || to <= from->second)
        return error(400, "Select a planned course and a later regular term.");
      auto other = schedule(rules, s.opt, s.history, {{id, to}});
      for(const auto &selected:s.replacements)
        if(!other.when.count(selected))return error(422,"This delay cannot preserve your selected replacement courses.");
      Strings delta;
      std::set<std::string> all;
      for (auto &x : s.baseline.when)
        all.insert(x.first);
      for (auto &x : other.when)
        all.insert(x.first);
      auto downstream = catalog.descendants(id);
      for (const auto &k : all) {
        auto a = s.baseline.when.find(k), b = other.when.find(k);
        auto x = a == s.baseline.when.end() ? "Unscheduled"
                                            : termName(a->second),
             y = b == other.when.end() ? "Unscheduled" : termName(b->second);
        if (x != y)
          delta.push_back(catalog.label(k) +
                          (std::find(downstream.begin(), downstream.end(), k) !=
                                   downstream.end()
                               ? " (downstream)"
                               : "") +
                          ": " + x + " → " + y);
      }
      return {200, "{\"baseline\":" + quote(termName(s.baseline.finish)) +
                       ",\"changes\":" + array(delta) + ",\"scenario\":" +
                       planJson(rules, s.history, s.opt, other) + "}"};
    }
    return error(404, "Unknown planner action.");
  }
};
} // namespace degree
