#pragma once
namespace degree {
inline int interactive(const fs::path &folder, std::istream &in,
                       std::ostream &out) {
  Catalog c(folder);
  auto ask = [&](const std::string &label) {
    out << label << "\n";
    std::string v;
    std::getline(in, v);
    return trim(v);
  };
  while (in.good()) {
    out << "Paste a full degree audit or the five-column tab-separated or Markdown course list (grade IP means in progress). End it with .end on its "
           "own line.\n";
    std::ostringstream raw;
    std::string line;
    while (std::getline(in, line) && line != ".end")
      raw << line << '\n';
    if (!in.good())
      return 0;
    auto h = parseHistory(raw.str());
    Settings selection;
    selection["program"] = ask("Program (stats or cs)");
    selection["year"] = ask("Catalog year");
    selection["entry"] = ask("SDSU entry term (blank to propose)");
    selection["cap"] = ask("Term unit cap (blank for 15)");
    if (selection["cap"].empty())
      selection["cap"] = "15";
    selection["assume"] = ask("Verified eligibility, comma-separated if "
                              "applicable: CALCPLACE, WRITEPLACE, FOWLER");
    selection["choices"] =
        ask("Preferred database, language and up to two elective IDs "
            "(comma-separated; blank for automatic)");
    Options opt;
    try {
      opt = options(selection, h);
    } catch (const std::exception &e) {
      out << e.what() << "\n";
      continue;
    }
    out << nameProgram(opt.program) << " | Catalog " << opt.year
        << " | Proposed/reviewed entry " << termCode(opt.entry)
        << " | First open term " << termCode(opt.first) << " | Cap "
        << unitText(opt.cap) << "\n"
        << "Term | Course | Units | Grade | Title or source | Status\n";
    int ip = 0, finished = 0;
    bool valid = h.hasTable();
    for (const auto &row : h.rows) {
      out << (row.values.size() == 6 ? join(row.values, " | ") : row.raw)
          << "\n";
      if (row.valid) {
        if (row.ip)
          ip += row.units;
        else
          finished += row.units;
      } else
        valid = false;
    }
    for (const auto &w : h.notices)
      out << w << "\n";
    for (const auto &row : h.rows) {
      out << "Line " << row.line << " [" << row.kind << ", "
          << (row.ip                               ? "in progress"
              : earned(row.grade) && row.units > 0 ? "credit reported"
                                                   : "no credit")
          << "] " << row.raw << "\n";
      for (const auto &w : row.warnings)
        out << "  " << w << "\n";
      if (row.valid && !c.courses.count(c.canonical(row.course)))
        out << "  Unresolved course mapping.\n";
    }
    out << h.rows.size() << " rows | Finished attempt units "
        << unitText(finished) << " | IP " << unitText(ip)
        << " | Modeled earned units "
        << unitText(credits(c, posted(c, h, false), 99999).units) << "\n";
    const bool supported = opt.program == c.policy.at("program") &&
                           opt.year == c.policy.at("catalog");
    if (!supported)
      out << "Degree rules unavailable for this program or catalog year.\n";
    out << "Is this course history accurate?\n";
    auto response = ask("Confirm and generate plan / Edit history / Cancel");
    if (response == "Cancel" || !in.good())
      return 0;
    if (response == "Confirm and generate plan" && valid && h.audit) {
      for (const auto &group:h.auditOrder) {
        out << group << "\n";
        for (const auto &item:h.auditSections.at(group)) out << "  " << item << "\n";
      }
      if (!supported) return 0;
    }
    if (response != "Confirm and generate plan" || !valid || !supported)
      continue;
    auto rules = h.audit ? auditCatalog(c,h) : c;
    auto plan = schedule(rules, opt, h);
    out << "Earliest conditional completion found: "
        << (plan.finish < 0 ? "unresolved" : termName(plan.finish)) << "\n";
    bool printedExternal = false;
    for (const auto &row : h.rows) {
      if (!externalAttempt(row)) continue;
      if (!printedExternal) out << "Transfer coursework and AP awards\n";
      printedExternal = true;
      out << "  " << termName(row.term) << " | " << row.values[1] << " | "
          << row.kind << " | " << row.values[4] << " | " << row.grade << " | "
          << unitText(row.units) << " units\n";
    }
    for (const auto &term : plan.terms) {
      out << termName(term.term) << " (" << unitText(term.load) << " units)\n";
      for (const auto &item : term.items)
        out << "  " << c.label(item.id) << " | " << item.title << " | "
            << unitText(item.units) << " | " << item.kind << " | " << item.offer
            << (item.required ? " | Required for major" : "") << "\n";
    }
    for (const auto &x : plan.unmet)
      out << x.first << ": " << x.second << "\n";
    for (const auto &x : plan.checks)
      out << x << "\n";
    out << "Conditional on passing grades, future offerings, adviser-approved "
           "electives, GPA, residence and the official degree evaluation.\n";
    return 0;
  }
  return 0;
}
} // namespace degree
