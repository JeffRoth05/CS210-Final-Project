#pragma once
namespace degree {
// A degree evaluation repeats enrollments under every applicable requirement.
// Only its coursework roster and final IP roster supply academic attempts.
inline History parseHistory(const std::string &raw) {
  if (raw.find("ACADEMIC COURSEWORK") == std::string::npos &&
      !(raw.find("Audit Result") != std::string::npos && raw.find("Requirement:") != std::string::npos))
    return parseTable(raw);
  History h;
  h.audit = true;
  Strings lines = fields(raw, '\n');
  std::string section, sub, area, examException;
  bool roster = false, progress = false, exceptions = false, inDetails = false;
  bool selectNext = false, appendix = false;
  int catalogContext = 0;
  auto record = [&](const std::string &group, const std::string &detail) {
    if (group.empty() || detail.empty()) return;
    auto &items = h.auditSections[group];
    if (items.empty()) h.auditOrder.push_back(group);
    if (std::find(items.begin(),items.end(),detail)==items.end()) items.push_back(detail);
  };
  static const std::regex course(R"(^(WI|SP|SU|FA)([0-9]{2,4})\s+(.+?)\s+([0-9]+(?:\.[0-9]+)?)\s+([A-Za-z]+[+-]?)(?:\s+(.*))?$)");
  static const std::regex termStart(R"(^(WI|SP|SU|FA)[0-9]{2,4}\s)");
  static const std::regex spaces(R"(\s+)");
  for (size_t i=0;i<lines.size();++i) {
    auto s=trim(lines[i]);
    if(s.empty()) continue;
    for (size_t pos=0;(pos=s.find("&amp;",pos))!=std::string::npos;++pos) s.replace(pos,5,"&");
    auto u=upper(s);
    if (s=="--- ADDED COURSES ---") { appendix=true; continue; }
    if (appendix) {
      auto extra=parseTable(s);
      for(auto &r:extra.rows){r.line=static_cast<int>(i+1);h.rows.push_back(std::move(r));}
      continue;
    }
    if (u.find("EXCEPTIONS TO ACADEMIC PROGRAM")!=std::string::npos) {
      exceptions=u.find("END OF")==std::string::npos;
      if(!exceptions){record("Approved program exceptions",examException);examException.clear();}
      continue;
    }
    if(exceptions){if(!examException.empty())examException+=" ";examException+=s;continue;}
    if (s.rfind("Requirement:",0)==0 || s.find("***") == 0) {
      inDetails=true;
      if (s.rfind("Requirement:",0)==0) s=trim(s.substr(12));
      auto begin=s.find_first_not_of("* "),end=s.find_last_not_of("* ");
      section=begin==std::string::npos?"":s.substr(begin,end-begin+1);
      if (section.find("END OF ANALYSIS")!=std::string::npos) section.clear();
      sub.clear(); area.clear(); selectNext=false;
      roster=upper(section)=="ACADEMIC COURSEWORK";progress=false;
      if(section=="GENERAL EDUCATION REQUIREMENTS") catalogContext=1;
      if(section=="MAJOR REQUIREMENTS") catalogContext=2;
      continue;
    }
    if(!inDetails && u.find("STATISTICS")!=std::string::npos && u.find("DATA SCIENCE")!=std::string::npos) h.program="stats";
    if(!inDetails && u.find("COMPUTER SCIENCE")!=std::string::npos) h.program="cs";
    if(u.rfind("CATALOG YEAR",0)==0) {
      auto year=trim(s.substr(12));
      if(year.empty() && i+1<lines.size()) year=trim(lines[i+1]);
      if(year.size()==4 && year.find_first_not_of("0123456789")==std::string::npos) {
        if(!inDetails || catalogContext==2) h.year=year;
        if(inDetails && catalogContext==1) record("General education catalog",year);
      }
      continue;
    }
    if(!inDetails || section.empty() || section.find("LEGAL NAME")!=std::string::npos ||
       section=="LEGEND" || section=="DISCLAIMER" || section=="DEGREE EVALUATION") continue;
    if(u.find("IN PROGRESS COURSES HAVE BEEN INCLUDED")==0) {progress=true;roster=false;continue;}
    if(u=="SDSU CUMULATIVE TOTALS" || u=="TRANSFER CUMULATIVE TOTALS" || u=="TOTAL UNITS EARNED") {
      roster=false;area=s;continue;
    }
    std::smatch m;
    if(std::regex_match(s,m,course)) {
      const auto number=i+1;
      auto term=m[1].str()+m[2].str(), id=trim(m[3]), grade=upper(m[5]), flags=trim(m[6]);
      std::string title;
      if(i+1<lines.size()) {
        auto next=trim(lines[i+1]);
        if(!next.empty() && !std::regex_search(next,termStart) && next.rfind("Requirement:",0)!=0 &&
           next.find("***")==std::string::npos && next.find("TOTALS")==std::string::npos && next.find("NEEDS:")!=0)
          {title=next;++i;}
      }
      if(roster || progress) {
        auto one=parseTable(term+"\t"+id+"\t"+m[4].str()+"\t"+(grade=="FP"?"IP":grade)+"\t"+title);
        if(!one.rows.empty()){
          auto r=one.rows.front();r.line=static_cast<int>(number);r.raw=s+" "+title;
          if(!flags.empty())r.warnings.push_back("Audit notation: "+flags);
          if(grade=="FP")r.warnings.push_back("Audit FP means future in progress.");
          if(progress && std::any_of(h.rows.begin(),h.rows.end(),[&](const Row &a){return a.ip && a.term==r.term && a.course==r.course && a.units==r.units && a.values[4]==title;})) continue;
          h.rows.push_back(std::move(r));
        }
      } else if(section!="ACADEMIC COURSEWORK") {
        h.applications.push_back({section,sub,key(id),term});
        record(section,(sub.empty()?"":sub+" — ")+id+" · "+term+" · "+grade+" · "+m[4].str()+" units");
      }
      continue;
    }
    if((roster || progress) && std::regex_search(s,termStart)){
      Row r;r.line=static_cast<int>(i+1);r.raw=s;r.warnings.push_back("Unrecognized audit course line.");h.rows.push_back(r);continue;
    }
    if(roster || progress) continue;
    if(section=="AMERICAN INSTITUTIONS REQUIREMENT" && u=="CALIFORNIA STATE AND LOCAL GOVERNMENT")
      record(section,s);
    s=std::regex_replace(s,spaces," ");
    if(selectNext){record(section,"Select from: "+s);selectNext=false;continue;}
    if(u.rfind("SELECT FROM:",0)==0){selectNext=trim(s.substr(12)).empty();if(!selectNext)record(section,s);continue;}
    if(u.rfind("MINIMUM ",0)==0 || u.rfind("MAXIMUM ",0)==0 ||
       u=="MAJOR UNITS:" || u=="MAJOR GPA:" || u=="REQUIRED COURSES" ||
       u=="REQUIRED ELECTIVE" || u=="ELECTIVES" || u=="EXCESS ELECTIVES" ||
       (s.size()>2 && std::isdigit(static_cast<unsigned char>(s[0])) && (s[1]=='.'||s[2]=='.'))) {
      sub=s; area=s;continue;
    }
    if(u.find("NEEDS:")==0 || u.find("UNITS EARNED")!=std::string::npos ||
       u.find("IP =")==0 || (u.find("GPA")!=std::string::npos && std::isdigit(static_cast<unsigned char>(s[0])))) {
      record(section=="ACADEMIC COURSEWORK"?area:section,(section=="ACADEMIC COURSEWORK" || area.empty()?"":area+" — ")+s);
    } else if(u=="PREMAJOR" || u.find("ASSESSMENT SATISFIED")!=std::string::npos) record(section,s);
  }
  if(!examException.empty()) record("Approved program exceptions",examException);
  if(h.rows.empty())h.notices.push_back("No coursework roster was read. Expand all audit sections and paste the complete evaluation.");
  return h;
}
inline std::string auditJson(const History &h) {
  std::string result="[";
  for(const auto &name:h.auditOrder){
    if(result.size()>1)result+=",";
    result+="{\"name\":"+quote(name)+",\"details\":"+array(h.auditSections.at(name))+"}";
  }
  return result+"]";
}
}
