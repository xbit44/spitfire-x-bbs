#pragma once
#include "../../../doors/netmailcenter/wire.hpp"
#include "sfx/application/door_execution.hpp"
#include "sfx/application/ftn.hpp"
#include "sfx/application/menu.hpp"
#include "sfx/application/message_compose.hpp"
#include "sfx/application/menu_session.hpp"
#include <iomanip>
#include <random>
#include <sstream>

namespace sfx::apps::runtime::netmail_center {
namespace app = application;
namespace fs = std::filesystem;
inline bool configured(const app::DoorDefinition& d) {
#ifdef _WIN32
    const std::string program="netmailcenter.exe";
#else
    const std::string program="netmailcenter";
#endif
    return app::effective_door_code(d)=="NETMAILCENTER" && d.kind==app::DoorExecutionKind::local &&
        d.program.type==app::DoorProgramType::native && d.program.io==app::DoorIo::standard &&
        d.program.drop_file==app::DoorDropFile::doordrop_ini && !d.program.command_shell &&
        d.program.drop_location!=app::DoorDropLocation::startup && d.program.command_line==program;
}
struct Exchange {
    fs::path dir;
    explicit Exchange(const fs::path& data) {
        if(!fs::is_directory(fs::symlink_status(data))) throw std::runtime_error("Missing data directory");
        std::random_device random;
        std::ostringstream id;
        id<<"session-"<<std::hex<<std::setfill('0');
        for(int i=0;i<4;++i) id<<std::setw(8)<<static_cast<uint32_t>(random());
        dir=data/id.str();
        if(!fs::create_directory(dir)) throw std::runtime_error("Session busy");
    }
    Exchange(const Exchange&)=delete;
    ~Exchange() {
        std::error_code ec;
        fs::remove(dir/"selection",ec);
        fs::remove(dir/"context",ec);
        fs::remove(dir,ec);
    }
};
inline void add_inbox_senders(std::vector<nmc::Fields>& rows,app::IMessageStorage& storage,
                              const app::MessageActor& actor) {
    app::MessageQueryOptions options;
    options.mode=app::MessageQueryMode::inbox;
    options.scope=app::MessageQueryScope::all_accessible;
    auto query=storage.begin_message_query(actor,options);
    if(!query || !query.value) return;
    app::MessageQueryCursor cursor{};
    // Header-only lookup through the caller's ordinary private inbox. No read-state change.
    for(unsigned page_no=0;page_no<16;++page_no) {
        auto page=storage.query_message_list_headers(actor,*query.value,cursor,32);
        if(!page || !page.value) break;
        for(const auto& h:page.value->entries) {
            if(!h.remote_author || h.list_deleted) continue;
            const auto& r=*h.remote_author;
            if(!nmc::valid({r.network,r.address,r.name})) continue;
            nmc::Fields entry{"S",r.network,r.address,r.name};
            if(std::find(rows.begin(),rows.end(),entry)==rows.end()) rows.push_back(std::move(entry));
        }
        if(!page.value->next) break;
        cursor=*page.value->next;
    }
}
template<class Store,class Resolve,class Launch>
std::optional<std::string> visit(const fs::path& root,const app::DoorDefinition& door,
    const app::MessageComposePorts& compose,const std::string& from,const app::MenuSessionSnapshot& screen, Store& store,Resolve resolve,Launch launch) {
    if(!configured(door)) return "Check the NetMail Center Door settings in its README.";
    const auto actor=compose.actor();
    if(!actor) return {};
    try {
      for (;;) {
        const auto current=compose.actor();
        if (!current || current->account!=actor->account) return {};
        const auto caller_key=store.door_user_key(actor->account);
        const auto networks=store.ftn_message_networks(*current);
        const auto cfg=store.ftn_configuration({true,{}});
        if(!caller_key || !caller_key.value || !nmc::key(*caller_key.value) || !networks ||
           !networks.value || !cfg || !cfg.value) return "NetMail Center settings are unavailable.";
        std::vector<nmc::Fields> context{{"U",*caller_key.value}};
        for(const auto& choice:*networks.value) {
            const auto it=std::find_if(cfg.value->networks.begin(),cfg.value->networks.end(),
                [&](const auto& n){return n.enabled && n.code==choice.code;});
            if(it==cfg.value->networks.end()) continue;
            std::string list;
            if(!it->nodelist_file.empty()) {
                try { list=resolve(fs::u8path(it->nodelist_file)).u8string(); }
                catch(const std::exception&) {}
            }
            context.push_back({"N",choice.code,choice.name,list});
        }
        context.push_back({"P",std::to_string(screen.default_color),std::to_string(screen.input_color),
            std::to_string(screen.selected_foreground),std::to_string(screen.selected_background),
            screen.lightbars_enabled && screen.preferences.preferences.lightbar ? "1" : "0"});
        add_inbox_senders(context,store,*current);
        const auto startup=root/fs::u8path(door.program.startup_directory);
        Exchange exchange(startup/"data");
        nmc::write_rows(exchange.dir/"context",context);
        const auto end=launch(exchange.dir.filename().string());
        if(!end) return {};
        if(*end==app::DoorEnd::busy) return "NetMail Center is busy.";
        if(*end==app::DoorEnd::escaped) return "";
        if(*end!=app::DoorEnd::returned) {
            if(*end==app::DoorEnd::launch_failed || *end==app::DoorEnd::unavailable)
                return "NetMail Center could not start. Check the Door settings and files.";
            return {};
        }
        if(!fs::exists(exchange.dir/"selection")) return "";
        const auto rows=nmc::records(exchange.dir/"selection",256);
        if(rows.size()!=1 || rows.front().size()!=3) return "Invalid Door recipient.";
        const auto& r=rows.front();
        const auto address=app::parse_ftn_address(r[1]);
        if(!address || !nmc::valid({r[0],r[1],r[2]})) return "Invalid Door recipient.";
        const auto live=compose.actor();
        if(!live || live->account!=actor->account) return {};
        const auto choices=store.ftn_message_networks(*live);
        if(!choices || !choices.value) return "The FTN network is unavailable.";
        const auto network=std::find_if(choices.value->begin(),choices.value->end(),
            [&](const auto& n){return n.code==r[0];});
        if(network==choices.value->end()) return "The selected FTN network is no longer enabled.";
        app::MessageTarget target;
        target.kind=app::MessageKind::private_ftn;
        target.remote=app::MessageRemoteTarget{network->code,network->source_aka,app::format_ftn_address(*address),r[2]};
        const auto result=app::compose_local_message_detail(compose,target,r[2],from);
        if(result==app::MessageComposeOutcome::saved || result==app::MessageComposeOutcome::discarded) continue;
        return result==app::MessageComposeOutcome::failed?std::nullopt:std::optional<std::string>("");
      }
    } catch(const std::exception&) {
        return "NetMail Center could not read its session data. Check its data folder.";
    }
}
}

