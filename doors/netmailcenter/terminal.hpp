#pragma once
#include "contacts.hpp"
#include <cstdio>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <poll.h>
#include <cerrno>
#endif

namespace nmc {
struct Disconnect {};

inline std::string color(unsigned foreground,unsigned background=0) {
    static constexpr unsigned ansi[]{0,4,2,6,1,5,3,7};
    return std::string("\033[0;")+(foreground>=8?"1;":"")+
        std::to_string(30+ansi[foreground%8])+";"+std::to_string(40+ansi[background%8])+"m";
}
inline std::string cursor(size_t row,size_t col=1) {
    return "\033["+std::to_string(row)+";"+std::to_string(col)+"H";
}
inline void show(const std::string& s) {std::fwrite(s.data(),1,s.size(),stdout);std::fflush(stdout);}
inline void line(const std::string& s="") {show(s+"\r\n");}

class Keyboard {
    bool skip_lf=false;
    int pending=-1;
    bool ready() const {
#ifdef _WIN32
        const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
        const auto until=GetTickCount64()+180;
        do {
            DWORD count{};
            if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&count,nullptr)) return false;
            if(count) return true;
            Sleep(3);
        } while(GetTickCount64()<until);
        return false;
#else
        pollfd fd{STDIN_FILENO,POLLIN,0};
        int result;
        do {result=poll(&fd,1,180);} while(result<0 && errno==EINTR);
        return result>0 && (fd.revents&POLLIN);
#endif
    }
public:
    enum { up=256,down,pgup,pgdown,ignore };
    int byte() {
        if(pending>=0) {const int c=pending;pending=-1;return c;}
        for(;;) {
            unsigned char c{};
#ifdef _WIN32
            if(_read(_fileno(stdin),&c,1)!=1) throw Disconnect{};
#else
            ssize_t n;
            do {n=read(STDIN_FILENO,&c,1);} while(n<0 && errno==EINTR);
            if(n!=1) throw Disconnect{};
#endif
            if(skip_lf){skip_lf=false;if(c=='\n')continue;}
            if(c=='\r')skip_lf=true;
            return c;
        }
    }
    int key() {
        const int c=byte();
        if(c!=27 || !ready())return c;
        const int prefix=byte();
        if(prefix!='[' && prefix!='O'){pending=prefix;return 27;}
        std::string param;
        while(param.size()<12 && ready()) {
            const int k=byte();
            if(k=='A')return up;
            if(k=='B')return down;
            if(k=='~' && param=="5")return pgup;
            if(k=='~' && param=="6")return pgdown;
            if(k>=64 && k<=126)return ignore;
            param+=static_cast<char>(k);
        }
        return ignore;
    }
};
}
