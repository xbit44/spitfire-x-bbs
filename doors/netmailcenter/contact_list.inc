    struct Position {size_t row{}; std::string query;};
    static std::string fit(std::string s,size_t width) {
        s.resize(width,' ');
        return s;
    }
    std::string network_name(const std::string& code) const {
        for(const auto& n:nets) if(n.code==code)return n.name;
        return "Unavailable network";
    }
    std::string entry(const Contact& c,size_t number_on_page) const {
        return fit(std::to_string(number_on_page)+".",5)+fit(c.label,27)+" "+
            fit(c.to.name,23)+" "+fit(c.to.address,22);
    }
    std::optional<Contact> pick(const std::vector<Contact>& items,const std::string& title,Position& pos) {
        constexpr size_t page_size=12;
        std::vector<std::string> previous;
        for(;;) {
            std::vector<size_t> matches;
            for(size_t i=0;i<items.size();++i) {
                const auto& c=items[i];
                if(pos.query.empty() || lower(c.label+" "+c.to.name+" "+c.to.address+" "+
                    network_name(c.to.network)).find(pos.query)!=std::string::npos) matches.push_back(i);
            }
            pos.row=std::min(pos.row,matches.empty()?0:matches.size()-1);
            bool refilter=false;
            while(!refilter) {
                const size_t page=pos.row/page_size, first=page*page_size;
                const size_t end=std::min(first+page_size,matches.size());
                const bool bar=ansi && bars;
                const std::string normal=ansi?color(text_color):"";
                std::vector<std::string> rows{(ansi?color(13):"")+"NetMail Center / "+title.substr(0,60),
                    "",(ansi?color(15):"")+std::string("     BBS / Contact               Recipient               Node")};
                for(size_t i=first;i<end;++i) {
                    rows.push_back((bar && i==pos.row?color(selected_fg,selected_bg):normal)+
                        entry(items[matches[i]],i-first+1));
                }
                if(matches.empty()) rows.push_back(normal+"No matching entries.");
                rows.push_back("");
                rows.push_back(normal+"Page "+std::to_string(page+1)+" of "+
                    std::to_string(std::max<size_t>(1,(matches.size()+page_size-1)/page_size)));
                rows.push_back("");
                rows.push_back(normal+(bar?"Up/Down  Enter open  # select  /find  N/P page  Q/Esc back":
                    "# select, /find, [N]ext, [P]rev, Enter returns: ")+(ansi?color(input_color):""));
                if(ansi) {
                    std::string frame;
                    if(previous.empty()) frame="\033[0m\033[2J";
                    for(size_t r=0;r<std::max(rows.size(),previous.size());++r) {
                        if(r<rows.size() && r<previous.size() && previous[r]==rows[r])continue;
                        frame+=cursor(r+1)+"\033[0m\033[2K";
                        if(r<rows.size())frame+=rows[r];
                    }
                    frame+=cursor(rows.size(),bar?60:50)+color(input_color);
                    show(frame);
                    previous=rows;
                } else {
                    for(size_t r=0;r+1<rows.size();++r)line(rows[r]);
                    show(rows.back());
                }
                std::string cmd;
                if(bar) {
                    int k=keyboard.key();
                    if(k=='q'||k=='Q'||k==27)return {};
                    if(k=='\r'||k=='\n'){if(!matches.empty())return items[matches[pos.row]];continue;}
                    if(k==Keyboard::up){if(pos.row)--pos.row;continue;}
                    if(k==Keyboard::down){if(pos.row+1<matches.size())++pos.row;continue;}
                    if(k==Keyboard::pgup || k=='p'||k=='P')cmd="p";
                    else if(k==Keyboard::pgdown || k=='n'||k=='N')cmd="n";
                    else if(k=='/' || (k>='0' && k<='9')) {
                        show(cursor(rows.size())+"\033[2K");
                        cmd=input(k=='/'?"Find: ":"Number: ",60,k=='/'?"":std::string(1,static_cast<char>(k)));
                        if(k=='/')cmd="/"+cmd;
                        previous.back().clear();
                    } else continue;
                } else {
                    cmd=lower(input(""));
                    if(cmd.empty()||cmd=="q")return {};
                    if(ansi)previous.back().clear();
                }
                if(cmd=="p" && first>0)pos.row=first-page_size;
                else if(cmd=="n" && end<matches.size())pos.row=end;
                else if(!cmd.empty() && cmd.front()=='/'){
                    pos.query=lower(cmd.substr(1));pos.row=0;refilter=true;
                } else if(auto i=number(cmd);i && *i && *i<=end-first){
                    pos.row=first+*i-1;return items[matches[pos.row]];
                }
            }
        }
    }
