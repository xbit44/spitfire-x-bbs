#include "fixture_paths.hpp"
#include "sfx/platform/win32/portable_file_bindings.hpp"
#include "sfx/platform/win32/installation_security.hpp"
#include "sfx/platform/win32/portable_key_store.hpp"
#include "sfx/platform/win32/storage_dacl_policy.hpp"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <cwctype>
#include <sodium.h>
namespace win=sfx::platform::win32;namespace fs=std::filesystem;namespace app=sfx::application;
unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
std::vector<std::uint8_t> read(const fs::path& path){std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
void write(const fs::path& path,std::string_view value){std::ofstream out(path,std::ios::binary|std::ios::trunc);out.write(value.data(),value.size());check(bool(out),"owned synthetic bytes written");}
bool same(const app::FileObjectIdentity& a,const app::FileObjectIdentity& b){return a.volume==b.volume&&a.file_id==b.file_id;}
win::installation::Handle open(const fs::path& path,DWORD access=GENERIC_READ,DWORD sharing=FILE_SHARE_READ){win::installation::Handle h(CreateFileW(path.c_str(),access,sharing,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));check(h.get()!=INVALID_HANDLE_VALUE,"actual owned native file handle");return h;}
app::FileObjectIdentity raw(HANDLE file){return {std::to_string(win::installation::volume_serial(file)),std::to_string(win::installation::file_id(file))};}
app::FileObjectIdentity logical(const fs::path& path){auto h=open(path);return win::portable_logical_file_identity(path,h.get());}
bool ready(const win::PortableFileBindingResult& value){if(value.state!=win::PortableFileBindingState::ready)for(const auto& message:value.diagnostics)std::cerr<<message<<'\n';return value.state==win::PortableFileBindingState::ready&&value.published;}
int main(int argc,char** argv)try{
    check(argc==2,"new file-binding fixture required");auto root=fs::absolute(argv[1]).lexically_normal();root.make_preferred();const auto prefix=(sfx::test::fixture_checkout() / L"build/section16-portable-r1/file-binding-fixtures").make_preferred().native();check(root.native().rfind(prefix+L"\\",0)==0&&!fs::exists(root),"new contained file-binding fixture only");fs::create_directories(root);const auto owner=win::current_process_user_sid_string();check(win::WindowsStorageDaclPolicy(owner).apply(root,win::StorageDaclObjectKind::directory).succeeded(),"private native fixture root");
    const auto original=root/L"original";for(const auto* leaf:{L"Config",L"Files/Area",L"FTN/Processed",L"Data/FileIntake",L"Data/FileRemoved",L"Work",L"Logs"})fs::create_directories(original/leaf);check(static_cast<bool>(win::create_portable_board_key(original,owner)),"explicit synthetic board key");
    const std::string bytes="same controlled payload bytes";const auto source_file=original/L"Files/Area/example.dat";write(source_file,bytes);write(original/L"Data/FileIntake/staged.bin","staged durable upload");write(original/L"FTN/Processed/retained.pkt","retained native FTN original");write(original/L"Work/foreign.tmp","unknown Work file stays outside identity mapping");const auto unknown_before=read(original/L"Work/foreign.tmp");
    const auto first_key=read(original/L"Config/board.key");
    check(win::portable_file_initialization_pending(original),"key publication retains original-root namespace initialization proof");
    const auto interrupted=win::refresh_portable_file_snapshot(original,owner,false,{},[]{return true;});
    check(!interrupted.published&&win::portable_file_initialization_pending(original)&&read(original/L"Config/board.key")==first_key,"interrupted first namespace retains original key and retry proof");
    const auto early_copy=root/L"interrupted-copy";fs::copy(original,early_copy,fs::copy_options::recursive);
    check(!win::portable_file_initialization_pending(early_copy)&&!win::refresh_portable_file_snapshot(early_copy,owner).published,"copied initial proof cannot invent the lost original namespace");
    auto source=open(source_file);const auto original_id=raw(source.get());source.reset();const auto initial=win::refresh_portable_file_snapshot(original,owner);check(ready(initial)&&initial.recorded==3&&initial.deferred==0,"original-host retry publishes namespace without resetting key");
    check(!win::portable_file_initialization_pending(original)&&read(original/L"Config/board.key")==first_key,"successful initialization consumes retry authority and keeps exact key");
    check(same(logical(source_file),original_id),"original logical namespace unchanged");const auto key_before=read(original/L"Config/board.key");
    const auto copy_to=[&](const fs::path& from,const wchar_t* leaf){const auto target=root/leaf;check(!fs::exists(target),"new copy destination");fs::create_directory(target);fs::copy(from,target,fs::copy_options::recursive);return target;};
    const auto copied=copy_to(original,L"copied");const auto file=copied/L"Files/Area/example.dat";auto copied_handle=open(file);const auto copied_raw=raw(copied_handle.get());copied_handle.reset();check(!same(original_id,copied_raw),"real copied file has a new physical ID");check(win::configure_portable_file_bindings(copied).state==win::PortableFileBindingState::different_host,"copied snapshot cannot silently claim current-host namespace");
    const auto prepared=win::prepare_copied_file_bindings(copied,owner);check(ready(prepared)&&prepared.recorded==3&&prepared.deferred==0&&same(logical(file),original_id),"copied verified objects retain original logical IDs");check(read(copied/L"Config/board.key")==key_before,"file binding preparation preserves original board key");
    check(win::resolve_portable_owned_path(copied,source_file)==file,"SFX-owned configured path resolves against copied root");check(win::resolve_portable_owned_path(copied,fs::path(L"Z:/external/door.exe"))==fs::path(L"Z:/external/door.exe"),"deliberate external path not rewritten");
    auto mixed=source_file.native();std::transform(mixed.begin(),mixed.end(),mixed.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
    check(!_wcsicmp(win::resolve_portable_owned_path(copied,fs::path(mixed)).c_str(),fs::path(file).make_preferred().c_str()),"native mixed-case saved root resolves to current copy without probing old root");
    std::replace(mixed.begin(),mixed.end(),L'\\',L'/');check(!_wcsicmp(win::resolve_portable_owned_path(copied,fs::path(mixed)).c_str(),fs::path(file).make_preferred().c_str()),"mixed-case forward-slash saved absolute root resolves to current copy");
    mixed=file.native();std::transform(mixed.begin(),mixed.end(),mixed.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});auto mixed_handle=open(fs::path(mixed));check(same(win::portable_logical_file_identity(fs::path(mixed),mixed_handle.get()),original_id),"real mixed-case current handle retains mapped logical identity");mixed_handle.reset();
    bool dot_refused{};try{(void)win::resolve_portable_owned_path(copied,fs::path(L"Files/../Data"));}catch(...){dot_refused=true;}check(dot_refused,"resolver cannot normalize away a forbidden relative alias before path admission");
    dot_refused=false;try{(void)win::resolve_portable_owned_path(copied,original/L"Files/../Data");}catch(...){dot_refused=true;}check(dot_refused,"absolute old-root aliases are refused before extracting a rebased path");
    auto lock=open(file,GENERIC_WRITE,0);const auto partial=win::refresh_portable_file_snapshot(copied,owner);check(ready(partial)&&partial.deferred>0,"unreadable mapped file is scoped and inactive; other durable objects still publish");lock.reset();
    const auto retry=win::refresh_portable_file_snapshot(copied,owner);check(ready(retry)&&same(logical(file),original_id),"failed refresh then retry retains original logical identity");
    const auto third=copy_to(copied,L"third-root");const auto third_file=third/L"Files/Area/example.dat";fs::rename(third_file,third/L"payload.before-fault");const auto incomplete=win::prepare_copied_file_bindings(third,owner);check(ready(incomplete)&&incomplete.deferred>0,"missing copied object preserves its original proof without a whole-board lock");
    fs::copy_file(third/L"payload.before-fault",third_file);const auto stopped_refresh=win::refresh_portable_file_snapshot(third,owner);check(ready(stopped_refresh)&&stopped_refresh.deferred>0,"ordinary stopped refresh retains unresolved original proof after bytes are restored");
    const auto restored=win::prepare_copied_file_bindings(third,owner);check(ready(restored)&&same(logical(third_file),original_id),"partial prepare then restore and retry preserves original identity through intervening refresh");
    const auto another=copy_to(third,L"another-root");check(ready(win::prepare_copied_file_bindings(another,owner))&&same(logical(another/L"Files/Area/example.dat"),original_id),"second recovery generation preserves logical identity without either previous root");
    check(win::configure_portable_file_bindings(copied).state==win::PortableFileBindingState::ready,"return to controlled current copy");
    const auto before_cancel=read(copied/L"Config/file-identities.v1");const auto cancelled=win::refresh_portable_file_snapshot(copied,owner,false,{},[]{return true;});check(!cancelled.published&&read(copied/L"Config/file-identities.v1")==before_cancel,"cancel retains exact usable prior snapshot");
    auto metadata_pin=open(copied/L"Config/file-identities.v1");const auto denied=win::refresh_portable_file_snapshot(copied,owner);check(!denied.published&&read(copied/L"Config/file-identities.v1")==before_cancel,"failed atomic publication preserves prior generation");metadata_pin.reset();check(ready(win::refresh_portable_file_snapshot(copied,owner)),"publication retry succeeds without source history reset");
    const auto temporary=root/L"replacement-source";write(temporary,bytes);auto removed=open(file,GENERIC_READ|DELETE);const auto old_logical=win::portable_logical_file_identity(file,removed.get());FILE_DISPOSITION_INFO dispose{TRUE};check(SetFileInformationByHandle(removed.get(),FileDispositionInfo,&dispose,sizeof(dispose))!=FALSE,"owned delete requested");removed.reset();check(!fs::exists(file),"owned deletion confirmed absent");win::record_portable_removed_file(file,old_logical);
    fs::copy_file(temporary,file);auto fresh=open(file);const auto new_id=raw(fresh.get());win::record_portable_new_file(file,fresh.get());fresh.reset();check(!same(new_id,old_logical),"same filename and identical bytes are a new physical namespace object");check(ready(win::refresh_portable_file_snapshot(copied,owner))&&same(logical(file),new_id),"confirmed remove/re-import cannot inherit old logical identity");
    const auto replacement_copy=copy_to(copied,L"replacement-copy");check(ready(win::prepare_copied_file_bindings(replacement_copy,owner))&&same(logical(replacement_copy/L"Files/Area/example.dat"),new_id),"replacement's active journal identity survives its own recovery copy");
    const auto bad=copy_to(copied,L"tampered-snapshot");auto tampered=read(bad/L"Config/file-identities.v1");tampered[tampered.size()/2]^=1;write(bad/L"Config/file-identities.v1",{reinterpret_cast<const char*>(tampered.data()),tampered.size()});check(!win::prepare_copied_file_bindings(bad,owner).published&&read(bad/L"Config/file-identities.v1")==tampered,"authenticated metadata alteration refused without overwriting evidence");
    const auto pin_test=copy_to(copied,L"pin-test");const auto moved=root/L"pin-test-moved";check(pin_test.native().rfind(root.native()+L"\\",0)==0&&moved.native().rfind(root.native()+L"\\",0)==0&&!fs::exists(moved),"both native rename fault targets contained in this new fixture");unsigned callbacks{};bool attempted{},blocked{};
    const auto pinned=win::prepare_copied_file_bindings(pin_test,owner,[&]{if(++callbacks==3){attempted=true;blocked=MoveFileExW(pin_test.c_str(),moved.c_str(),MOVEFILE_WRITE_THROUGH)==FALSE;}return false;});check(ready(pinned)&&attempted&&blocked&&fs::exists(pin_test)&&!fs::exists(moved),"actual directory read pins block ancestor replacement while bytes are checked");
    const auto archived=L"FTN/Bad/missing.mo0";
    const auto alternate=L"FTN/Bad/missing-alternate.mo0";
    fs::create_directories(original/L"FTN/Bad");
    write(original/archived,bytes);
    const auto capture=win::refresh_portable_file_snapshot(original,owner);
    check(ready(capture)&&capture.deferred==0,"capture the archived original alongside other files");
    const auto identity=logical(original/archived);
    app::FilePayloadIdentity expected{bytes.size(),{},identity.volume,identity.file_id};
    check(crypto_hash_sha256(expected.sha256.data(),
        reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size())==0,"exact archived digest");
    unsigned commits{};
    const auto commit=[&]{++commits;};
    const auto retire=[&](bool acknowledged){win::retire_missing_ftn_file_identity(original,owner,expected,archived,alternate,acknowledged,commit);};
    bool refused{};
    try{retire(false);}catch(...){refused=true;}
    check(refused&&!commits&&fs::exists(original/archived),"present original is preserved");
    check(fs::remove(original/archived),"remove only the synthetic archived original out of band");
    const auto deferred=win::refresh_portable_file_snapshot(original,owner);
    check(ready(deferred)&&deferred.deferred==1,"missing archived original is retained as unresolved");
    const auto warning=win::configure_portable_file_bindings(original);
    check(warning.first_unresolved_path=="FTN/Bad/missing.mo0","runtime can name the exact unresolved path");
    const auto snapshot_before=read(original/L"Config/file-identities.v1");
    auto snapshot_hold=open(original/L"Config/file-identities.v1");
    refused=false;
    try{retire(false);}catch(...){refused=true;}
    check(refused&&commits==1&&read(original/L"Config/file-identities.v1")==snapshot_before,
        "interrupted retirement keeps the exact file record after the receipt commit");
    snapshot_hold.reset();
    retire(true);
    const auto after=win::configure_portable_file_bindings(original);
    check(after.state==win::PortableFileBindingState::ready&&after.deferred==0&&after.recorded==initial.recorded,
        "retry closes only the selected missing record");
    retire(true);
    check(commits==2&&same(logical(source_file),original_id),"finished retirement is idempotent and unrelated identity is preserved");
    check(read(original/L"Config/board.key")==key_before&&read(original/L"Work/foreign.tmp")==unknown_before,"original key and unknown work exact after every fault");
    std::cout<<"PASS "<<checks<<" native copied-file identity/pins/partial-history/retry/identical-replacement checks; component only, product journal integration separate\n";return 0;
}catch(const std::exception& error){std::cerr<<"FAIL "<<checks<<": "<<error.what()<<'\n';return 1;}
