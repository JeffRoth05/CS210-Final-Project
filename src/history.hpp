#pragma once
#include <array>
#include <limits>
#include <optional>
#include <regex>
#include <set>
namespace degree {
using Strings = std::vector<std::string>;
using Settings = std::map<std::string, std::string>;
inline std::string get(const Settings &s, const std::string &k,
                       const std::string &fallback = "") {
  auto it = s.find(k);
  return it == s.end() ? fallback : it->second;
}
inline std::string quote(const std::string &s) {
  return "\"" + jsonEscape(s) + "\"";
}
inline std::string array(const Strings &items) {
  std::string out = "[";
  for (const auto &item : items) {
    if (out.size() > 1)
      out += ",";
    out += quote(item);
  }
  return out + "]";
}
inline std::string join(const Strings &v, const std::string &separator) {
  std::string out;
  for (size_t i = 0; i < v.size(); ++i) {
    if (i)
      out += separator;
    out += v[i];
  }
  return out;
}
inline Strings fields(const std::string &s, char delim) {
  Strings out(1);
  for (char c : s) {
    if (c == delim)
      out.emplace_back();
    else
      out.back() += c;
  }
  return out;
}
inline std::string clean(std::string s) {
  s = trim(s);
  for (const std::string wrap : {"**", "__", "\x60", "*", "_"}) {
    if (s.size() > 2 * wrap.size() && s.compare(0, wrap.size(), wrap) == 0 &&
        s.compare(s.size() - wrap.size(), wrap.size(), wrap) == 0)
      s = trim(s.substr(wrap.size(), s.size() - 2 * wrap.size()));
  }
  return s;
}
inline std::string key(std::string s) {
  s = upper(clean(s));
  s.erase(std::remove_if(s.begin(), s.end(),
                         [](unsigned char c) { return std::isspace(c); }),
          s.end());
  return s;
}
inline int unitsOf(const std::string &s) {
  static const std::regex syntax("[0-9]{1,3}(\\.[0-9]{1,2})?");
  if (!std::regex_match(s, syntax))
    return -1;
  auto part = fields(s, '.');
  return std::stoi(part[0]) * 100 +
         (part.size() == 2 ? std::stoi((part[1] + "0").substr(0, 2)) : 0);
}
inline std::string unitText(int u) {
  std::ostringstream o;
  o << u / 100;
  if (u % 100)
    o << '.' << std::setw(2) << std::setfill('0') << u % 100;
  return o.str();
}
// Calendar order within each academic year: winter, spring, summer, fall.
inline int termOf(std::string s) {
  s = key(s);
  static const std::regex pat("(WI|SP|SU|FA)([0-9]{2}|20[0-9]{2})");
  std::smatch m;
  if (!std::regex_match(s, m, pat))
    return -1;
  int year = std::stoi(m[2]);
  if (year < 100)
    year += 2000;
  return 4 * year + (m[1] == "WI"   ? 0
                     : m[1] == "SP" ? 1
                     : m[1] == "SU" ? 2
                                    : 3);
}
inline bool regular(int t) { return t >= 0 && t % 2 == 1; }
inline int nextTerm(int t) { return (t % 2 ? t + 2 : t + 1); }
inline std::string termName(int t) {
  if (t < 0)
    return {};
  static const std::array<std::string, 4> seasons = {"Winter", "Spring",
                                                     "Summer", "Fall"};
  return seasons[t % 4] + " " + std::to_string(t / 4);
}
inline std::string termCode(int t) {
  if (t < 0)
    return {};
  static const std::array<std::string, 4> seasons = {"WI", "SP", "SU", "FA"};
  return seasons[t % 4] + std::to_string(t / 4).substr(2);
}
inline int gradeValue(const std::string &g) {
  static const Strings grades = {"F",  "D-", "D",  "D+", "C-", "C", "C+",
                                 "B-", "B",  "B+", "A-", "A",  "A+"};
  auto a = std::find(grades.begin(), grades.end(), g);
  return a == grades.end() ? -1 : static_cast<int>(a - grades.begin());
}
inline bool earned(const std::string &g) {
  return gradeValue(g) > 0 || g == "CR" || g == "P" || g == "AP" || g == "T";
}
inline bool gradeMeets(const std::string &g, const std::string &min) {
  return earned(g) && (min == "PASS" || (gradeValue(g) >= 0 &&
                                         gradeValue(g) >= gradeValue(min)));
}
struct Row {
  int line{}, term = -1, units = -1;
  std::string raw, course, grade, kind, status;
  Strings values, original, warnings;
  bool valid = false, ip = false;
};
inline bool externalAttempt(const Row &r) {
  return r.valid && !r.ip && (r.kind == "AP" || r.kind == "Transfer");
}
struct History {
  std::string program, year;
  std::vector<Row> rows;
  Strings notices;
  bool audit = false;
  std::map<std::string,Strings> auditSections;
  Strings auditOrder;
  std::vector<Strings> applications;
  bool header = false;
  bool hasTable() const { return header || !rows.empty(); }
};
inline Strings markdownCells(const std::string &raw) {
  auto s = trim(raw);
  if (!s.empty() && s.front() == '|')
    s.erase(s.begin());
  if (!s.empty() && s.back() == '|' &&
      (s.size() < 2 || s[s.size() - 2] != '\\'))
    s.pop_back();
  Strings cells(1);
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size() &&
        (s[i + 1] == '|' || s[i + 1] == '\\')) {
      cells.back() += s[i];
      cells.back() += s[++i];
    } else if (s[i] == '|')
      cells.emplace_back();
    else
      cells.back() += s[i];
  }
  return cells;
}
inline std::string displayCell(std::string s) {
  s = clean(s);
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size() &&
        (s[i + 1] == '|' || s[i + 1] == '\\'))
      ++i;
    out += s[i];
  }
  return out;
}
inline bool isHeader(const Strings &f) {
  return (f.size() == 5 || (f.size() == 6 && key(f[5]) == "STATUS")) &&
         (key(f[0]) == "TERM" || key(f[0]) == "COURSETERM") &&
         key(f[1]) == "COURSE" && key(f[2]) == "UNITS" &&
         key(f[3]) == "GRADE" &&
         (key(f[4]) == "TITLE" || key(f[4]) == "TITLEORSOURCE");
}
inline Strings historyCells(const std::string &text) {
  if (text.find('\t') != std::string::npos && !text.empty() && text.front() != '|') {
    auto cells = fields(text, '\t');
    // A copied header sometimes has a pipe between its first two labels.
    auto first = markdownCells(cells.front());
    if (first.size() == 2 && (key(first[0]) == "COURSETERM" || key(first[0]) == "TERM")
        && key(first[1]) == "COURSE") {
      cells.erase(cells.begin());
      cells.insert(cells.begin(), first.begin(), first.end());
    }
    return cells;
  }
  return markdownCells(text);
}
inline History parseTable(const std::string &raw) {
  History h;
  std::istringstream in(raw);
  std::string line;
  int lineNo = 0;
  static const std::regex rule(":?-{3,}:?");
  static const std::set<std::string> noCredit = {"F",  "W",  "WU", "I", "IC",
                                                 "NC", "NP", "AU", "RD"};
  while (std::getline(in, line)) {
    ++lineNo;
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    auto s = trim(line);
    if (s.empty() || s == "\x60\x60\x60" || s == "\x60\x60\x60markdown")
      continue;
    if (!h.header && s.find('|') == std::string::npos) {
      const auto pos = s.find(':');
      if (pos != std::string::npos) {
        auto label = key(s.substr(0, pos)), value = trim(s.substr(pos + 1));
        if (label == "PROGRAM" || label == "CATALOGYEAR") {
          if (label == "CATALOGYEAR")
            h.year = value;
          else {
            const auto code = key(value);
            h.program = code == "STATS" ||
                                (code.find("STATISTICS") != std::string::npos &&
                                 code.find("DATASCIENCE") != std::string::npos)
                            ? "stats"
                        : code == "CS" || code.find("COMPUTERSCIENCE") !=
                                              std::string::npos
                            ? "cs"
                            : value;
          }
          h.notices.push_back("Line " + std::to_string(lineNo) +
                              " metadata: " + s);
          continue;
        }
      }
    }
    Row r;
    r.line = lineNo;
    r.raw = line;
    static const std::regex lineLabel(R"(^\[Line +[0-9]+\] *)", std::regex::icase);
    s = std::regex_replace(s, lineLabel, "");
    // Markdown hard breaks sometimes survive a copy from a formatted message.
    if (!s.empty() && s.back() == '\\' && s.find('|') != std::string::npos &&
        (s.size() == 1 || s[s.size() - 2] != '\\'))
      s = trim(s.substr(0, s.size() - 1));
    r.original = historyCells(s);
    for (const auto &c : r.original)
      r.values.push_back(displayCell(c));
    const auto &f = r.values;
    if (isHeader(f)) {
      h.header = true;
      continue;
    }
    if ((f.size() == 5 || f.size() == 6) &&
        ((key(f[0]) == "COURSELIST" &&
          std::all_of(f.begin() + 1, f.end(),
                      [](const auto &a) { return a.empty(); })) ||
         std::all_of(f.begin(), f.end(),
                     [&](const auto &a) { return std::regex_match(a, rule); })))
      continue;
    if (f.size() != 5 && f.size() != 6) {
      r.warnings.push_back(
          "Expected Term, Course, Units, Grade and Title or source. Status is optional.");
      h.rows.push_back(r);
      continue;
    }
    r.term = termOf(f[0]);
    r.course = key(f[1]);
    r.units = unitsOf(f[2]);
    r.grade = key(f[3]);
    r.ip = r.grade == "IP";
    r.status = r.ip ? "In Progress Course" : "Complete Course";
    if (r.values.size() == 5)
      r.values.emplace_back();
    r.values[5] = r.grade.empty() ? "" : r.status;
    if (r.term < 0)
      r.warnings.push_back("Invalid term. Use FA26, SP27, SU26 or WI26.");
    if (r.course.empty())
      r.warnings.push_back("Course ID is missing.");
    if (r.units < 0)
      r.warnings.push_back("Invalid units. Use a nonnegative number with up to "
                           "two decimal places.");
    if (f[4].empty())
      r.warnings.push_back("Title or source is missing.");
    auto title = upper(f[4]);
    if (title.rfind("AP ", 0) == 0 || title.rfind("AP:", 0) == 0 ||
        title.rfind("ADVANCED PLACEMENT", 0) == 0)
      r.kind = "AP";
    else if (title.rfind("SDSU:", 0) == 0 || title.rfind("SDSU :", 0) == 0)
      r.kind = "SDSU";
    else if (title.find(':') != std::string::npos ||
             title.rfind("TRANSFER", 0) == 0)
      r.kind = "Transfer";
    else
      r.kind = "SDSU";
    if (!r.ip && !earned(r.grade) && !noCredit.count(r.grade)) {
      r.warnings.push_back("Missing or unrecognized grade. Use IP for an in-progress course.");
      r.values[5].clear();
    }
    r.valid = r.warnings.empty();
    if (r.kind == "SDSU" || r.kind == "Transfer")
      r.warnings.push_back("Origin inferred from title/source. Correct with an "
                           "SDSU:, Transfer: or AP: prefix if needed.");
    h.rows.push_back(std::move(r));
  }
  if (!h.hasTable())
    h.notices.push_back("Paste a course row, or paste just the column headings to start with an empty history.");
  return h;
}
} // namespace degree

#include "audit.hpp"
