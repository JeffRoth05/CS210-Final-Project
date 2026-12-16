#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <map>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <tuple>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

std::string trim(std::string s) {
    const auto a=s.find_first_not_of(" \t\r\n"), b=s.find_last_not_of(" \t\r\n");
    return a==std::string::npos ? "" : s.substr(a,b-a+1);
}
std::string upper(std::string s) {
    s=trim(s); std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
    return s;
}

// Handles quoted CSV fields and escaped double quotes.
std::vector<std::string> csvRow(const std::string& line) {
    std::vector<std::string> fields; std::string field; bool quoted=false;
    for(size_t i=0;i<line.size();++i) {
        const char c=line[i];
        if(c=='"') {
            if(quoted && i+1<line.size() && line[i+1]=='"') { field+='"'; ++i; }
            else quoted=!quoted;
        } else if(c==',' && !quoted) { fields.push_back(trim(field)); field.clear(); }
        else field+=c;
    }
    fields.push_back(trim(field)); return fields;
}
std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> out; std::stringstream in(s); std::string part;
    while(std::getline(in,part,d)) if(!trim(part).empty()) out.push_back(trim(part));
    return out;
}
std::string jsonEscape(const std::string& value) {
    std::ostringstream out;
    for(unsigned char c:value) {
        switch(c) {
            case '"': out<<"\\\""; break;
            case '\\': out<<"\\\\"; break;
            case '\b': out<<"\\b"; break;
            case '\f': out<<"\\f"; break;
            case '\n': out<<"\\n"; break;
            case '\r': out<<"\\r"; break;
            case '\t': out<<"\\t"; break;
            default: if(c<0x20) out<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<int>(c)<<std::dec<<std::setfill(' '); else out<<static_cast<char>(c);
        }
    }
    return out.str();
}

struct Attempt { std::string term, grade; };
struct Course {
    std::string id, title, minimumGrade;
    int units{};
    std::vector<std::string> prerequisites, offerings;
};
struct Requirement {
    std::string id, parent, label, mode, courseId;
    int requiredCount{};
    std::vector<std::unique_ptr<Requirement>> children;
};
struct PlannedCourse { std::string id; int units{}; };
struct PlannedTerm { std::string season; int year{}, units{}; std::vector<PlannedCourse> courses; };
struct PlanResult { std::vector<PlannedTerm> terms; std::vector<std::pair<std::string,std::string>> unscheduled; };

class Planner {
public:
    bool loadCatalog(const std::string& path) {
        std::ifstream in(path); if(!in) { errors.push_back("Cannot open catalog: "+path); return false; }
        std::string line; std::getline(in,line); size_t row=1;
        while(std::getline(in,line)) {
            ++row; if(trim(line).empty()||trim(line).front()=='#') continue;
            auto f=csvRow(line);
            if(f.size()<6) { errors.push_back("Catalog row "+std::to_string(row)+" needs 6 fields."); continue; }
            try {
                Course c; c.id=upper(f[0]); c.title=f[1]; c.units=std::stoi(f[2]);
                c.prerequisites=f[3]=="-"?std::vector<std::string>{}:split(f[3],'|');
                for(auto& p:c.prerequisites) p=upper(p);
                c.offerings=split(upper(f[4]),'|'); c.minimumGrade=upper(f[5]);
                if(c.id.empty()||c.title.empty()||c.units<=0) throw std::runtime_error("invalid course fields");
                if(c.offerings.empty()) throw std::runtime_error("no terms listed");
                if(c.minimumGrade.empty()) c.minimumGrade="D-";
                for(const auto& term:c.offerings)
                    if(term!="FALL"&&term!="SPRING"&&term!="BOTH") throw std::runtime_error("offered_terms must use FALL, SPRING, or BOTH");
                if(!validGrade(c.minimumGrade)) throw std::runtime_error("unknown minimum grade "+c.minimumGrade);
                if(courses.count(c.id)) throw std::runtime_error("duplicate course ID "+c.id);
                courses.emplace(c.id,std::move(c));
            } catch(const std::exception& e) { errors.push_back("Catalog row "+std::to_string(row)+": "+e.what()); }
        }
        for(const auto& [id,c]:courses) for(const auto& p:c.prerequisites) {
            if(!courses.count(p)) warnings.push_back(id+" references missing prerequisite "+p);
            else graph[p].push_back(id); // Directed edge prerequisite -> dependent.
        }
        buildTopologicalOrder();
        return !courses.empty();
    }
    bool loadHistory(const std::string& path) {
        std::ifstream in(path); if(!in) { errors.push_back("Cannot open history: "+path); return false; }
        std::ostringstream contents; contents<<in.rdbuf();
        if(!loadHistoryText(contents.str())) { errors.push_back("History must have course_id,term,grade columns."); return false; }
        return true;
    }
    bool loadHistoryText(const std::string& csv) {
        std::istringstream in(csv); std::string line;
        if(!std::getline(in,line)) return false;
        const auto header=csvRow(line);
        if(header.size()<3||upper(header[0])!="COURSE_ID"||upper(header[1])!="TERM"||upper(header[2])!="GRADE") return false;
        std::unordered_map<std::string,std::vector<Attempt>> nextAttempts;
        std::vector<std::string> nextUnknown;
        std::vector<std::pair<std::string,Attempt>> nextHistoryRows;
        size_t row=1;
        while(std::getline(in,line)) {
            ++row; if(trim(line).empty()||trim(line).front()=='#') continue;
            auto f=csvRow(line);
            if(f.size()<3||f[0].empty()||f[1].empty()||f[2].empty()) return false;
            const auto id=upper(f[0]);
            if(!courses.count(id)) { nextUnknown.push_back("row "+std::to_string(row)+": "+id); continue; }
            Attempt attempt{f[1],upper(f[2])};
            nextAttempts[id].push_back(attempt);nextHistoryRows.push_back({id,std::move(attempt)});
        }
        attempts=std::move(nextAttempts); unknownHistory=std::move(nextUnknown);historyRows=std::move(nextHistoryRows);
        return true;
    }
    size_t historyAttemptCount() const { return historyRows.size(); }
    size_t unmatchedHistoryCount() const { return unknownHistory.size(); }
    bool loadRequirements(const std::string& path) {
        std::ifstream in(path); if(!in) { errors.push_back("Cannot open requirements: "+path); return false; }
        std::string line; std::getline(in,line); size_t row=1;
        while(std::getline(in,line)) {
            ++row; if(trim(line).empty()||trim(line).front()=='#') continue;
            auto f=csvRow(line);
            if(f.size()<6) { errors.push_back("Requirements row "+std::to_string(row)+" needs 6 fields."); continue; }
            Requirement n; n.id=trim(f[0]); n.parent=trim(f[1]); n.label=trim(f[2]); n.mode=upper(f[3]);
            n.courseId=upper(f[5]);
            try { n.requiredCount=f[4].empty()?0:std::stoi(f[4]); }
            catch(...) { errors.push_back("Requirements row "+std::to_string(row)+" has invalid required_count."); continue; }
            if(n.id.empty()||requirementRows.count(n.id)) { errors.push_back("Requirements row "+std::to_string(row)+" has blank or duplicate node ID."); continue; }
            if(n.courseId.empty() && n.mode!="ALL" && n.mode!="ANY" && n.mode!="COUNT") {
                errors.push_back("Requirements row "+std::to_string(row)+" mode must be ALL, ANY, or COUNT."); continue;
            }
            if(n.courseId.empty() && n.mode=="COUNT" && n.requiredCount<1) {
                errors.push_back("Requirements row "+std::to_string(row)+" COUNT mode requires required_count >= 1."); continue;
            }
            requirementOrder.push_back(n.id);
            requirementRows.emplace(n.id,std::move(n));
        }
        for(const auto& [id,n]:requirementRows) {
            if(n.parent.empty()) { if(rootId.empty()) rootId=id; else errors.push_back("Multiple root requirement nodes."); }
            else if(!requirementRows.count(n.parent)) errors.push_back("Requirement "+id+" has missing parent "+n.parent);
        }
        if(rootId.empty()) { errors.push_back("Requirements file has no root node."); return false; }
        std::unordered_set<std::string> visiting, visited;
        root=buildRequirement(rootId,visiting,visited);
        if(!root) errors.push_back("Could not build requirement tree; check for cycles or disconnected nodes.");
        for(const auto& [id,n]:requirementRows) if(!visited.count(id)) errors.push_back("Requirement node "+id+" is disconnected from root.");
        return root!=nullptr;
    }
    void reportDataIssues() const {
        for(const auto& e:errors) std::cerr<<"ERROR: "<<e<<"\n";
        for(const auto& w:warnings) std::cerr<<"WARNING: "<<w<<"\n";
        for(const auto& u:unknownHistory) std::cerr<<"UNMATCHED HISTORY: "<<u<<"\n";
    }
    void audit() const {
        std::cout<<"\nDEGREE AUDIT — "<<(root?root->label:"requirements unavailable")<<"\n";
        if(!root) return;
        auditNode(*root,0);
        std::cout<<"Unmatched history rows: "<<unknownHistory.size()<<"\n";
    }
    std::string catalogJson() const {
        std::vector<std::string> ids; for(const auto& [id,c]:courses) ids.push_back(id); std::sort(ids.begin(),ids.end());
        std::ostringstream out; out<<"[";
        for(size_t i=0;i<ids.size();++i) {
            const auto& c=courses.at(ids[i]); if(i) out<<",";
            out<<"{\"id\":\""<<jsonEscape(c.id)<<"\",\"title\":\""<<jsonEscape(c.title)
               <<"\",\"units\":"<<c.units<<",\"minimumGrade\":\""<<jsonEscape(c.minimumGrade)
               <<"\",\"complete\":"<<(isComplete(c.id)?"true":"false")<<",\"prerequisites\":[";
            for(size_t j=0;j<c.prerequisites.size();++j) { if(j) out<<","; out<<"\""<<jsonEscape(c.prerequisites[j])<<"\""; }
            out<<"],\"offerings\":[";
            for(size_t j=0;j<c.offerings.size();++j) { if(j) out<<","; out<<"\""<<jsonEscape(c.offerings[j])<<"\""; }
            out<<"]}";
        }
        out<<"]"; return out.str();
    }
    std::string requirementsJson() const {
        if(!root) return "null";
        std::ostringstream out; requirementJsonNode(*root,out); return out.str();
    }
    std::string auditJson() const {
        std::ostringstream out; out<<"{\"tree\":"<<requirementsJson()<<",\"unmatchedHistory\":[";
        for(size_t i=0;i<unknownHistory.size();++i) { if(i) out<<","; out<<"\""<<jsonEscape(unknownHistory[i])<<"\""; }
        out<<"]}"; return out.str();
    }
    std::string historyJson() const {
        std::ostringstream out; out<<"[";
        for(size_t i=0;i<historyRows.size();++i) {
            const auto& id=historyRows[i].first;const auto& attempt=historyRows[i].second;
            if(i) out<<",";
            out<<"{\"id\":\""<<jsonEscape(id)<<"\",\"term\":\""<<jsonEscape(attempt.term)
               <<"\",\"grade\":\""<<jsonEscape(attempt.grade)<<"\",\"complete\":"
               <<(meetsMinimum(attempt.grade,courses.at(id).minimumGrade)?"true":"false")<<"}";
        }
        out<<"]"; return out.str();
    }
    PlanResult buildPlan(int startYear,int unitCap,int terms) const {
        PlanResult result;
        if(!root) return result;
        std::unordered_set<std::string> targets;
        collectSelectedRequirements(*root,targets);
        // Include any missing prerequisites needed by the selected requirements.
        std::queue<std::string> closure; for(const auto& id:targets) closure.push(id);
        while(!closure.empty()) {
            const auto id=closure.front(); closure.pop(); auto it=courses.find(id); if(it==courses.end()) continue;
            for(const auto& p:it->second.prerequisites) if(!isComplete(p)&&targets.insert(p).second) closure.push(p);
        }
        std::vector<std::string> pending;
        for(const auto& id:targets) if(!isComplete(id)) pending.push_back(id);
        std::sort(pending.begin(),pending.end(),[&](const auto& a,const auto& b){
            const auto ai=topoIndex.at(a), bi=topoIndex.at(b);
            return ai==bi ? a<b : ai<bi;
        });

        std::unordered_set<std::string> completed;
        for(const auto& [id,rows]:attempts) if(isComplete(id)) completed.insert(id);
        std::queue<std::string> queue; for(const auto& id:pending) queue.push(id);
        for(int t=0;t<terms;++t) {
            const bool fall=t%2==0; const int year=startYear+(t+1)/2; int units=0;
            std::vector<std::string> placed,deferred; const size_t count=queue.size();
            for(size_t i=0;i<count;++i) {
                auto id=queue.front(); queue.pop(); auto ci=courses.find(id);
                if(ci==courses.end()) { deferred.push_back(id); continue; }
                const auto& c=ci->second;
                bool prereqs=true; for(const auto& p:c.prerequisites) if(!completed.count(p)) prereqs=false;
                const std::string term=fall?"FALL":"SPRING";
                bool offered=std::find(c.offerings.begin(),c.offerings.end(),"BOTH")!=c.offerings.end() ||
                    std::find(c.offerings.begin(),c.offerings.end(),term)!=c.offerings.end();
                if(prereqs&&offered&&units+c.units<=unitCap) { placed.push_back(id); units+=c.units; }
                else deferred.push_back(id);
            }
            for(const auto& id:placed) completed.insert(id);
            for(const auto& id:deferred) queue.push(id);
            PlannedTerm term; term.season=fall?"Fall":"Spring"; term.year=year; term.units=units;
            for(const auto& id:placed) term.courses.push_back({id,courses.at(id).units});
            result.terms.push_back(std::move(term));
        }
        std::unordered_set<std::string> seen;
        while(!queue.empty()) {
            auto id=queue.front(); queue.pop(); if(!seen.insert(id).second) continue;
            result.unscheduled.push_back({id,blocker(id,completed,unitCap)});
        }
        return result;
    }
    std::string planJson(int startYear,int unitCap,int terms) const {
        const auto plan=buildPlan(startYear,unitCap,terms); std::ostringstream out; out<<"{\"terms\":[";
        for(size_t i=0;i<plan.terms.size();++i) {
            const auto& term=plan.terms[i]; if(i) out<<",";
            out<<"{\"season\":\""<<term.season<<"\",\"year\":"<<term.year<<",\"units\":"<<term.units<<",\"courses\":[";
            for(size_t j=0;j<term.courses.size();++j) {
                const auto& c=term.courses[j]; auto it=courses.find(c.id); if(j) out<<",";
                out<<"{\"id\":\""<<jsonEscape(c.id)<<"\",\"title\":\""<<jsonEscape(it->second.title)<<"\",\"units\":"<<c.units<<",\"prerequisites\":[";
                for(size_t k=0;k<it->second.prerequisites.size();++k) { if(k) out<<","; out<<"\""<<jsonEscape(it->second.prerequisites[k])<<"\""; }
                out<<"]}";
            }
            out<<"]}";
        }
        out<<"],\"unscheduled\":[";
        for(size_t i=0;i<plan.unscheduled.size();++i) { if(i) out<<","; out<<"{\"id\":\""<<jsonEscape(plan.unscheduled[i].first)<<"\",\"reason\":\""<<jsonEscape(plan.unscheduled[i].second)<<"\"}"; }
        out<<"]}"; return out.str();
    }
    void plan(int startYear,int unitCap,int terms) const {
        const auto result=buildPlan(startYear,unitCap,terms);
        std::cout<<"\nSUGGESTED PLAN — "<<terms<<" terms, "<<unitCap<<" units/term\n";
        for(const auto& term:result.terms) {
            std::cout<<"  "<<term.season<<" "<<term.year<<" ("<<term.units<<" units):";
            if(term.courses.empty()) std::cout<<" no eligible courses";
            for(const auto& c:term.courses) std::cout<<" "<<c.id;
            std::cout<<"\n";
        }
        if(!result.unscheduled.empty()) {
            std::cout<<"Courses still unscheduled:\n";
            for(const auto& c:result.unscheduled) std::cout<<"  "<<c.first<<": "<<c.second<<"\n";
        }
    }
    void explain(const std::string& rawId) const {
        const auto id=upper(rawId); std::cout<<"\nCOURSE PATH: "<<id<<"\n";
        std::unordered_set<std::string> seen; std::queue<std::string> q; q.push(id);
        while(!q.empty()) {
            auto cur=q.front(); q.pop(); if(!seen.insert(cur).second) continue;
            auto it=courses.find(cur);
            if(it==courses.end()) { std::cout<<"  "<<cur<<" — missing from catalog\n"; continue; }
            std::cout<<"  "<<cur<<" — "<<it->second.title<<" ["<<(isComplete(cur)?"complete":"not complete")<<"]\n";
            for(const auto& p:it->second.prerequisites) q.push(p);
        }
        auto dep=graph.find(id);
        if(dep!=graph.end()) { std::cout<<"Courses this unlocks:"; for(const auto& d:dep->second) std::cout<<" "<<d; std::cout<<"\n"; }
    }
    bool hasErrors() const { return !errors.empty(); }
private:
    std::unordered_map<std::string,Course> courses; // Expected O(1) catalog/attempt lookup.
    std::unordered_map<std::string,std::vector<Attempt>> attempts;
    std::vector<std::pair<std::string,Attempt>> historyRows;
    std::unordered_map<std::string,std::vector<std::string>> graph; // prerequisite -> dependent
    std::unordered_map<std::string,Requirement> requirementRows;
    std::vector<std::string> requirementOrder;
    std::unique_ptr<Requirement> root;
    std::string rootId;
    std::unordered_map<std::string,int> topoIndex;
    std::vector<std::string> errors,warnings,unknownHistory;

    std::unique_ptr<Requirement> buildRequirement(const std::string& id,std::unordered_set<std::string>& visiting,std::unordered_set<std::string>& visited) {
        if(visiting.count(id)) { errors.push_back("Cycle in requirements at node "+id); return nullptr; }
        auto it=requirementRows.find(id); if(it==requirementRows.end()) return nullptr;
        visiting.insert(id); visited.insert(id); const auto& row=it->second;
        auto node=std::make_unique<Requirement>(); node->id=row.id; node->parent=row.parent; node->label=row.label; node->mode=row.mode; node->requiredCount=row.requiredCount; node->courseId=row.courseId;
        for(const auto& childId:requirementOrder) if(requirementRows.at(childId).parent==id) {
            auto child=buildRequirement(childId,visiting,visited); if(child) node->children.push_back(std::move(child));
        }
        visiting.erase(id);
        if(!node->courseId.empty()&&!courses.count(node->courseId)) warnings.push_back("Requirement "+node->id+" references missing course "+node->courseId);
        return node;
    }
    void buildTopologicalOrder() {
        std::unordered_map<std::string,int> indegree;
        for(const auto& [id,c]:courses) indegree[id]=0;
        for(const auto& [from,edges]:graph) for(const auto& to:edges) ++indegree[to];
        std::priority_queue<std::string,std::vector<std::string>,std::greater<std::string>> q;
        for(const auto& [id,d]:indegree) if(d==0) q.push(id);
        int index=0;
        while(!q.empty()) { auto id=q.top();q.pop(); topoIndex[id]=index++;
            for(const auto& next:graph[id]) if(--indegree[next]==0) q.push(next);
        }
        if(index!=static_cast<int>(courses.size())) warnings.push_back("Prerequisite graph contains a cycle; affected courses may remain unscheduled.");
        for(const auto& [id,c]:courses) if(!topoIndex.count(id)) topoIndex[id]=index++;
    }
    bool isComplete(const std::string& rawId) const {
        const auto id=upper(rawId); auto ai=attempts.find(id); auto ci=courses.find(id);
        if(ai==attempts.end()||ci==courses.end()) return false;
        for(const auto& a:ai->second) if(meetsMinimum(a.grade,ci->second.minimumGrade)) return true;
        return false;
    }
    static int gradeRank(const std::string& g) {
        static const std::vector<std::string> grades={"A","A-","B+","B","B-","C+","C","C-","D+","D","D-","F"};
        auto it=std::find(grades.begin(),grades.end(),upper(g)); return it==grades.end()?100:static_cast<int>(it-grades.begin());
    }
    static bool validGrade(const std::string& g) {
        return gradeRank(g)!=100 || upper(g)=="CR" || upper(g)=="P";
    }
    bool meetsMinimum(const std::string& earned,const std::string& minimum) const {
        const auto g=upper(earned);
        if(g=="CR"||g=="P") return upper(minimum)=="CR"||upper(minimum)=="P"||upper(minimum)=="D-";
        if(g=="IP"||g=="I"||g=="W"||g=="F"||gradeRank(g)==100) return false;
        return gradeRank(g)<=gradeRank(minimum);
    }
    bool satisfied(const Requirement& n) const {
        if(!n.courseId.empty()) return isComplete(n.courseId);
        int count=0; for(const auto& ch:n.children) if(satisfied(*ch)) ++count;
        if(n.mode=="ALL") return count==static_cast<int>(n.children.size());
        if(n.mode=="ANY") return count>=1;
        if(n.mode=="COUNT") return count>=n.requiredCount;
        return false;
    }
    void auditNode(const Requirement& n,int depth) const {
        const std::string pad(static_cast<size_t>(depth)*2,' ');
        if(!n.courseId.empty()) {
            auto ci=courses.find(n.courseId); std::string state="missing from catalog";
            if(ci!=courses.end()) state=isComplete(n.courseId)?"complete":"incomplete (minimum "+ci->second.minimumGrade+")";
            std::cout<<pad<<n.courseId<<" — "<<state<<"\n"; return;
        }
        int done=0; for(const auto& ch:n.children) if(satisfied(*ch)) ++done;
        std::string requirement=n.mode=="ALL"?"all":n.mode=="ANY"?"any 1":"at least "+std::to_string(n.requiredCount);
        std::cout<<pad<<n.label<<" ["<<done<<"/"<<n.children.size()<<"; "+requirement<<"] "<<(satisfied(n)?"satisfied":"incomplete")<<"\n";
        for(const auto& ch:n.children) auditNode(*ch,depth+1);
    }
    void requirementJsonNode(const Requirement& n,std::ostringstream& out) const {
        if(!n.courseId.empty()) {
            out<<"{\"id\":\""<<jsonEscape(n.id)<<"\",\"label\":\""<<jsonEscape(n.label)
               <<"\",\"mode\":\"COURSE\",\"courseId\":\""<<jsonEscape(n.courseId)
               <<"\",\"complete\":"<<(isComplete(n.courseId)?"true":"false")<<",\"children\":[]}";
            return;
        }
        int done=0; for(const auto& child:n.children) if(satisfied(*child)) ++done;
        out<<"{\"id\":\""<<jsonEscape(n.id)<<"\",\"label\":\""<<jsonEscape(n.label)
           <<"\",\"mode\":\""<<jsonEscape(n.mode)<<"\",\"requiredCount\":"<<n.requiredCount
           <<",\"satisfiedCount\":"<<done<<",\"childCount\":"<<n.children.size()
           <<",\"complete\":"<<(satisfied(n)?"true":"false")<<",\"children\":[";
        for(size_t i=0;i<n.children.size();++i) { if(i) out<<","; requirementJsonNode(*n.children[i],out); }
        out<<"]}";
    }
    void collectSelectedRequirements(const Requirement& n,std::unordered_set<std::string>& out) const {
        if(!n.courseId.empty()) { if(!isComplete(n.courseId)) out.insert(n.courseId); return; }
        int already=0; for(const auto& ch:n.children) if(satisfied(*ch)) ++already;
        int need=n.mode=="ALL"?static_cast<int>(n.children.size())-already:
                 n.mode=="ANY"?std::max(0,1-already):std::max(0,n.requiredCount-already);
        for(const auto& ch:n.children) {
            if(satisfied(*ch)) continue;
            if(n.mode=="ALL"||need>0) { collectSelectedRequirements(*ch,out); if(n.mode!="ALL") --need; }
        }
    }
    std::string blocker(const std::string& id,const std::unordered_set<std::string>& completed,int cap) const {
        auto it=courses.find(id); if(it==courses.end()) return "not found in catalog";
        const auto& c=it->second; if(c.units>cap) return "course exceeds the per-term unit cap";
        for(const auto& p:c.prerequisites) if(!completed.count(p)) return "waiting on prerequisite "+p;
        if(c.offerings.empty()) return "no offering terms in catalog";
        return "term availability or remaining plan horizon";
    }
};

std::string findData(const std::string& name) {
    for(const auto& p:{fs::path("data")/name,fs::path("../data")/name,fs::path("../../data")/name})
        if(fs::exists(p)) return p.string();
    return (fs::path("data")/name).string();
}
std::string findUiDirectory() {
    for(const auto& path:{fs::path("ui"),fs::path("../ui"),fs::path("../../ui")})
        if(fs::exists(path/"index.html")) return path.string();
    return "ui";
}

#include "review.hpp"
#include "interactive.hpp"
#include <csignal>

#ifdef _WIN32
using NativeSocket=SOCKET;
const NativeSocket invalidSocket=INVALID_SOCKET;
void closeSocket(NativeSocket socket){closesocket(socket);}
#else
using NativeSocket=int;
const NativeSocket invalidSocket=-1;
void closeSocket(NativeSocket socket){::close(socket);}
#endif

class LocalWebServer {
public:
    LocalWebServer(degree::ReviewApi& api,std::string uiDirectory):api_(api),uiDirectory_(std::move(uiDirectory)){}
    int run(bool launchBrowser,int requestedPort,bool containerMode) {
#ifdef _WIN32
        WSADATA data{}; if(WSAStartup(MAKEWORD(2,2),&data)!=0){std::cerr<<"Could not initialize Windows sockets.\n";return 1;}
#endif
#ifndef _WIN32
        std::signal(SIGPIPE,SIG_IGN);
#endif
        NativeSocket listener=::socket(AF_INET,SOCK_STREAM,0);
        if(listener==invalidSocket){std::cerr<<"Could not create local web server socket.\n";return 1;}
        int option=1; setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&option),sizeof(option));
        sockaddr_in address{}; address.sin_family=AF_INET; address.sin_addr.s_addr=htonl(containerMode ? INADDR_ANY : INADDR_LOOPBACK);
        bool bound=false;
        for(int port=requestedPort;port<=requestedPort+(containerMode ? 0 : 25);++port) {
            address.sin_port=htons(static_cast<unsigned short>(port));
            if(::bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0){port_=port;bound=true;break;}
        }
        if(!bound||::listen(listener,16)!=0){std::cerr<<"Could not bind a local port. Close another planner instance and retry.\n";closeSocket(listener);return 1;}
        const std::string url="http://127.0.0.1:"+std::to_string(port_)+"/";
        std::cout<<"Aztec Path is running at "<<url<<"  (Ctrl+C to stop)"<<std::endl;
        if(launchBrowser) openBrowser(url);
        for(;;) {
#ifdef _WIN32
            int length=sizeof(address);
#else
            socklen_t length=sizeof(address);
#endif
            NativeSocket client=::accept(listener,reinterpret_cast<sockaddr*>(&address),&length);
            if(client==invalidSocket) continue;
#ifdef _WIN32
            int timeoutMs=3500;setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeoutMs),sizeof(timeoutMs));
#else
            timeval timeout{3,500000};setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
#endif
            handle(client); closeSocket(client);
        }
    }
private:
    degree::ReviewApi& api_; std::string uiDirectory_; int port_{};

    static std::string lower(std::string value) {
        std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));}); return value;
    }
    static bool sendAll(NativeSocket socket,const std::string& data) {
        size_t sent=0;
        while(sent<data.size()) {
#ifdef _WIN32
            int count=::send(socket,data.data()+sent,static_cast<int>(data.size()-sent),0);
#else
            ssize_t count=::send(socket,data.data()+sent,data.size()-sent,0);
#endif
            if(count<=0)return false;
            sent+=static_cast<size_t>(count);
        }
        return true;
    }
    static void reply(NativeSocket socket,int status,const std::string& type,const std::string& body) {
        const std::string label=status==200?"OK":status==400?"Bad Request":status==404?"Not Found":status==413?"Payload Too Large":status==500?"Internal Server Error":"Error";
        std::ostringstream out;
        out<<"HTTP/1.1 "<<status<<" "<<label<<"\r\nContent-Type: "<<type<<"\r\nContent-Length: "<<body.size()
           <<"\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n"
           <<"Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; connect-src 'self'; img-src 'self' data:; base-uri 'none'; frame-ancestors 'none'\r\n\r\n"<<body;
        sendAll(socket,out.str());
    }
    static std::map<std::string,std::string> parameters(const std::string& query) {
        std::map<std::string,std::string> values; size_t start=0;
        while(start<query.size()) {
            const auto end=query.find('&',start);
            const auto part=query.substr(start,end==std::string::npos?std::string::npos:end-start);
            const auto equals=part.find('=');
            std::string encoded=equals==std::string::npos?"":part.substr(equals+1), decoded;
            for(size_t i=0;i<encoded.size();++i){
                if(encoded[i]=='%'&&i+2<encoded.size()&&std::isxdigit(static_cast<unsigned char>(encoded[i+1]))&&std::isxdigit(static_cast<unsigned char>(encoded[i+2]))){
                    decoded+=static_cast<char>(std::stoi(encoded.substr(i+1,2),nullptr,16));i+=2;
                }else decoded+=encoded[i]=='+'?' ':encoded[i];
            }
            values[part.substr(0,equals)]=decoded;
            if(end==std::string::npos)break;
            start=end+1;
        }
        return values;
    }
    std::string fileBody(const std::string& name) const {
        std::ifstream in(fs::path(uiDirectory_)/name,std::ios::binary); if(!in)return {};
        std::ostringstream contents;contents<<in.rdbuf();return contents.str();
    }
    static std::string mimeType(const std::string& path) {
        const auto dot=path.find_last_of('.');const auto extension=dot==std::string::npos?"":path.substr(dot);
        if(extension==".ttf")return "font/ttf";
        if(extension==".css")return "text/css; charset=utf-8";
        if(extension==".js")return "application/javascript; charset=utf-8";
        if(extension==".md")return "text/plain; charset=utf-8";
        if(extension==".json")return "application/json; charset=utf-8";
        if(extension==".csv")return "text/csv; charset=utf-8";
        return "text/html; charset=utf-8";
    }
    void handle(NativeSocket client) {
        std::string request; char buffer[8192]; size_t contentLength=0; size_t headerEnd=std::string::npos;
        while(request.size()<1024*1024+16384) {
#ifdef _WIN32
            int n=::recv(client,buffer,sizeof(buffer),0);
#else
            ssize_t n=::recv(client,buffer,sizeof(buffer),0);
#endif
            if(n<=0)break;
            request.append(buffer,static_cast<size_t>(n));
            headerEnd=request.find("\r\n\r\n");
            if(headerEnd!=std::string::npos) {
                const auto headers=lower(request.substr(0,headerEnd));
                const auto pos=headers.find("content-length:");
                if(pos!=std::string::npos) { const auto end=headers.find("\r\n",pos);try{contentLength=static_cast<size_t>(std::stoul(trim(headers.substr(pos+15,end-pos-15))));}catch(...){reply(client,400,"text/plain","Invalid content length");return;} }
                if(contentLength>1024*1024){reply(client,413,"text/plain","Request is too large");return;}
                if(request.size()>=headerEnd+4+contentLength)break;
            }
        }
        if(headerEnd==std::string::npos){reply(client,400,"text/plain","Malformed HTTP request");return;}
        if(request.size()<headerEnd+4+contentLength){reply(client,400,"text/plain","Incomplete request.");return;}
        std::istringstream header(request.substr(0,headerEnd)); std::string method,target,version;header>>method>>target>>version;
        const std::string body=request.substr(headerEnd+4,contentLength);
        const auto qpos=target.find('?'); const std::string path=target.substr(0,qpos);
        const auto query=qpos==std::string::npos?std::map<std::string,std::string>{}:parameters(target.substr(qpos+1));
        if(path.rfind("/api/",0)==0) {
            std::map<std::string,std::string> hdr;
            std::string line; std::getline(header,line);
            while(std::getline(header,line)){auto sep=line.find(':');if(sep!=std::string::npos)hdr[lower(trim(line.substr(0,sep)))]=trim(line.substr(sep+1));}
            const auto host="127.0.0.1:"+std::to_string(port_);
            if(hdr["host"]!=host || (hdr.count("origin") && hdr["origin"]!="http://"+host)){
                reply(client,403,"text/plain","Use this planner's local address.");return;
            }
            try {auto result=api_.run(method,path,query,body);reply(client,result.code,"application/json; charset=utf-8",result.content);}
            catch(const std::exception&){reply(client,500,"text/plain","Planner could not process this request.");}
            return;
        }
        std::string asset;
        if(method=="GET"&&path=="/")asset="index.html";
        else if(method=="GET"&&path=="/app.css")asset="app.css";
        else if(method=="GET"&&path=="/app.js")asset="app.js";
        else if(method=="GET"&&(path=="/manrope.ttf" || path=="/manrope-bold.ttf"))asset=path.substr(1);
        else if(method=="GET"&&path=="/database.json")asset="database.json";
        else if(method=="GET"&&path=="/sample-history.md")asset="sample-history.md";
        else {reply(client,404,"text/plain; charset=utf-8","Not found");return;}
        const auto content=fileBody(asset);
        if(content.empty()){reply(client,500,"text/plain; charset=utf-8","UI file missing. Run the app from the project folder.");return;}
        reply(client,200,mimeType(asset),content);
    }
    static void openBrowser(const std::string& url) {
#ifdef _WIN32
        const std::string command="start \"\" \""+url+"\"";
#elif __APPLE__
        const std::string command="open '"+url+"' >/dev/null 2>&1 &";
#else
        const std::string command="xdg-open '"+url+"' >/dev/null 2>&1 &";
#endif
        if (std::system(command.c_str()) != 0) {
            std::cerr << "Could not start the browser command. Open " << url << " in your browser.\n";
        }
    }
};

int main(int argc,char** argv) {
    bool cli=false,launchBrowser=true,containerMode=false;int requestedPort=8765;int firstArg=1;
    if(argc==2&&std::string(argv[1])=="--cli"){
        try {return degree::interactive(findData("2026"),std::cin,std::cout);}
        catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
    }
    if(argc>1&&(std::string(argv[1])=="--cli"||std::string(argv[1])=="--sample-cli")){cli=true;firstArg=2;}
    else if(argc==2&&std::string(argv[1])=="--container"){containerMode=true;launchBrowser=false;}
    else if(argc>1&&std::string(argv[1])=="--server-only"){launchBrowser=false;firstArg=2;}
    else if(argc>1&&std::string(argv[1])=="--gui"){firstArg=2;}
    else if(argc>1&&std::string(argv[1])=="--help") {
        std::cout<<"Aztec Path — SDSU Course Planner\n\n"
                 <<"Run with no arguments or --gui to open the GUI.\n"
                 <<"Use --cli to paste and review Markdown in the terminal. Use --sample-cli for the illustrative CSV fixture.\n";
        return 0;
    } else if(argc>1) { cli=true;firstArg=1; } // Keep the earlier positional CLI invocation working.

    std::string catalog=findData("catalog.csv"),history=findData("history.csv"),requirements=findData("requirements.csv");
    int year=2026,cap=15,terms=8;std::string explainId;
    if(cli) {
        const int remaining=argc-firstArg;
        if(remaining>0)catalog=argv[firstArg];
        if(remaining>1)history=argv[firstArg+1];
        if(remaining>2)requirements=argv[firstArg+2];
        try {if(remaining>3)year=std::stoi(argv[firstArg+3]);if(remaining>4)cap=std::stoi(argv[firstArg+4]);if(remaining>5)terms=std::stoi(argv[firstArg+5]);if(remaining>6)explainId=argv[firstArg+6];}
        catch(...){std::cerr<<"Year, unit cap, and term count must be integers.\n";return 2;}
        if(year<2000||year>2200||cap<1||terms<1||terms>16){std::cerr<<"Use year 2000–2200, unit cap > 0, and 1–16 terms.\n";return 2;}
    }
    if(!cli){
        try {
            degree::ReviewApi review(findData("2026"));
            LocalWebServer server(review,findUiDirectory());
            return server.run(launchBrowser,requestedPort,containerMode);
        }catch(const std::exception& e){std::cerr<<"Cannot load degree data: "<<e.what()<<"\\n";return 1;}
    }
    std::cout<<"Illustrative CSV fixture mode. For a student history, open the local GUI.\\n";
    Planner planner;
    if(!planner.loadCatalog(catalog)||!planner.loadHistory(history)||!planner.loadRequirements(requirements)||planner.hasErrors()) {
        planner.reportDataIssues();return 1;
    }
    planner.reportDataIssues();
    if(cli){planner.audit();planner.plan(year,cap,terms);if(!explainId.empty())planner.explain(explainId);return 0;}
    return 0;
}
