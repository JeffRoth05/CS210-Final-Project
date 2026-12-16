#pragma once
#include "history.hpp"
namespace degree {
using Clauses = std::vector<Strings>;
struct CourseRule {
  std::string id, label, title, minimum, seasons, evidence, url;
  int units{}, hint{};
  Clauses prior, concurrent;
};
struct Node {
  std::string id, mode, label, target;
  int count{};
  Strings children;
};
struct Offering {
  std::string label, note, url;
};
inline Clauses clauses(const std::string &text) {
  Clauses result;
  for (const auto &group : split(text, ','))
    result.push_back(split(group, '/'));
  return result;
}
inline std::string baseId(const std::string &condition) {
  return condition.substr(0, condition.find(':'));
}
inline std::string threshold(const std::string &atom) {
  auto p = atom.find(':');
  return p == std::string::npos ? "PASS" : atom.substr(p + 1);
}
inline std::vector<Strings> readTable(const fs::path &path, size_t width) {
  std::ifstream in(path);
  if (!in)
    throw std::runtime_error("Missing data file " + path.string());
  std::vector<Strings> records;
  std::string line;
  std::getline(in, line);
  int n = 1;
  while (std::getline(in, line)) {
    ++n;
    if (trim(line).empty() || line[0] == '#')
      continue;
    if (line.back() == '\r')
      line.pop_back();
    auto f = fields(line, '\t');
    if (f.size() != width)
      throw std::runtime_error(path.filename().string() + " line " +
                               std::to_string(n) +
                               " has the wrong field count.");
    records.push_back(f);
  }
  return records;
}
struct Catalog {
  std::unordered_map<std::string, CourseRule> courses;
  std::unordered_map<std::string, std::string> aliases;
  std::unordered_map<std::string, Strings> downstream;
  std::map<std::pair<std::string, int>, Offering> exact;
  std::map<std::string, Node> nodes;
  Settings policy;
  Settings creditGroups;
  std::set<std::pair<std::string, std::string>> approvedExams;
  std::set<std::string> roadmaps;
  std::map<std::string,std::set<std::string>> swapGroups;
  Strings order;
  std::set<std::string> required, major, impossible;
  std::unordered_map<std::string, int> reach;
  std::string root;
  explicit Catalog(const fs::path &dir) {
    for(const auto &f:readTable(dir/"swap_groups.tsv",2))swapGroups[f[0]].insert(key(f[1]));
    for (const auto &f : readTable(dir / "majors.tsv", 2)) roadmaps.insert(f[0]);
    for (const auto &f : readTable(dir / "courses.tsv", 10)) {
      CourseRule c;
      c.id = key(f[0]);
      c.label = f[0];
      c.title = f[1];
      c.units = unitsOf(f[2]);
      c.prior = clauses(f[3]);
      c.concurrent = clauses(f[4]);
      c.minimum = f[5];
      c.hint = std::stoi(f[6]);
      c.seasons = f[7];
      c.evidence = f[8];
      c.url = f[9];
      if (c.units <= 0 || !courses.emplace(c.id, c).second)
        throw std::runtime_error("Invalid catalog course " + c.id);
      order.push_back(c.id);
    }
    for (const auto &a : readTable(dir / "aliases.tsv", 2)) {
      if (!courses.count(key(a[1])))
        throw std::runtime_error("Unknown alias target");
      aliases[key(a[0])] = key(a[1]);
    }
    for (const auto &f : readTable(dir / "offerings.tsv", 4))
      exact[{key(f[0]), termOf(f[1])}] = {"Confirmed", f[2], f[3]};
    for (const auto &f : readTable(dir / "exam_equivalents.tsv", 2))
      approvedExams.emplace(key(f[0]), key(f[1]));
    for (const auto &f : readTable(dir / "credit_groups.tsv", 2))
      creditGroups[key(f[1])] = f[0];
    for (const auto &f : readTable(dir / "policy.tsv", 2))
      policy[f[0]] = f[1];
    std::vector<std::pair<std::string, std::string>> edges;
    for (const auto &f : readTable(dir / "requirements.tsv", 6)) {
      Node n{f[0], f[2], f[4], f[5], f[3].empty() ? 0 : std::stoi(f[3]), {}};
      if (!nodes.emplace(n.id, n).second)
        throw std::runtime_error("Duplicate requirement " + n.id);
      if (f[1].empty()) {
        if (!root.empty())
          throw std::runtime_error("Multiple requirement roots");
        root = n.id;
      } else
        edges.emplace_back(f[1], n.id);
      if (!n.target.empty() && !courses.count(n.target))
        throw std::runtime_error("Missing requirement course " + n.target);
      if (f[1] == "core" || f[1] == "prep")
        required.insert(n.target);
      if (f[1] == "core" || f[1] == "database" || f[1] == "language" ||
          f[1] == "electives")
        major.insert(n.target);
    }
    for (const auto &e : edges)
      nodes.at(e.first).children.push_back(e.second);
    std::set<std::string> seen;
    std::function<void(const std::string &)> visit = [&](const auto &id) {
      if (!seen.insert(id).second)
        throw std::runtime_error("Cycle in requirement tree: " + id);
      const auto &n = nodes.at(id);
      if (n.mode == "COURSE" || n.mode == "LOCAL") {
        if (n.target.empty() || !n.children.empty())
          throw std::runtime_error("Invalid course leaf " + id);
      } else if (n.children.empty() ||
                 (n.mode != "ALL" && n.mode != "ANY" && n.mode != "CHOOSE") ||
                 (n.mode == "CHOOSE" &&
                  (n.count < 1 ||
                   n.count > static_cast<int>(n.children.size()))))
        throw std::runtime_error("Invalid requirement group " + id);
      for (const auto &ch : n.children)
        visit(ch);
    };
    visit(root);
    if (seen.size() != nodes.size())
      throw std::runtime_error("Disconnected requirement tree");
    for (const auto &id : order) {
      const auto &c = courses.at(id);
      for (const auto *groups : {&c.prior, &c.concurrent})
        for (const auto &group : *groups)
          for (const auto &atom : group) {
            auto p = baseId(atom);
            if (p.front() == '@')
              continue;
            if (!courses.count(p))
              throw std::runtime_error(id + " refers to missing " + p);
            if (groups == &c.prior)
              downstream[p].push_back(id);
          }
    }
    for (const auto &id : order)
      reach[id] = static_cast<int>(descendants(id).size());
    checkCycles();
  }
  bool examEquivalent(const Row &r, const std::string &id) const {
    return r.kind == "AP" && r.valid && earned(r.grade) &&
           approvedExams.count({key(r.values[4]), id}) != 0;
  }
  int floor(const std::string &name) const {
    return std::stoi(policy.at(name)) * 100;
  }
  std::string canonical(const std::string &id) const {
    auto it = aliases.find(id);
    return it == aliases.end() ? id : it->second;
  }
  std::string label(const std::string &id) const {
    return courses.count(id) ? courses.at(id).label : id;
  }
  Strings descendants(const std::string &id) const {
    std::set<std::string> seen{id};
    std::queue<std::string> q;
    q.push(id);
    while (!q.empty()) {
      auto here = q.front();
      q.pop();
      auto e = downstream.find(here);
      if (e != downstream.end())
        for (const auto &next : e->second)
          if (seen.insert(next).second)
            q.push(next);
    }
    seen.erase(id);
    return {seen.begin(), seen.end()};
  }
  Offering offering(const std::string &id, int term) const {
    auto it = exact.find({id, term});
    if (it != exact.end())
      return it->second;
    const auto &c = courses.at(id);
    const auto season = termCode(term).substr(0, 2);
    if (c.seasons.find(season) != std::string::npos)
      return {"Projected", c.evidence, c.url};
    return {"Unknown",
            "No section or seasonal evidence for " + termName(term) + ". " +
                c.evidence,
            c.url};
  }
  int need(const Node &n) const {
    return n.mode == "ALL"   ? static_cast<int>(n.children.size())
           : n.mode == "ANY" ? 1
                             : n.count;
  }

private:
  // Strict edges consume an earlier layer. Corequisite cycles may share a
  // layer. A disjunction succeeds when any branch is grounded.
  void checkCycles() {
    std::set<std::string> done;
    auto allows = [](const Clauses &groups, const std::set<std::string> &a,
                     const std::set<std::string> &b) {
      for (const auto &options : groups) {
        bool ok = false;
        for (const auto &atom : options) {
          auto id = baseId(atom);
          if (id.front() == '@' || a.count(id) || b.count(id)) {
            ok = true;
            break;
          }
        }
        if (!ok)
          return false;
      }
      return true;
    };
    while (true) {
      std::set<std::string> layer;
      for (const auto &id : order)
        if (!done.count(id) && allows(courses.at(id).prior, done, {}))
          layer.insert(id);
      bool changed = true;
      while (changed) {
        changed = false;
        auto candidates = layer;
        for (const auto &id : candidates)
          if (!allows(courses.at(id).concurrent, done, layer)) {
            layer.erase(id);
            changed = true;
          }
      }
      if (layer.empty())
        break;
      done.insert(layer.begin(), layer.end());
    }
    for (const auto &id : order)
      if (!done.count(id))
        impossible.insert(id);
  }
};
struct Mark {
  std::string id, grade, origin, evidence;
  int term{}, units{};
  bool ip = false, proposal = false;
  bool exam = false;
};
using Ledger = std::unordered_map<std::string, std::vector<Mark>>;
inline bool upperCourse(const std::string &k) {
  auto i = k.find_first_of("0123456789");
  if (i == std::string::npos)
    return false;
  int n = std::atoi(k.c_str() + i);
  return n >= 300 && n <= 599 && n != 397;
}
inline bool meets(const Catalog &cat, const Ledger &book, const std::string &id,
                  int through, const std::string &minimum) {
  auto it = book.find(id);
  if (it == book.end())
    return false;
  for (const auto &m : it->second)
    if (m.term <= through && m.units >= cat.courses.at(id).units &&
        (m.exam || gradeMeets(m.grade, minimum)))
      return true;
  return false;
}
struct Totals {
  int units{}, upper{}, res{}, resUpper{}, resMajor{};
};
inline Totals credits(const Catalog &cat, const Ledger &book, int through) {
  Totals t;
  struct Contribution {
    int all = 0, home = 0, nonCommunity = 0;
    bool upper = false, major = false;
  };
  std::map<std::string, Contribution> counts;
  for (const auto &[id, marks] : book) {
    const bool elective = id.rfind("FLEX", 0) == 0;
    if (!elective && !cat.courses.count(id))
      continue;
    const int maximum = elective ? 99900 : cat.courses.at(id).units;
    auto &bucket = counts[get(cat.creditGroups, id, id)];
    bucket.upper = upperCourse(id) || id.rfind("FLEXU", 0) == 0;
    bucket.major = bucket.major || cat.major.count(id);
    for (const auto &m : marks)
      if (m.term <= through && earned(m.grade)) {
        int u = std::min(m.units, maximum);
        bucket.all = std::max(bucket.all, u);
        if (m.origin == "SDSU")
          bucket.home = std::max(bucket.home, u);
        if (m.origin != "Community college")
          bucket.nonCommunity = std::max(bucket.nonCommunity, u);
      }
  }
  int communityOnly = 0;
  for (const auto &pair : counts) {
    const auto &v = pair.second;
    t.units += v.nonCommunity;
    communityOnly += v.all - v.nonCommunity;
    t.res += v.home;
    if (v.upper) {
      t.upper += v.nonCommunity;
      t.resUpper += v.home;
      if (v.major)
        t.resMajor += v.home;
    }
  }
  t.units += std::min(communityOnly, cat.floor("community_limit"));
  return t;
}
inline Ledger posted(const Catalog &cat, const History &h, bool includeIP) {
  Ledger b;
  for (const auto &r : h.rows) {
    auto id = cat.canonical(r.course);
    if (!r.valid || !cat.courses.count(id) || r.units <= 0)
      continue;
    if (r.ip && !includeIP)
      continue;
    if (!r.ip && !earned(r.grade))
      continue;
    const auto source = upper(r.values[4]);
    const auto origin =
        r.kind == "Transfer" &&
                (source.find("COMMUNITY COLLEGE") != std::string::npos ||
                 source.find("[CCC]") != std::string::npos)
            ? "Community college"
            : r.kind;
    b[id].push_back({id, r.ip ? "A" : r.grade, origin,
                     "line " + std::to_string(r.line) + " (" +
                         termCode(r.term) +
                         (r.ip ? ", IP assumed passing" : ", " + r.grade) + ")",
                     r.term, r.units, r.ip, false});
    b[id].back().exam = cat.examEquivalent(r, id);
  }
  return b;
}
inline bool satisfied(const Catalog &c, const Ledger &b,
                      const std::string &node, int through) {
  const auto &n = c.nodes.at(node);
  if(n.mode=="APPLIED") return meets(c,b,n.target,through,"PASS");
  if (n.mode == "LOCAL") {
    auto it = b.find(n.target);
    if (it == b.end())
      return false;
    for (const auto &m : it->second)
      if (m.origin == "SDSU" && m.term <= through &&
          m.units >= c.courses.at(n.target).units && earned(m.grade))
        return true;
    return false;
  }
  if (n.mode == "COURSE")
    return meets(c, b, n.target, through, c.courses.at(n.target).minimum);
  int count = 0;
  for (const auto &ch : n.children)
    if (satisfied(c, b, ch, through))
      ++count;
  return count >= c.need(n);
}
} // namespace degree
