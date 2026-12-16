// Apply a single confirmed evaluation to a private copy of the planning rules.
inline Catalog auditCatalog(const Catalog &base,const History &h) {
  Catalog c=base;
  for(const auto &r:h.rows) {
    const auto id=c.canonical(r.course);
    if(!r.valid || r.units<=0 || c.courses.count(id)) continue;
    CourseRule course;
    course.id=id; course.label=r.values[1]; course.title=r.values[4];
    course.units=r.units; course.minimum="PASS";
    course.hint=1; c.reach[id]=0;
    c.courses.emplace(id,std::move(course));
  }
  const Settings codes={{"1A.","comm_RWS100"},{"1B.","comm_RWS200"},{"1C.","comm_COMM103"},
    {"2.","quant_MATH150"},{"3A.","arts_MUSIC151"},{"3B.","arts_PHIL101"},
    {"5A.","sci_ASTR101"},{"5B.","sci_BIOL100"},{"5C.","sci_ASTR109"}};
  for(const auto &use:h.applications) {
    const auto &section=use[0], &sub=use[1], &id=use[2];
    if(!c.courses.count(id)) continue;
    auto picked=std::find_if(h.rows.begin(),h.rows.end(),[&](const Row &r){
      return r.valid && r.course==id && termCode(r.term)==use[3] &&
             (r.ip || earned(r.grade)) && r.units>=c.courses.at(id).units;
    });
    if(picked==h.rows.end()) continue;
    std::string leaf;
    for(const auto &[prefix,node]:codes)
      if(sub.rfind(prefix,0)==0 && section.rfind(prefix.substr(0,1)+".",0)==0) leaf=node;
    if(section.rfind("UD 2/5.",0)==0) leaf="explore_ASTR310";
    if(section.rfind("UD 3.",0)==0) leaf="explore_HUM411";
    if(section.rfind("UD 4.",0)==0) leaf="explore_GEOG324";
    if(section=="ETHNIC STUDIES" || section=="6. ETHNIC STUDIES") leaf="ethnic_AFRAS170A";
    if(!leaf.empty()) { auto &n=c.nodes.at(leaf); n.target=id; n.mode="APPLIED"; }
    if(sub.rfind("1A.",0)==0 && id=="RWS100" && picked->kind=="AP" && picked->grade=="CR")
      c.approvedExams.emplace(key(picked->values[4]),id);
    if(section=="AMERICAN INSTITUTIONS REQUIREMENT" && id=="HIST110" && !picked->ip &&
       picked->kind!="AP") {
      const auto &detail=h.auditSections.at(section);
      if(std::find(detail.begin(),detail.end(),"California State and Local Government")!=detail.end() &&
         std::none_of(detail.begin(),detail.end(),[](const auto &s){return s.find("NEEDS:")!=std::string::npos;}))
        c.nodes.at("caHIST110").mode="APPLIED";
    }
    if(section=="4. SOCIAL AND BEHAVIORAL SCIENCES") {
      auto &group=c.nodes.at("social");
      const auto child="applied_social_"+id;
      if(!c.nodes.count(child)){
        c.nodes.emplace(child,Node{child,"APPLIED",id,id,0,{}});
        group.children.push_back(child);
      }
    }
  }
  auto &social=c.nodes.at("social");
  Strings used;
  for(const auto &id:social.children) if(id.rfind("applied_social_",0)==0) used.push_back(id);
  if(used.size()>=2){social.mode="ALL";social.children=used;}
  else social.children.erase(std::remove_if(social.children.begin(),social.children.end(),
    [](const auto &id){return id.rfind("applied_social_",0)==0;}),social.children.end());
  auto exceptions=h.auditSections.find("Approved program exceptions");
  if(exceptions!=h.auditSections.end() && c.courses.count("COMPE160"))
    for(const auto &text:exceptions->second)
      if(key(text).find("COMPE160TOFULFILLCS150&150LINPREP")!=std::string::npos) {
        for(const auto &leaf:{"prep_CS150","prep_CS150L"})c.nodes.at(leaf).target="COMPE160";
        // Use the substitution conditionally; enrollment approval is a separate check.
        for(auto &[id,course]:c.courses)
          for(auto &group:course.prior)
            if(std::find(group.begin(),group.end(),"CS150")!=group.end()) group.push_back("COMPE160");
      }
  return c;
}
