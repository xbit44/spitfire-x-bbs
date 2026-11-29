#include "nodelist.hpp"
#include "terminal.hpp"
#include <cstdlib>
#include <iostream>
#include <map>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <sys/stat.h>
#endif

namespace {
using namespace nmc;

class Door {
    struct Network {std::string code,name; fs::path file;};
    std::vector<Network> nets;
    std::vector<Contact> senders;
    fs::path session,book;
    bool ansi{},bars{},done{};
    unsigned text_color=7,input_color=11,selected_fg=0,selected_bg=7;
    Keyboard keyboard;
    std::string art;
    void heading(const std::string& s) {
        if(ansi) show("\033[0;37;40m\033[2J\033[H\033[1;35m");
        line("NetMail Center / "+s);
        if(ansi) show(color(text_color));
        line();
    }
    std::string input(const std::string& prompt,size_t limit=60,std::string text="") {
        show(prompt+(ansi?color(input_color):"")+text);
        for(;;) {
            int c=keyboard.byte();
            if(c=='\r'||c=='\n') {line();return text;}
            if(c==27){line();return {};}
            if(c==8 || c==127) {if(!text.empty()){text.pop_back();show("\b \b");}}
            else if(c>=32 && text.size()<limit) {text+=static_cast<char>(c);show(std::string(1,static_cast<char>(c)));}
        }
    }
    char keypress(const std::string& prompt,const std::string& keys) {
        show(prompt+(ansi?color(input_color):""));
        for(;;) {
            int c=keyboard.byte();
            if(c==27) {line();return 'q';}
            if(c=='\r'||c=='\n') continue;
            char k=lower(std::string(1,static_cast<char>(c)))[0];
            if(keys.find(k)!=std::string::npos) {line(std::string(1,k));return k;}
        }
    }
    static bool available(const Network& n) {
        std::error_code ec;
        return !n.file.empty() && fs::is_regular_file(fs::symlink_status(n.file,ec));
    }
    const Network* network(bool list_only=false) {
        std::vector<const Network*> choices;
        for(const auto& n:nets) if(!list_only || available(n)) choices.push_back(&n);
        if(choices.empty()) {line(list_only?"No configured FTN has a local nodelist.":"No enabled FTN network.");return nullptr;}
        if(choices.size()==1) {line("Network: "+choices[0]->name);return choices[0];}
        for(size_t i=0;i<choices.size();++i) line(std::to_string(i+1)+". "+choices[i]->name);
        auto choice=number(input("Network number (Enter returns): "));
        return choice && *choice && *choice<=choices.size()?choices[*choice-1]:nullptr;
    }
    std::optional<Contact> recipient(const Network* n) {
        if(!n) return {};
        auto name=input("Recipient name (Enter returns): ",35);
        if(name.empty()) return {};
        for(;;) {
            auto addr=input("FTN address (zone:net/node.point, Enter returns): ",96);
            if(addr.empty()) return {};
            if(address(addr)) return Contact{name,{n->code,addr,name}};
            line("Use a full FTN address, for example 1:105/49.");
        }
    }
    void save(Contact c) {
        auto label=input("Contact label (Enter uses "+c.label.substr(0,40)+"): ",40);
        c.label=label.empty()?c.label.substr(0,40):label;
        notice(change_book(book,c,false));
    }
    void compose(const Contact& c) {
        if(std::none_of(nets.begin(),nets.end(),[&](const auto& n){return n.code==c.to.network;})){
            notice("That FTN is currently unavailable.");return;
        }
        auto to=c.to;
        if(!field(to.name,35)) to.name=input("Recipient name (35 characters; Enter cancels): ",35);
        if(!valid(to)) {line("Recipient selection cancelled.");return;}
        write_rows(session/"selection",{{to.network,to.address,to.name}});
        done=true;
    }
#include "contact_list.inc"
    void write_menu() {
        for(;;) {
            heading("Write NetMail");
            for(size_t i=0;i<nets.size();++i) line(std::to_string(i+1)+". "+nets[i].name);
            line("[A] Use address book");
            auto choice=lower(input("Network number or A (Enter returns): "));
            if(choice.empty() || choice=="q")return;
            if(choice=="a") {
                auto entries=contacts(book);
                if(entries.empty()) {notice("Your address book is empty.");continue;}
                Position pos;
                if(auto c=pick(entries,"Saved contacts",pos)){line();compose(*c);}
            } else {
                const auto i=number(choice);
                if(i && *i && *i<=nets.size()) {
                    if(auto c=recipient(&nets[*i-1]))compose(*c);
                }
            }
            if(done)return;
        }
    }
    void notice(const std::string& text) {line(text);input("Enter to continue: ");}
    void book_menu() {
        while(!done) {
            heading("Address Book");
            switch(keypress("[L] List contacts  [A] Add  [S] Save inbox sender  [Q] Return: ","lasq")) {
            case 'q':return;
            case 'a':
                if(auto c=recipient(network()))save(*c);
                break;
            case 's':{
                Position pos;
                if(auto c=pick(senders,"Save inbox sender",pos))save(*c);
                break;
            }
            case 'l':{
                Position pos;
                while(!done) {
                    const auto c=pick(contacts(book),"Saved contacts",pos);
                    if(!c)break;
                    heading("Contact");
                    line(c->label+" / "+c->to.name+" / "+network_name(c->to.network)+" / "+c->to.address);
                    const auto cmd=keypress("[W] Write  [D] Delete  [Q] Return: ","wdq");
                    if(cmd=='w')compose(*c);
                    if(cmd=='d' && lower(input("Remove this contact? [y/N] "))=="y")notice(change_book(book,*c,true));
                }
                break;
            }}
        }
    }
    void browse() {
        const auto count=std::count_if(nets.begin(),nets.end(),available);
        if(count==0){notice("No configured FTN has a local nodelist.");return;}
        do {
            heading("Browse Nodelists");
            const auto* n=network(true);
            if(!n)return;
            const auto nodes=directory(n->file,n->code);
            Position pos;
            while(!done) {
                auto c=pick(nodes,n->name,pos);
                if(!c)break;
                heading(n->name);
                line(c->label+" / "+c->to.name+" / "+n->name+" / "+c->to.address);
                auto cmd=keypress("[W] Write  [S] Save contact  [Q] Return: ","wsq");
                if(cmd=='w')compose(*c);
                if(cmd=='s') {
                    if(!field(c->to.name,35)) c->to.name=input("Recipient name (35 characters): ",35);
                    if(valid(c->to))save(*c);
                }
            }
        } while(!done && count>1);
    }
    static void art_count(std::string& screen,std::string label,const std::string& value,bool plural=false) {
        auto start=screen.find(label);
        if(start==screen.npos)throw std::runtime_error("Menu artwork needs review.");
        if(plural)screen.insert(start+label.size(),"s");
        const std::string magenta="\033[1;35m",reset="\033[0m";
        const auto mark=screen.find(magenta,start);
        if(mark==screen.npos)throw std::runtime_error("Menu artwork needs review.");
        const auto digit=mark+magenta.size(),end=screen.find(reset,digit);
        if(end!=digit+1 || screen[digit]<'0' || screen[digit]>'9')throw std::runtime_error("Menu artwork needs review.");
        const size_t extra=value.size()-1+(plural?1:0);
        const auto pad=end+reset.size();
        if(screen.substr(pad,extra)!=std::string(extra,' '))throw std::runtime_error("Menu artwork needs review.");
        screen.erase(pad,extra);
        screen.replace(digit,1,value);
    }
public:
    explicit Door(const std::string& token) {
        if(token.size()!=40 || token.substr(0,8)!="session-" ||
            token.find_first_not_of("0123456789abcdef",8)!=token.npos) throw std::runtime_error("Invalid SFX session.");
        fs::path drop;
#ifdef _WIN32
        std::wstring value(32768,L'\0');
        const auto len=GetEnvironmentVariableW(L"DOORDROP_INI",value.data(),static_cast<DWORD>(value.size()));
        if(len && len<value.size()) drop=value.substr(0,len);
#else
        if(auto value=std::getenv("DOORDROP_INI")) drop=value;
#endif
        if(drop.empty()) throw std::runtime_error("Start this Door from the SFX Message Menu.");
        std::map<std::string,std::string> ini;
        for(const auto& r:records(drop,32768)) {
            if(r.size()!=1) continue;
            const auto eq=r[0].find('=');
            if(eq!=std::string::npos) ini[r[0].substr(0,eq)]=r[0].substr(eq+1);
        }
        if(ini["SYS_VENDOR"]!="SFX" || ini["COMM_TYPE"]!="stdio" || ini["DOOR_CODE"]!="NETMAILCENTER" || !key(ini["USER_KEY"]))
            throw std::runtime_error("Invalid SFX Door configuration.");
        session=fs::path("data")/token;
        const auto rows=records(session/"context",512*1024);
        if(rows.empty() || rows.front()!=Fields{"U",ini["USER_KEY"]}) throw std::runtime_error("Caller session mismatch.");
        for(size_t i=1;i<rows.size();++i) {
            const auto& r=rows[i];
            if(r.size()==4 && r[0]=="N" && field(r[1],64) && field(r[2],128))
                nets.push_back({r[1],r[2],fs::u8path(r[3])});
            else if(r.size()==6 && r[0]=="P") {
                text_color=number(r[1],15).value_or(7);
                input_color=number(r[2],15).value_or(11);
                selected_fg=number(r[3],15).value_or(0);
                selected_bg=number(r[4],7).value_or(7);
                bars=r[5]=="1";
            }
            else if(r.size()==4 && r[0]=="S" && valid({r[1],r[2],r[3]}))
                senders.push_back({r[3],{r[1],r[2],r[3]}});
            else throw std::runtime_error("Invalid session context.");
        }
        book=fs::path("users")/(ini["USER_KEY"]+".add");
        ansi=ini["TERM_TYPE"]=="ansi" && number(ini["TERM_COLS"]).value_or(0)>=80 && number(ini["TERM_ROWS"]).value_or(0)>=24;
        if(ansi) {
            std::ifstream file("netmail.ans",std::ios::binary);
            art.assign(std::istreambuf_iterator<char>(file),{});
            while(!art.empty() && (art.back()=='\n'||art.back()=='\r'))art.pop_back();
            if(art.empty() || art.back()!='?')throw std::runtime_error("Missing NetMail menu artwork.");
        }
    }
    void run() {
        while(!done) {
            auto count=std::to_string(contacts(book).size());
            auto lists=std::to_string(std::count_if(nets.begin(),nets.end(),available));
            if(ansi) {
                auto screen=art;
                art_count(screen,"saved contacts",count);
                art_count(screen,"available nodelist",lists,lists!="1");
                show("\033[0m\033[2J\033[H"+screen+" "+color(input_color));
            }
            else {
                line("Spitfire-X NetMail Center");line("Saved contacts: "+count+"   Available nodelists: "+lists+"   Default route: Via hub");
                line("[W] Write NetMail  [A] Address Book  [N] Browse Nodelists  [Q] Return");
            }
            const auto cmd=keypress("","wanq");
            if(cmd=='q') return;
            try {
                if(cmd=='a') book_menu();
                else if(cmd=='n') browse();
                else write_menu();
            } catch(const std::exception&) {notice("NetMail Center could not read or update its data. Contact the Sysop.");}
        }
    }
};
}
int main(int argc,char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#else
    umask(0077);
#endif
    try {
        if(argc!=2) throw std::runtime_error("Start NetMail Center from the SFX Message Menu.");
        Door door(argv[1]);door.run();return 0;
    } catch(const Disconnect&) {return 1;}
    catch(const std::exception& e) {std::cout<<"NetMail Center: "<<e.what()<<"\r\n";return 1;}
}

