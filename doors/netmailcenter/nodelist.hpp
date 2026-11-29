#pragma once
#include "contacts.hpp"
#include <cctype>
namespace nmc {
inline std::string lower(std::string text) {
    for(char& ch:text) if(ch>='A' && ch<='Z') ch=static_cast<char>(ch+32);
    return text;
}
inline std::string list_text(std::string s) {
    if(!field(s,255)) return {};
    std::replace(s.begin(),s.end(),'_',' ');
    return s;
}
inline std::vector<Contact> directory(const fs::path& file,const std::string& network) {
    if(!fs::is_regular_file(fs::symlink_status(file)) || fs::file_size(file)>32U*1024*1024)
        throw std::runtime_error("Nodelist is unavailable or exceeds 32 MiB.");
    std::ifstream in(file,std::ios::binary);
    if(!in) throw std::runtime_error("Cannot read nodelist.");
    std::vector<Contact> nodes;
    std::string zone,net,boss,line;
    while(std::getline(in,line)) {
        if(line.empty() || line.front()==';' || line.size()>4096) continue;
        if(line.back()=='\r') line.pop_back();
        auto f=split(line,',');
        if(f.size()<2) continue;
        auto kind=lower(f[0]);
        if(kind=="boss") {boss=address(f[1])?f[1]:"";continue;}
        const auto n=number(f[1]);
        if(!n) {
            if(kind=="zone") zone.clear();
            if(kind=="zone" || kind=="region" || kind=="host") {net.clear();boss.clear();}
            continue;
        }
        std::string addr;
        if(kind=="point") {
            if(boss.empty() || *n==0) continue;
            addr=boss;
            const auto domain=addr.find('@');
            if(addr.substr(0,domain).find('.')!=std::string::npos) continue;
            addr.insert(domain==std::string::npos?addr.size():domain,"."+std::to_string(*n));
        } else {
            if(kind=="zone") zone=net=std::to_string(*n);
            else if(kind=="region" || kind=="host") net=std::to_string(*n);
            else if(!kind.empty() && kind!="hub" && kind!="pvt" && kind!="hold" && kind!="down") continue;
            boss.clear();
            if(zone.empty() || net.empty() || kind=="down" || kind=="hold") continue;
            bool host=kind=="zone" || kind=="region" || kind=="host";
            addr=zone+":"+net+"/"+(host?"0":std::to_string(*n));
            boss=addr;
        }
        if(f.size()<5 || !address(addr)) continue;
        auto board=list_text(f[2]),name=list_text(f[4]);
        if(!board.empty() && !name.empty()) nodes.push_back({board,{network,addr,name}});
    }
    if(in.bad()) throw std::runtime_error("Nodelist read failed.");
    return nodes;
}
}

