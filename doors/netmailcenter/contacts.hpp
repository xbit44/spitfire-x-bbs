#pragma once
#include "wire.hpp"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace nmc {
struct Contact {std::string label; Target to;};
inline bool same(const Contact& a,const Contact& b) {
    return a.label==b.label && a.to.name==b.to.name && a.to.address==b.to.address && a.to.network==b.to.network;
}
inline std::vector<Contact> contacts(const fs::path& path) {
    if(fs::symlink_status(path).type()==fs::file_type::not_found) return {};
    std::vector<Contact> book;
    for(const auto& r:records(path,128*1024)) {
        if(r.size()!=4) throw std::runtime_error("Address book needs review.");
        Contact c{r[0],{r[1],r[2],r[3]}};
        if(!field(c.label,40) || !valid(c.to)) throw std::runtime_error("Address book needs review.");
        book.push_back(c);
    }
    return book;
}
class BookLock {
#ifdef _WIN32
    HANDLE h;
#else
    int fd;
#endif
public:
    explicit BookLock(const fs::path& path) {
#ifdef _WIN32
        h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE) throw std::runtime_error("Address book is busy or unavailable.");
#else
        fd=open(path.c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd<0) throw std::runtime_error("Cannot open address book lock.");
        if(flock(fd,LOCK_EX|LOCK_NB)!=0) {close(fd);throw std::runtime_error("Address book is busy.");}
#endif
    }
    ~BookLock() {
#ifdef _WIN32
        CloseHandle(h);
#else
        close(fd);
#endif
    }
};
inline std::string change_book(const fs::path& path,const Contact& c,bool erase) {
    BookLock lock(path.string()+".lock");
    auto book=contacts(path);
    auto it=std::find_if(book.begin(),book.end(),[&](const Contact& x){return same(c,x);});
    if(erase) {
        if(it==book.end()) return "Contact already removed.";
        book.erase(it);
    } else {
        if(!field(c.label,40) || !valid(c.to)) return "Invalid contact.";
        if(it!=book.end()) return "Contact already saved.";
        if(book.size()>=256) return "Address book is full (256 contacts).";
        book.push_back(c);
    }
    std::vector<Fields> rows;
    for(const auto& item:book) rows.push_back({item.label,item.to.network,item.to.address,item.to.name});
    auto tmp=path;
    tmp+=".new";
    write_rows(tmp,rows);
#ifdef _WIN32
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not save address book.");
#else
    fs::rename(tmp,path);
#endif
    return erase?"Contact removed.":"Contact saved.";
}
}

