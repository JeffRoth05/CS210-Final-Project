// Typed requirement leaves can exchange their example course; choice groups
// can exchange siblings. Independently replay the proposed semester afterwards.
inline std::set<std::string> replacementPool(const Catalog &c,const Item &item) {
  std::set<std::string> pool;
  if(item.required || (item.kind!="Planned" && item.kind!="Elective reservation"))return pool;
  if(item.kind=="Elective reservation" || item.note=="Selected for open elective credit") {
    for(const auto &id:c.order)
      if(!c.required.count(id) && (item.id.rfind("FLEXU",0)!=0 || upperCourse(id)))pool.insert(id);
  } else {
    for(const auto &[leaf,ids]:c.swapGroups)
      if(c.nodes.at(leaf).target==item.id && c.nodes.at(leaf).mode=="COURSE")
        pool.insert(ids.begin(),ids.end());
    for(const auto &[id,node]:c.nodes) {
      if(node.mode!="ANY" && node.mode!="CHOOSE")continue;
      bool member=false;
      for(const auto &child:node.children)
        if(c.nodes.at(child).target==item.id)member=true;
      if(member)for(const auto &child:node.children){
        const auto &leaf=c.nodes.at(child);
        if(leaf.mode=="COURSE" && !leaf.target.empty())pool.insert(leaf.target);
      }
    }
  }
  pool.erase(item.id);
  return pool;
}
inline bool tryReplacement(Catalog &c,Result &p,const History &h,const Options &o,
                           size_t semester,size_t position,const std::string &id) {
  auto &sem=p.terms.at(semester);
  auto &item=sem.items.at(position);
  const auto old=item.id;
  const auto &rule=c.courses.at(id);
  const auto offer=c.offering(id,sem.term);
  if(rule.units!=item.units || offer.label=="Unknown" || p.ledger.count(id))return false;
  for(const auto &[leaf,ids]:c.swapGroups)
    if(c.nodes.at(leaf).target==old && ids.count(id))c.nodes.at(leaf).target=id;
  const auto original=p.ledger;
  const auto checks=p.checks;
  const bool open=item.kind=="Elective reservation" || item.note=="Selected for open elective credit";
  item={id,rule.title,"Planned",describe(c,o,original,rule,sem.term),
        open?"Selected for open elective credit":offer.note,offer.url,offer.label,rule.units,false};
  p.when.erase(old);p.when[id]=sem.term;
  p.checks.clear(); validate(c,o,h,p);
  if(p.checks!=checks)return false;
  const auto before=credits(c,original,99999), after=credits(c,p.ledger,99999);
  if(after.units < before.units ||
     after.upper < std::min(before.upper,c.floor("upper_units")) ||
     after.resMajor < std::min(before.resMajor,c.floor("residence_major_upper")))return false;
  for(auto &term:p.terms)
    for(auto &course:term.items)
      if(course.kind=="Planned")course.proof=describe(c,o,p.ledger,c.courses.at(course.id),term.term);
  if(p.finish>=0 && (!satisfied(c,p.ledger,c.root,p.finish) || !reachesFloors(c,credits(c,p.ledger,p.finish))))return false;
  return true;
}
