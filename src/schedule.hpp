#pragma once
#include "degree.hpp"
namespace degree {
struct Options {
  int entry = -1, first = -1, cap = 0;
  std::string program, year;
  std::set<std::string> assumptions, choices;
};
struct Item {
  std::string id, title, kind, proof, note, url, offer;
  int units{};
  bool required = false;
};
struct Semester {
  int term{}, load{};
  std::vector<Item> items;
};
struct Result {
  std::vector<Semester> terms;
  std::map<std::string, int> when;
  std::map<std::string, std::string> unmet;
  Strings checks, conditions;
  Ledger ledger;
  int finish = -1, window = -1;
  long long cap = 0;
};
inline bool availableAtom(const Catalog &c, const Options &o, const Ledger &b,
                          const std::string &atom, int prior,
                          int standingTerm) {
  if (atom == "@JUNIOR")
    return credits(c, b, standingTerm).units >= 6000;
  if (atom.front() == '@')
    return o.assumptions.count(atom) > 0;
  return meets(c, b, baseId(atom), prior, threshold(atom));
}
inline bool groupOK(const Catalog &c, const Options &o, const Ledger &b,
                    const Strings &group, int cutoff, int standing) {
  for (const auto &a : group)
    if (availableAtom(c, o, b, a, cutoff, standing))
      return true;
  return false;
}
inline std::string readableAtom(const Catalog &c, const std::string &a) {
  static const Settings labels = {
      {"@CALCPLACE", "calculus placement"},
      {"@WRITEPLACE", "writing placement"},
      {"@MATHPLACE", "precalculus placement"},
      {"@JUNIOR", "60 earned units before this term"},
      {"@FOWLER", "Fowler approval"}};
  if (a.front() == '@')
    return get(labels, a, a);
  return c.label(baseId(a)) +
         (threshold(a) == "PASS" ? "" : " at " + threshold(a) + " or higher");
}
struct Selector {
  const Catalog &cat;
  const Options &opt;
  const Ledger &initial;
  std::map<std::string, std::string> targets;
  Selector(const Catalog &c, const Options &o, const Ledger &b)
      : cat(c), opt(o), initial(b) {}
  int cost(const std::string &node) const {
    if (satisfied(cat, initial, node, 99999))
      return -10000;
    const auto &n = cat.nodes.at(node);
    if (n.mode == "COURSE" || n.mode == "LOCAL" || n.mode == "APPLIED") {
      const auto &r = cat.courses.at(n.target);
      if (n.mode == "LOCAL" && meets(cat, initial, n.target, 99999, "PASS"))
        return 200;
      const bool blocked = cat.impossible.count(n.target) || r.seasons.empty();
      return (opt.choices.count(n.target) ? -1000 : 0) + (blocked ? 80 : 0) +
             (targets.count(n.target) ? 0 : 3);
    }
    std::vector<int> score;
    for (const auto &ch : n.children)
      score.push_back(std::max(0, cost(ch)));
    std::sort(score.begin(), score.end());
    std::set<std::string> fixedIds;
    int sum = 0;
    for (int i = 0; i < cat.need(n); ++i)
      sum += score[i];
    return sum;
  }
  void target(const std::string &id, const std::string &min) {
    auto it = targets.find(id);
    if (it == targets.end() || gradeValue(min) > gradeValue(it->second))
      targets[id] = min;
  }
  void choose(const std::string &node) {
    const auto &n = cat.nodes.at(node);
    if (n.mode == "COURSE" || n.mode == "LOCAL" || n.mode == "APPLIED") {
      target(n.target, n.mode=="APPLIED" ? "PASS" : cat.courses.at(n.target).minimum);
      return;
    }
    auto children = n.children;
    if (n.mode != "ALL")
      std::stable_sort(
          children.begin(), children.end(),
          [&](const auto &a, const auto &b) { return cost(a) < cost(b); });
    for (int i = 0; i < cat.need(n); ++i)
      choose(children[i]);
  }
  std::string alternative(const Strings &group) const {
    auto score = [&](const std::string &a) {
      if (availableAtom(cat, opt, initial, a, 99999, 99999))
        return -100;
      if (a.front() == '@')
        return a == "@JUNIOR" ? 0 : 40;
      auto id = baseId(a);
      return (targets.count(id) ? 0 : 4) +
             (cat.impossible.count(id) ? 100 : 0) +
             (cat.courses.at(id).seasons.empty() ? 30 : 0);
    };
    return *std::min_element(
        group.begin(), group.end(),
        [&](const auto &a, const auto &b) { return score(a) < score(b); });
  }
  void expand() {
    choose(cat.root);
    std::queue<std::string> pending;
    std::set<std::string> expanded;
    for (const auto &x : targets)
      pending.push(x.first);
    while (!pending.empty()) {
      auto id = pending.front();
      pending.pop();
      if (meets(cat, initial, id, 99999, targets.at(id)) ||
          !expanded.insert(id).second)
        continue;
      const auto &r = cat.courses.at(id);
      for (auto gs : {&r.prior, &r.concurrent})
        for (const auto &g : *gs) {
          auto a = alternative(g);
          if (a.front() == '@')
            continue;
          auto p = baseId(a);
          target(p, threshold(a));
          pending.push(p);
        }
    }
  }
};
inline bool orderedBefore(const Catalog &c, const std::string &a,
                          const std::string &b, int slot) {
  auto rank = [&](const std::string &id) {
    const auto &x = c.courses.at(id);
    return std::make_tuple(x.hint > slot + 1, x.seasons.size() > 2,
                           -c.reach.at(id), x.hint, id);
  };
  return rank(a) < rank(b);
}
inline void addItem(Semester &s, Item item) {
  s.load += item.units;
  s.items.push_back(std::move(item));
}
inline std::string describe(const Catalog &c, const Options &o,
                            const Ledger &book, const CourseRule &cr, int t) {
  Strings notes;
  for (auto gs : {&cr.prior, &cr.concurrent})
    for (const auto &options : *gs) {
      bool co = gs == &cr.concurrent;
      int limit = co ? t : t - 1;
      for (const auto &a : options)
        if (availableAtom(c, o, book, a, limit, t - 1)) {
          if (a.front() == '@')
            notes.push_back(readableAtom(c, a) +
                            (a == "@JUNIOR" ? "" : " (selected at review)"));
          else {
            const auto id = baseId(a);
            const auto &marks = book.at(id);
            for (const auto &m : marks)
              if (m.term <= limit && m.units >= c.courses.at(id).units &&
                  (m.exam || gradeMeets(m.grade, threshold(a)))) {
                notes.push_back(c.label(id) + (co ? " (corequisite)" : "") +
                                " via " + m.evidence);
                break;
              }
          }
          break;
        }
    }
  return notes.empty() ? "No course prerequisite in bundled path."
                       : join(notes, "; ");
}
// Return an atomic same-term enrollment bundle, or a concrete reason for
// deferral.
inline bool bundleFor(const Catalog &c, const Options &o, const Ledger &b,
                      const Selector &select, const std::string &start,
                      int term, const std::map<std::string, int> &delays,
                      std::set<std::string> &bundle, std::string &reason) {
  std::queue<std::string> q;
  q.push(start);
  while (!q.empty()) {
    auto id = q.front();
    q.pop();
    if (!bundle.insert(id).second)
      continue;
    const auto &course = c.courses.at(id);
    auto delay = delays.find(id);
    if (delay != delays.end() && term < delay->second) {
      reason = "Requested delay until " + termName(delay->second);
      return false;
    }
    if (c.impossible.count(id)) {
      reason = "Unresolvable dependency cycle";
      return false;
    }
    if (c.offering(id, term).label == "Unknown") {
      reason = "No offering evidence for " + termName(term);
      return false;
    }
    for (const auto &opts : course.prior)
      if (!groupOK(c, o, b, opts, term - 1, term - 1)) {
        Strings names;
        for (const auto &a : opts)
          names.push_back(readableAtom(c, a));
        reason = "Needs " + join(names, " or ");
        return false;
      }
    for (const auto &opts : course.concurrent)
      if (!groupOK(c, o, b, opts, term, term - 1)) {
        auto a = select.alternative(opts);
        auto p = baseId(a);
        if (p.front() == '@') {
          reason = "Missing corequisite " + readableAtom(c, p);
          return false;
        }
        if (meets(c, b, p, 99999, threshold(a))) {
          reason = "Waiting for entered corequisite " + c.label(p);
          return false;
        }
        q.push(p);
      }
  }
  return true;
}
inline void validate(const Catalog &c, const Options &o, const History &h,
                     Result &result) {
  auto replay = posted(c, h, true);
  std::set<std::string> proposed;
  for (const auto &sem : result.terms) {
    std::set<std::string> fixedIds;
    int sum = 0;
    for (const auto &item : sem.items) {
      sum += item.units;
      if (item.kind == "In progress" && !fixedIds.insert(item.id).second)
        result.checks.push_back("Repeated IP enrollment in " +
                                termName(sem.term) + ": " + item.id);
      if (item.kind != "Planned" && item.kind != "Elective reservation")
        continue;
      if (!proposed.insert(item.id).second)
        result.checks.push_back("Duplicate planned enrollment: " + item.id);
      if (item.kind == "Planned" && meets(c, replay, item.id, sem.term - 1,
                                          c.courses.at(item.id).minimum))
        result.checks.push_back("Duplicate qualifying credit: " + item.id);
      replay[item.id].push_back({item.id, "A", "SDSU", termName(sem.term),
                                 sem.term, item.units, false, true});
    }
    if (sum != sem.load)
      result.checks.push_back("Term load mismatch: " + termName(sem.term));
    const bool enrolled =
        std::any_of(sem.items.begin(), sem.items.end(),
                    [](const Item &i) { return i.kind == "In progress"; });
    if (sum > o.cap && (sem.term >= o.first || enrolled))
      result.checks.push_back("Entered load exceeds cap in " +
                              termName(sem.term));
    for (const auto &item : sem.items) {
      if (item.kind != "Planned" && item.kind != "In progress")
        continue;
      if (!c.courses.count(item.id))
        continue;
      if (item.kind == "Planned" &&
          c.offering(item.id, sem.term).label == "Unknown")
        result.checks.push_back("Missing offering evidence: " + item.id);
      const auto &cr = c.courses.at(item.id);
      for (auto gs : {&cr.prior, &cr.concurrent})
        for (const auto &group : *gs) {
          if (!groupOK(c, o, replay, group,
                       gs == &cr.prior ? sem.term - 1 : sem.term,
                       sem.term - 1)) {
            Strings opts;
            for (const auto &a : group)
              opts.push_back(readableAtom(c, a));
            result.checks.push_back(c.label(item.id) + " in " +
                                    termName(sem.term) + " needs " +
                                    join(opts, " or "));
          }
        }
    }
  }
  result.ledger = std::move(replay);
}
inline bool reachesFloors(const Catalog &c, const Totals &t) {
  return t.units >= c.floor("total_units") &&
         t.upper >= c.floor("upper_units") &&
         t.res >= c.floor("residence_units") &&
         t.resUpper >= c.floor("residence_upper") &&
         t.resMajor >= c.floor("residence_major_upper");
}
inline Result scheduleWithBudgets(const Catalog &c, const Options &o, const History &h,
                       const std::map<std::string, int> &delays, const std::map<int,int> &budgets) {
  Result p;
  p.cap = o.cap;
  auto book = posted(c, h, true);
  Selector select(c, o, book);
  select.expand();
  const int normal = std::stoi(c.policy.at("regular_terms")),
            extra = std::stoi(c.policy.at("extension_terms"));
  p.window = o.entry + 2 * (normal - 1);
  auto projected = book;
  for (const auto &[id, min] : select.targets)
    if (!meets(c, book, id, 99999, min))
      projected[id].push_back(
          {id, "A", "SDSU", "", 0, c.courses.at(id).units, false, true});
  const auto t = credits(c, projected, 99999);
  int flex = std::max({0, c.floor("total_units") - t.units,
                       c.floor("residence_units") - t.res,
                       c.floor("upper_units") - t.upper,
                       c.floor("residence_upper") - t.resUpper});
  int upperFlex = std::max({0, c.floor("upper_units") - t.upper,
                            c.floor("residence_upper") - t.resUpper});
  std::set<int> calendar;
  for (int i = 0; i < normal + extra; ++i)
    calendar.insert(o.entry + 2 * i);
  for (const auto &r : h.rows)
    if (r.valid && !externalAttempt(r) && r.term >= o.entry)
      calendar.insert(r.term);
  std::map<std::string, std::string> reasons;
  int serial = 0;
  for (int term : calendar) {
    Semester sem{term, 0, {}};
    const int budget = budgets.count(term) ? budgets.at(term) : o.cap;
    for (const auto &r : h.rows)
      if (r.valid && !externalAttempt(r) && r.term == term) {
        auto id = c.canonical(r.course);
        bool known = c.courses.count(id);
        std::string kind =
            r.ip ? "In progress"
                 : (earned(r.grade) && r.units > 0 ? "Entered credit"
                                                   : "Finished attempt");
        auto offer =
            known ? c.offering(id, term)
                  : Offering{"Unknown", "No matched course offering.", ""};
        addItem(sem,
                {id, known ? c.courses.at(id).title : r.values[4], kind,
                 "Course history line " + std::to_string(r.line), offer.note,
                 offer.url, offer.label, r.kind == "SDSU" || r.ip ? r.units : 0,
                 c.required.count(id) != 0});
      }
    if (regular(term) && term >= o.first &&
        term <= o.entry + 2 * (normal + extra - 1)) {
      Strings eligible;
      for (const auto &[id, min] : select.targets)
        if (!meets(c, book, id, 99999, min))
          eligible.push_back(id);
      std::stable_sort(
          eligible.begin(), eligible.end(), [&](const auto &a, const auto &b) {
            return orderedBefore(c, a, b, (term - o.entry) / 2 + 1);
          });
      std::queue<std::string> ready, deferred;
      for (const auto &id : eligible)
        ready.push(id);
      bool added = true;
      while (added && !ready.empty()) {
        added = false;
        while (!ready.empty()) {
          auto id = ready.front();
          ready.pop();
          if (meets(c, book, id, 99999, select.targets.at(id)))
            continue;
          std::set<std::string> bundle;
          std::string why;
          if (!bundleFor(c, o, book, select, id, term, delays, bundle, why)) {
            reasons[id] = why;
            deferred.push(id);
            continue;
          }
          int load = 0;
          for (const auto &k : bundle)
            load += c.courses.at(k).units;
          if (sem.load + load > budget) {
            reasons[id] =
                load > o.cap
                    ? "Course or corequisite bundle exceeds the unit cap"
                    : "Insufficient space under the term cap";
            deferred.push(id);
            continue;
          }
          for (const auto &k : bundle) {
            const auto &cr = c.courses.at(k);
            book[k].push_back({k, "A", "SDSU", "planned " + termCode(term),
                               term, cr.units, false, true});
            p.when[k] = term;
          }
          for (const auto &k : bundle) {
            const auto &cr = c.courses.at(k);
            auto off = c.offering(k, term);
            addItem(sem, {k, cr.title, "Planned",
                          describe(c, o, book, cr, term), off.note, off.url,
                          off.label, cr.units, c.required.count(k) != 0});
          }
          added = true;
        }
        ready.swap(deferred);
      }
      int room = budget - sem.load;
      while (room >= 100 && flex > 0) {
        const bool upper =
            upperFlex > 0 && credits(c, book, term - 1).units >= 6000;
        int amt = std::min({300, room, upper ? upperFlex : flex - upperFlex});
        if (amt <= 0)
          break;
        auto id =
            std::string(upper ? "FLEXU" : "FLEXL") + std::to_string(++serial);
        book[id].push_back(
            {id, "A", "SDSU", "elective reservation", term, amt, false, true});
        addItem(sem, {id,
                      upper ? "Upper-division elective to select"
                            : "Open elective units to select",
                      "Elective reservation",
                      upper ? "Junior standing reached before term."
                            : "Degree-unit balance.",
                      "Select an approved course and verify a section.", "",
                      "Unknown", amt, false});
        flex -= amt;
        room -= amt;
        if (upper)
          upperFlex -= amt;
      }
    }
    bool complete = satisfied(c, book, c.root, term) &&
                    reachesFloors(c, credits(c, book, term));
    if (complete && p.finish < 0)
      p.finish = term;
    if (term <= p.window || !sem.items.empty() || sem.term == p.finish)
      p.terms.push_back(std::move(sem));
  }
  for (const auto &[id, min] : select.targets)
    if (!meets(c, book, id, 99999, min)) {
      const auto &cr = c.courses.at(id);
      auto why = get(reasons, id, "Outside the modeled planning window");
      if (c.impossible.count(id))
        why = "Unresolvable dependency cycle";
      else if (cr.units > o.cap)
        why = "Course exceeds unit cap";
      else if (cr.seasons.empty())
        why = "No supported regular-season offering";
      p.unmet[c.label(id)] = why;
    }
  validate(c, o, h, p);
  auto totals = credits(c, p.ledger, 99999);
  const std::vector<std::tuple<std::string, int, std::string>> floors = {
      {"total_units", totals.units, "Total degree units"},
      {"upper_units", totals.upper, "Upper-division units"},
      {"residence_units", totals.res, "SDSU residence"},
      {"residence_upper", totals.resUpper, "Upper-division residence"},
      {"residence_major_upper", totals.resMajor,
       "Upper-division major residence"}};
  for (const auto &[k, v, name] : floors)
    if (v < c.floor(k))
      p.unmet[name] = unitText(c.floor(k) - v) + " more units needed";
  if (!p.checks.empty() || !p.unmet.empty())
    p.finish = -1;
  return p;
}
// Try lighter terms while preserving the completion term and all scheduled targets.
inline Result schedule(const Catalog &c, const Options &o, const History &h,
                       const std::map<std::string, int> &delays = {}) {
  std::map<int,int> budgets;
  auto best = scheduleWithBudgets(c, o, h, delays, budgets);
  auto score = [](const Result &plan) {
    long long total = 0, squares = 0;
    for (const auto &sem : plan.terms) {
      total += sem.load;
      squares += static_cast<long long>(sem.load) * sem.load;
    }
    return std::make_pair(total, squares);
  };
  const auto original = best.terms;
  for (const auto &sem : original) {
    if (sem.term < o.first || !regular(sem.term)) continue;
    // On partial plans use the last displayed semester as the balancing horizon.
    const int horizon = best.finish < 0 ? best.terms.back().term : best.finish;
    if (sem.term >= horizon) continue;
    const auto priorScore = score(best);
    int preferred = o.cap;
    for (int cap = o.cap - 100; cap >= 100; cap -= 100) {
      budgets[sem.term] = cap;
      auto trial = scheduleWithBudgets(c, o, h, delays, budgets);
      if (trial.finish != best.finish || trial.checks != best.checks ||
          trial.unmet != best.unmet || trial.when.size() != best.when.size()) continue;
      if (best.finish < 0 && (trial.terms.back().term > best.terms.back().term ||
          credits(c,trial.ledger,horizon).units < credits(c,best.ledger,horizon).units)) continue;
      if (score(trial) < score(best)) {
        best = std::move(trial);
        preferred = cap;
      }
    }
    if (score(best) == priorScore) budgets.erase(sem.term);
    else budgets[sem.term] = preferred;
  }
  return best;
}
} // namespace degree
