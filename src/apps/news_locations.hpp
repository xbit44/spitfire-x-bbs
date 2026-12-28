#pragma once
// Installer-only discovery. Read the saved local program through the same
// decoder as SFX. Never run a configured command or forward its arguments.
#include "sfx/application/door.hpp"
#include "../../third_party/sqlite/3.55.0/sqlite3.h"
#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace sfx::apps::news_install {
struct Locations {
    std::vector<std::string> dirs;
    bool review=false;
};
inline std::string key(std::string value) {
#ifdef _WIN32
    for(auto& c:value)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
#endif
    return value;
}
// Also applied by the privileged receiver. Only board-relative directories
// below Doors are permitted. The program and CA filenames are constants.
inline bool valid(const std::string& dir) {
    if(dir.empty()||dir.size()>144)return false;
    size_t i=0;
    while(i<dir.size()) {
        auto end=dir.find('/',i);
        auto part=dir.substr(i,end-i);
        if(part.empty()||part.front()=='.'||part.front()==' '||part.back()=='.'||part.back()==' '||
           part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_ .-")!=std::string::npos)
            return false;
#ifdef _WIN32
        const auto stem=key(part.substr(0,part.find('.')));
        if(stem=="con"||stem=="prn"||stem=="aux"||stem=="nul"||
          (stem.size()==4&&(stem.substr(0,3)=="com"||stem.substr(0,3)=="lpt")&&stem[3]>='0'&&stem[3]<='9'))return false;
#else
        if(part.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)return false;
#endif
        if(end==std::string::npos)return true;
        i=end+1;
    }
    return false;
}
inline void add(Locations& list,const std::string& dir){
    if(!valid(dir)){list.review=true;return;}
    for(const auto& d:list.dirs)if(key(d)==key(dir))return;
    if(list.dirs.size()>=16){list.review=true;return;}
    list.dirs.push_back(dir);
}
inline void locate(const std::filesystem::path& root,const application::DoorDefinition& door,Locations& list){
    if(door.kind!=application::DoorExecutionKind::local)return;
    const auto& prog=door.program;
    auto cmd=prog.command_line;
    std::string start=prog.startup_directory;
#ifdef _WIN32
    std::replace(cmd.begin(),cmd.end(),'\\','/');
    std::replace(start.begin(),start.end(),'\\','/');
    const std::string filename="newswire-x-rss.exe";
    const std::string prefix="doors/";
#else
    const std::string filename="newswire-x-rss";
    const std::string prefix="doors/";
#endif
    if(key(cmd).find(filename)==std::string::npos)return;
    if(prog.command_shell||prog.type!=application::DoorProgramType::native){list.review=true;return;}
    cmd.erase(0,cmd.find_first_not_of(" \t"));
    if(cmd.front()=='"'){
        const auto close=cmd.find('"',1);
        if(close==cmd.npos||(close+1<cmd.size()&&cmd[close+1]!=' '&&cmd[close+1]!='\t')){list.review=true;return;}
        cmd=cmd.substr(1,close-1);
    }else cmd=cmd.substr(0,cmd.find_first_of(" \t"));
    if(start.size()>=2&&start.front()=='"'&&start.back()=='"')start=start.substr(1,start.size()-2);
    std::filesystem::path exe(cmd);
    if(key(exe.filename().string())!=filename){list.review=true;return;}
    if(!exe.is_absolute())exe=std::filesystem::path(start)/exe;
    auto dir=exe.parent_path().generic_string();
    const auto board=root.generic_string()+"/";
    if(key(dir).rfind(key(board),0)==0)dir.erase(0,board.size());
    if(dir.rfind("./",0)==0)dir.erase(0,2);
    if(dir.size()>2&&dir.substr(dir.size()-2)=="/.")dir.resize(dir.size()-2);
    if(key(dir).rfind(prefix,0)!=0){list.review=true;return;}
    add(list,dir.substr(prefix.size()));
}
inline Locations read(const std::filesystem::path& root){
    Locations result;
#ifdef _WIN32
    const auto db=root/L"Data"/L"SFX.DB";
#else
    const auto db=root/"data"/"sfx.db";
#endif
    try {
        if(!std::filesystem::exists(db))return result;
        sqlite3* raw=nullptr;
        const int rc=sqlite3_open_v2(db.u8string().c_str(),&raw,
            SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW|SQLITE_OPEN_PRIVATECACHE,nullptr);
        std::unique_ptr<sqlite3,decltype(&sqlite3_close)> conn(raw,sqlite3_close);
        if(rc!=SQLITE_OK){result.review=true;return result;}
        sqlite3_db_config(raw,SQLITE_DBCONFIG_TRUSTED_SCHEMA,0,nullptr);
        sqlite3_limit(raw,SQLITE_LIMIT_LENGTH,1048576);
        sqlite3_stmt* stmt=nullptr;
        if(sqlite3_prepare_v2(raw,"SELECT definition FROM sfx_door_definitions ORDER BY door_id LIMIT 1000",
                -1,&stmt,nullptr)!=SQLITE_OK){result.review=true;return result;}
        std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> query(stmt,sqlite3_finalize);
        int step;unsigned count=0;
        while((step=sqlite3_step(stmt))==SQLITE_ROW){
            if(++count>999||sqlite3_column_type(stmt,0)!=SQLITE_BLOB){result.review=true;continue;}
            const auto* bytes=static_cast<const std::uint8_t*>(sqlite3_column_blob(stmt,0));
            const auto size=sqlite3_column_bytes(stmt,0);
            if(!bytes||size<=0){result.review=true;continue;}
            auto parsed=application::decode_door_definition(std::vector<std::uint8_t>(bytes,bytes+size));
            if(parsed)locate(root,*parsed,result);
            else result.review=true;
        }
        if(step!=SQLITE_DONE)result.review=true;
    } catch(const std::exception&){result.review=true;}
    return result;
}
}
