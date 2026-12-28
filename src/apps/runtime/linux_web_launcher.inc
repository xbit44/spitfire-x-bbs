// Native launcher: no shell command construction, no browser password, and no
// BBS lifecycle command. The private owner credential is never given to xdg-open.
class BrowserLaunchError final : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::optional<std::string> local_launch_url(const std::filesystem::path& root,bool status_only=false){
    try{
        const auto directory=host::open_owned_directory(root/"management");
        const auto bytes=host::read_private_file(directory.get(),"web-launcher.v1",512);
        auto record=Json::parse(bytes.begin(),bytes.end());require_keys(record,{"version","port","owner"});
        if(record.at("version")!=1||!record.at("port").is_number_integer())return {};
        const auto port=record.at("port").get<int>();if(port<1024||port>65535)return {};
        const auto owner=record.at("owner").get<std::string>();if(owner.size()!=64)return {};
        const auto origin="http://127.0.0.1:"+std::to_string(port);
        httplib::Client client("127.0.0.1",port);client.set_connection_timeout(1);client.set_read_timeout(2);client.set_write_timeout(2);
        Json body={{"owner",owner}};if(status_only)body["status"]=true;
        const auto response=client.Post("/api/local-launch",{{"Origin",origin}},body.dump(),"application/json");
        if(!response||response->status!=200||response->body.size()>256)return {};
        const auto value=Json::parse(response->body);
        if(status_only)return "sfxweb PID "+std::to_string(value.at("pid").get<int>())+"  "+origin+
            (value.at("online").get<bool>()?"  BBS running":"  BBS not online");
        require_keys(value,{"token"});const auto token=value.at("token").get<std::string>();
        if(token.size()!=64||token.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
        return origin+"/#launch="+token;
    }catch(const std::exception&){return {};}
}
std::string storage_reason(std::string_view reason){
    if(reason=="database_local_storage_required")return "Cannot verify local storage for data/sfx.db. SQLite WAL requires local shared memory. Use local storage for data, even if network file locks work.";
    if(reason=="storage_fcntl_failed")return "The required fcntl byte-range locks did not work between processes. Check filesystem locking.";
    if(reason=="storage_flock_failed")return "The required flock installation lock failed. Check filesystem locking.";
    if(reason=="storage_sync_failed"||reason=="storage_directory_sync_failed")return "Cannot safely flush file or directory changes. Check free space and filesystem sync support.";
    if(reason=="storage_replace_failed")return "Cannot atomically replace a private file. Check permissions and rename support.";
    return "Private file check failed ("+std::string(reason)+"). Check directory ownership, write access and free space.";
}
void verify_startup_layout(const std::filesystem::path& root){
    try { host::layout::require_current(root); }
    catch(const std::exception& failure){
        // The layout check can reject an existing private directory before
        // the write probes run. Only record it in an already trusted log tree.
        try {
            const auto checked=[&](const auto& path){
                try{return host::open_owned_directory(path);}
                catch(...){std::cerr<<"Cannot open "<<path.string()<<". Check ownership, use a real directory and set mode 0700.\n";throw;}
            };
            const auto pin=checked(root);
            const auto config=checked(root/"config");
            const auto marker=[&]{
                try{return host::read_private_file(config.get(),"linux-layout.v1",128);}
                catch(...){std::cerr<<"Check "<<(root/"config/linux-layout.v1").string()<<". Use the original marker owned by the board account with mode 0600.\n";throw;}
            }();
            if(std::string(marker.begin(),marker.end())=="SFX-LINUX-LAYOUT-1\nlinux-lowercase-v1\n"){
                std::string message="Layout check failed";
                for(const auto* leaf:{"data","management","bin","docs","work","backup","files","ftn","logs","web","display","doors","botgate","node","service"}){
                    struct stat st{};
                    if(fstatat(pin.get(),leaf,&st,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT)continue;
                    try{(void)host::open_owned_directory(root/leaf,std::string_view(leaf)!="docs");}
                    catch(...){message+=" at "+(root/leaf).string();break;}
                }
                const std::string_view code=failure.what();
                if(code=="database_local_storage_required")message+=". "+storage_reason(code);
                else if(code=="private_directory_permissions")message+=". Use the board account. Set private folders to 0700. docs may be 0755 and must not be writable by others.";
                else message+=". Check directory names, private permissions and layout marker.";
                std::cerr<<message<<'\n';
                (void)host::open_owned_directory(root/"logs");
                rt::system_log::write(root,{},message,"ERROR");
            }
        } catch (...) {}
        throw;
    }
}
void prepare_storage(const std::filesystem::path& root){
    verify_startup_layout(root);
    const auto pin=host::open_owned_directory(root);
    if(mkdirat(pin.get(),"logs",0700)!=0&&errno!=EEXIST)throw std::runtime_error("storage_logs_create_failed");
    (void)host::open_owned_directory(root/"logs");
    auto folder=root;
    try {
        for(const auto* leaf:{"","config","logs","management","data"}){
            folder=*leaf?root/leaf:root;
            struct stat st{};
            if(*leaf&&fstatat(pin.get(),leaf,&st,AT_SYMLINK_NOFOLLOW)<0&&errno==ENOENT){
                if(std::string_view(leaf)=="data"&&!host::startup_local_storage(pin.get()))
                    throw std::runtime_error("database_local_storage_required");
                continue;
            }
            const auto directory=host::open_owned_directory(folder);
            if(!host::startup_local_storage(directory.get())){
                const std::string message="Local filesystem could not be verified at "+folder.string()+". Check network lock behavior and keep the database local.";
                std::cerr<<"Warning: "<<message<<'\n';rt::system_log::write(root,{},message,"WARN");
            }
            host::probe_storage(directory.get());
        }
    } catch(const std::exception& error){
        const auto message=folder.string()+": "+storage_reason(error.what());
        std::cerr<<message<<'\n';rt::system_log::write(root,{},message,"ERROR");throw;
    }
}
int launch_browser(const std::filesystem::path& root,const std::filesystem::path& tzdata,bool print_url){
    if(geteuid()==0||!root.is_absolute()||!tzdata.is_absolute())throw std::runtime_error("launcher_context_invalid");
    verify_startup_layout(root);
    const auto root_pin=host::open_owned_directory(root);
    if(mkdirat(root_pin.get(),"management",0700)!=0&&errno!=EEXIST)throw std::runtime_error("launcher_management_unavailable");
    (void)host::open_owned_directory(root/"management");
    host::InstallationLock launch_lock;
    if(!launch_lock.acquire(root/"management","web-launcher.lock"))throw std::runtime_error("another_launcher_is_opening");
    auto url=local_launch_url(root);
    if(!url){
        prepare_storage(root);
        const auto directory=host::open_owned_directory(root/"logs");
        // Open and validate the exact log inode before forking. Never follow a
        // substituted link or append to another account's file.
        host::FileDescriptor log(openat(directory.get(),"web-start.log",O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600));
        if(!log||!host::private_regular_file(log.get(),16U*1024U*1024U))throw std::runtime_error("launcher_log_unavailable");
        const auto executable=current_executable().string();
        const auto root_text=root.string(),zone_text=tzdata.string();
        const auto child=fork();if(child<0)throw std::runtime_error("launcher_start_failed");
        if(child==0){
            if(setsid()<0)_exit(126);
            const int null=open("/dev/null",O_RDONLY|O_CLOEXEC);if(null<0||dup2(null,STDIN_FILENO)<0||dup2(log.get(),STDOUT_FILENO)<0||dup2(log.get(),STDERR_FILENO)<0)_exit(126);
            close(null);
            execl(executable.c_str(),executable.c_str(),"--root",root_text.c_str(),"--tzdata",zone_text.c_str(),"--port","0",static_cast<char*>(nullptr));_exit(127);
        }
        // A second owner cannot take over a healthy running board. A slow or
        // failed launch is reported; the launcher never kills/restarts Runtime.
        const auto began=std::chrono::steady_clock::now();
        const auto deadline=began+std::chrono::seconds(180);
        auto report=began+std::chrono::seconds(10);
        while(!url&&std::chrono::steady_clock::now()<deadline){
            int status{};const auto ended=waitpid(child,&status,WNOHANG);
            if(ended==child || (ended<0 && errno!=EINTR))break;
            const auto now=std::chrono::steady_clock::now();
            if(now>=report) {
                std::cerr<<"Waiting for management startup ("
                    <<std::chrono::duration_cast<std::chrono::seconds>(now-began).count()<<" seconds). Check logs/web-start.log.\n";
                report=now+std::chrono::seconds(15);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));url=local_launch_url(root);
        }
        if(!url){rt::system_log::write(root,{},"Management did not become ready. See logs/web-start.log.","ERROR");throw std::runtime_error("launcher_web_not_ready");}
    }
    launch_lock.release();
    if(print_url){std::cout<<*url<<'\n';return 0;}
    const auto directory=host::open_owned_directory(root/"logs");
    host::FileDescriptor browser_log(openat(directory.get(),"browser-launch.log",
        O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600));
    if(!browser_log || !host::private_regular_file(browser_log.get(),UINT64_MAX))
        throw BrowserLaunchError("Cannot open the private logs/browser-launch.log. Use spitfire-x --print-url for a launch link.");
    if(ftruncate(browser_log.get(),0)!=0)
        throw BrowserLaunchError("Cannot reset logs/browser-launch.log. Use spitfire-x --print-url for a launch link.");
    const auto browser=fork();
    if(browser<0)throw BrowserLaunchError("Cannot start the desktop browser. Use spitfire-x --print-url for a launch link.");
    if(browser==0){
        if(!host::drop_child_capabilities() || dup2(browser_log.get(),STDOUT_FILENO)<0 ||
            dup2(browser_log.get(),STDERR_FILENO)<0)_exit(126);
        execlp("xdg-open","xdg-open",url->c_str(),static_cast<char*>(nullptr));
        _exit(127);
    }
    int status{};
    while(waitpid(browser,&status,0)<0){
        if(errno!=EINTR)throw BrowserLaunchError("Cannot verify desktop browser launch. See logs/browser-launch.log.");
    }
    if(!WIFEXITED(status)||WEXITSTATUS(status)!=0){
        const auto detail=WIFEXITED(status)?"exit code "+std::to_string(WEXITSTATUS(status)):
            "signal "+std::to_string(WTERMSIG(status));
        throw BrowserLaunchError("The desktop browser could not open ("+detail+"). "
            "See logs/browser-launch.log or run spitfire-x --print-url for a launch link.");
    }
    return 0;
}
int stop_management(const std::filesystem::path& root){
    if(geteuid()==0||!root.is_absolute())throw std::runtime_error("launcher_context_invalid");
    host::layout::require_current(root);
    const auto root_pin=host::open_owned_directory(root);
    const auto url=local_launch_url(root);
    if(!url){
        host::InstallationLock stopped;if(stopped.acquire(root,".sfx-runtime.lock")){std::cout<<"Management is already closed.\n";return 0;}
        throw std::runtime_error("Management could not be reached. No process was stopped.");
    }
    const auto fragment=url->find("/#launch=");if(fragment==std::string::npos)throw std::runtime_error("launcher_link_invalid");
    const auto origin=url->substr(0,fragment),token=url->substr(fragment+9);
    httplib::Client client(origin);client.set_connection_timeout(2);client.set_read_timeout(5);client.set_write_timeout(2);
    const auto session=client.Post("/api/launch",{{"Origin",origin}},Json{{"token",token}}.dump(),"application/json");
    if(!session||session->status!=200)throw std::runtime_error("Management authorization failed. Nothing was stopped.");
    const auto body=Json::parse(session->body);const auto csrf=body.at("csrf").get<std::string>();
    const auto cookie_value=session->get_header_value("Set-Cookie");const auto credential=cookie_value.substr(0,cookie_value.find(';'));
    const auto result=client.Post("/api/management/close",{{"Origin",origin},{"Cookie",credential},{"X-SFX-CSRF",csrf}},"{}","application/json");
    if(!result)throw std::runtime_error("The close result is unavailable. Check again before updating.");
    const auto closed=Json::parse(result->body);
    if(result->status!=200){std::cerr<<closed.value("detail","Management could not close.")<<'\n';return 1;}
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while(std::chrono::steady_clock::now()<deadline){host::InstallationLock stopped;if(stopped.acquire(root,".sfx-runtime.lock")){std::cout<<"Management is closed. You can update this installation.\n";return 0;}std::this_thread::sleep_for(std::chrono::milliseconds(100));}
    throw std::runtime_error("Management has not released this installation yet. Wait, then check again before updating.");
}
