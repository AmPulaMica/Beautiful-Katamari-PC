#pragma once
// Beautiful Katamari PC | standalone content setup for ReXGlue 0.15
// This header contains a reference digest only. No game assets are embedded.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifndef BK_PORTABLE_TEST
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace bk_setup {
namespace fs = std::filesystem;
inline constexpr char expected[] = "562e25174593942b4a6425cae9afa0e45c64d3711de58cd1a6772cdd916279f1";
inline constexpr wchar_t caption[] = L"Beautiful Katamari PC  |  Setup";
inline fs::path pending_dlc;
struct Cancelled {};
inline std::string utf8(const fs::path& p) {
  const auto s = p.u8string();
  return {reinterpret_cast<const char*>(s.data()),s.size()};
}
inline fs::path from_utf8(std::string_view s) {
  return fs::path(std::u8string(s.begin(),s.end()));
}

#ifndef BK_PORTABLE_TEST
inline fs::path exe_dir() {
  std::wstring name(32768, L'\0');
  auto n=GetModuleFileNameW(nullptr,name.data(),static_cast<DWORD>(name.size()));
  if (!n || n>=name.size()) throw std::runtime_error("Cannot locate beautiful_katamari.exe.");
  name.resize(n);
  return fs::path(name).parent_path();
}
inline bool linked(const fs::path& p) {
  const auto a=GetFileAttributesW(p.c_str());
  if (a==INVALID_FILE_ATTRIBUTES) throw std::runtime_error("Cannot inspect a file in the selected folder.");
  return (a&FILE_ATTRIBUTE_REPARSE_POINT)!=0;
}
inline std::string sha256(const fs::path& p) {
  struct Handles {
    BCRYPT_ALG_HANDLE alg{};
    BCRYPT_HASH_HANDLE hash{};
    ~Handles() {
      if (hash) BCryptDestroyHash(hash);
      if (alg) BCryptCloseAlgorithmProvider(alg,0);
    }
  } h;
  if (BCryptOpenAlgorithmProvider(&h.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0 ||
      BCryptCreateHash(h.alg,&h.hash,nullptr,0,nullptr,0,0)<0)
    throw std::runtime_error("Windows could not start SHA-256 verification.");
  std::ifstream in(p,std::ios::binary);
  std::vector<unsigned char> chunk(65536);
  while (in) {
    in.read(reinterpret_cast<char*>(chunk.data()),static_cast<std::streamsize>(chunk.size()));
    const auto n=static_cast<ULONG>(in.gcount());
    if (n && BCryptHashData(h.hash,chunk.data(),n,0)<0)
      throw std::runtime_error("Could not verify default.xex.");
  }
  std::array<unsigned char,32> bytes{};
  if (!in.eof() || in.bad() || BCryptFinishHash(h.hash,bytes.data(),32,0)<0)
    throw std::runtime_error("Could not read default.xex.");
  std::string out;
  for (auto v:bytes) {
    constexpr char hex[]="0123456789abcdef";
    out+=hex[v>>4]; out+=hex[v&15];
  }
  return out;
}

struct Com {
  HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
  Com() {
    if (FAILED(hr)) throw std::runtime_error("Windows could not open the setup dialog.");
  }
  ~Com() { CoUninitialize(); }
};
template<class T> struct Owner {
  T* ptr{};
  ~Owner() { if (ptr) ptr->Release(); }
  T* operator->() const { return ptr; }
};
inline int prompt(const std::wstring& msg, UINT flags, HWND owner=nullptr) {
  const auto answer=MessageBoxW(owner,msg.c_str(),caption,flags|MB_SETFOREGROUND);
  if (!answer || answer==IDCANCEL) throw Cancelled{};
  return answer;
}
inline void error_box(const std::exception& e) {
  const auto s=from_utf8(e.what()).wstring();
  MessageBoxW(nullptr,s.c_str(),caption,MB_ICONERROR|MB_OK|MB_SETFOREGROUND);
}
inline fs::path pick(const wchar_t* title) {
  Owner<IFileOpenDialog> dlg;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                              IID_IFileOpenDialog,reinterpret_cast<void**>(&dlg.ptr))))
    throw std::runtime_error("Unable to open the Windows folder picker.");
  FILEOPENDIALOGOPTIONS flags{};
  if (FAILED(dlg->GetOptions(&flags)) ||
      FAILED(dlg->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT)))
    throw std::runtime_error("Unable to configure the Windows folder picker.");
  dlg->SetTitle(title);
  dlg->SetOkButtonLabel(L"Use this folder");
  const auto hr=dlg->Show(nullptr);
  if (hr==HRESULT_FROM_WIN32(ERROR_CANCELLED)) throw Cancelled{};
  Owner<IShellItem> item;
  PWSTR name=nullptr;
  if (FAILED(hr) || FAILED(dlg->GetResult(&item.ptr)) ||
      FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&name)) || !name)
    throw std::runtime_error("Could not read the selected folder.");
  std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> mem(name,&CoTaskMemFree);
  return fs::path(mem.get());
}
struct Progress {
  Owner<IProgressDialog> dialog;
  Progress() {
    if (FAILED(CoCreateInstance(CLSID_ProgressDialog,nullptr,CLSCTX_INPROC_SERVER,
                                IID_IProgressDialog,reinterpret_cast<void**>(&dialog.ptr))))
      throw std::runtime_error("Cannot display copy progress. Choose the option to use the original folder.");
    dialog->SetTitle(caption);
    dialog->SetLine(1,L"Copying game files",FALSE,nullptr);
    dialog->SetCancelMsg(L"Cleaning up the unfinished copy...",nullptr);
    dialog->StartProgressDialog(nullptr,nullptr,PROGDLG_AUTOTIME,nullptr);
  }
  ~Progress() { dialog->StopProgressDialog(); }
  void operator()(std::uintmax_t done,std::uintmax_t total,const fs::path& name) {
    if (dialog->HasUserCancelled()) throw Cancelled{};
    dialog->SetLine(2,name.filename().c_str(),FALSE,nullptr);
    dialog->SetProgress64(done,total);
  }
};
inline void replace_link(const fs::path& from,const fs::path& to) {
  if (!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
    throw std::runtime_error("Could not save your game location. Use a writable installation folder.");
}
inline std::string tag() {
  return std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
}
#else
std::string sha256(const fs::path&);
bool linked(const fs::path&);
std::string tag();
void replace_link(const fs::path&,const fs::path&);
#endif

inline void validate(const fs::path& dir) {
  if (dir.empty() || !fs::is_directory(dir))
    throw std::runtime_error("The game folder is missing. Select the extracted USA game folder.");
  for (const char* item:{"default.xex","d02.dat","d03.dat","d04.dat","d05.dat"}) {
    const auto p=dir/item;
    if (!fs::is_regular_file(p) || fs::file_size(p)==0)
      throw std::runtime_error(std::string("Missing or empty ")+item+". Select the extracted USA game folder.");
  }
  if (!fs::is_directory(dir/"data") || fs::is_empty(dir/"data"))
    throw std::runtime_error("The game needs a populated data folder beside default.xex.");
  if (sha256(dir/"default.xex")!=expected)
    throw std::runtime_error("This default.xex differs from the USA version used to build this port. Select a matching game dump.");
}

struct Stage {
  fs::path dir;
  explicit Stage(const fs::path& root):dir(root/(".bk-setup-"+tag())) {
    if (!fs::create_directory(dir)) throw std::runtime_error("Could not create a temporary setup folder.");
  }
  ~Stage() {
    if (!dir.empty()) {
      std::error_code ec;
      fs::remove_all(dir,ec);
    }
  }
};
inline fs::path link_path(const fs::path& root) { return root/"bk-game-path.txt"; }
inline fs::path read_link(const fs::path& root) {
  const auto p=link_path(root);
  if (!fs::exists(p)) return {};
  if (!fs::is_regular_file(p) || linked(p) || fs::file_size(p)>131072)
    throw std::runtime_error("Check bk-game-path.txt in the installation folder.");
  std::ifstream file(p,std::ios::binary);
  std::string magic,s;
  if (!std::getline(file,magic) || magic!="BK-GAME-1" || !std::getline(file,s) ||
      s.find('\0')!=std::string::npos || !from_utf8(s).is_absolute())
    throw std::runtime_error("The saved game location is invalid. Move bk-game-path.txt aside and retry.");
  return from_utf8(s);
}
inline void remember(const fs::path& root,const fs::path& source) {
  const auto dir=fs::absolute(source);
  validate(dir);
  if (read_link(root)==dir) return;
  Stage stage(root);
  const auto file=stage.dir/"path.tmp";
  std::ofstream out(file,std::ios::binary);
  out<<"BK-GAME-1\n"<<utf8(dir)<<"\n";
  out.close();
  if (!out) throw std::runtime_error("Cannot write the game location beside the EXE.");
  replace_link(file,link_path(root));
}
inline fs::path locate(const fs::path& root) {
  const auto saved=read_link(root);
  const auto path=saved.empty()?root/"game":saved;
  if (!fs::exists(path)) return {};
  validate(path);
  return path;
}
template<class Report>
inline fs::path import_game(const fs::path& root,const fs::path& source,Report&& report) {
  validate(source);
  const auto src=fs::canonical(source);
  const auto dst=root/"game";
  if (fs::exists(dst)) {
    if (fs::equivalent(src,dst)) return dst;
    throw std::runtime_error("The game folder already exists. Choose the in-place option or move the existing game folder aside.");
  }
  for (auto p=fs::canonical(root);;p=p.parent_path()) {
    if (fs::equivalent(p,src))
      throw std::runtime_error("The EXE is inside the selected dump. Use the folder in place instead.");
    if (p==p.root_path()) break;
  }
  struct Entry {fs::path rel; std::uintmax_t size; bool folder;};
  std::vector<Entry> list;
  std::uintmax_t total=0;
  for (const auto& entry:fs::recursive_directory_iterator(src)) {
    const auto& p=entry.path();
    if (linked(p) || (!entry.is_regular_file() && !entry.is_directory()))
      throw std::runtime_error("The dump contains a link or special file. Use the folder in place instead.");
    const auto n=entry.is_directory()?0:entry.file_size();
    list.push_back({p.lexically_relative(src),n,entry.is_directory()});
    total+=n;
  }
  if (fs::space(root).available<total) throw std::runtime_error("Not enough disk space. Use the folder in place instead.");
  Stage stage(root);
  std::vector<char> buffer(2*1024*1024);
  std::uintmax_t done=0;
  for (const auto& e:list) {
    auto output=stage.dir/e.rel;
    if (e.folder) { fs::create_directory(output); continue; }
    report(done,total,e.rel);
    std::ifstream in(src/e.rel,std::ios::binary);
    std::ofstream out(output,std::ios::binary);
    if (!in || !out) throw std::runtime_error("Unable to open a game file for copying.");
    std::uintmax_t remaining=e.size;
    while (remaining) {
      auto n=static_cast<std::streamsize>((std::min<std::uintmax_t>)(remaining,buffer.size()));
      if (!in.read(buffer.data(),n) || !out.write(buffer.data(),n))
        throw std::runtime_error("A game file could not be copied. Check disk space and file permissions.");
      remaining-=n; done+=n;
      report(done,total,e.rel);
    }
    out.close();
    if (!out || fs::file_size(output)!=e.size || fs::file_size(src/e.rel)!=e.size)
      throw std::runtime_error("The game copy is incomplete. Please try again.");
  }
  validate(stage.dir);
  if (fs::exists(dst)) throw std::runtime_error("Another setup created the game folder. Please retry.");
  fs::rename(stage.dir,dst);
  stage.dir.clear();
  return dst;
}

#ifndef BK_PORTABLE_TEST
inline fs::path wizard(const fs::path& root,fs::path game,bool force) {
  if (!force && !game.empty()) return game;
  Com com;
  if (!game.empty()) {
    if (prompt(L"Keep using this game folder?\n\n"+game.wstring()+
        L"\n\nYes continues to optional DLC. No selects a different folder.",
        MB_YESNOCANCEL|MB_ICONQUESTION)==IDNO) game.clear();
  }
  while (game.empty()) {
    auto chosen=pick(L"Beautiful Katamari (USA)  |  Select the extracted folder containing default.xex");
    try {
      validate(chosen);
      const auto dst=root/"game";
      if (!fs::exists(dst) && !fs::exists(link_path(root))) {
        int action=prompt(L"Game verified. Copy the entire selected folder into your installation?\n\n"+
          chosen.wstring()+L"\n\nYes copies it to\n"+dst.wstring()+
          L"\n\nNo saves the current location and uses the files in place. Keep that folder where it is.",
          MB_YESNOCANCEL|MB_ICONQUESTION);
        if (action==IDYES) {
          Progress progress;
          game=import_game(root,chosen,progress);
          break;
        }
      } else {
        prompt(L"Setup will remember this folder and use the game files in place. Existing game files will stay untouched.\n\n"+
            chosen.wstring(),MB_OKCANCEL|MB_ICONINFORMATION);
      }
      remember(root,chosen);
      game=chosen;
    } catch (const std::exception& e) {
      prompt(from_utf8(e.what()).wstring()+L"\n\nChoose Retry to select a game folder.",MB_RETRYCANCEL|MB_ICONWARNING);
    }
  }
  const int add=prompt(L"Add optional Xbox LIVE DLC?\n\nChoose Yes to select one folder containing your original add-on packages. Setup checks its subfolders too. Keep the packages in that location.\n\nChoose No to play now. Reopen setup later with --standalone-setup.",
                       MB_YESNO|MB_ICONQUESTION);
  if (add==IDYES) {
    try { pending_dlc=pick(L"Beautiful Katamari  |  Select the folder containing the original Xbox LIVE packages"); }
    catch (const Cancelled&) { /* Optional DLC cancelled. Keep the verified game. */ }
  }
  return game;
}

inline void dlc_result(unsigned added,unsigned existing,unsigned failed,bool scan_error) {
  const bool warn=scan_error || failed || !(added+existing);
  const auto summary=L"New packages    "+std::to_wstring(added)+
    L"\nAlready installed    "+std::to_wstring(existing)+L"\nFailed    "+std::to_wstring(failed);
  std::wstring note;
  if (scan_error) note=L"\n\nPart of the folder could not be scanned.";
  else if (!added && !existing && !failed) note=L"\n\nNo matching Beautiful Katamari add-ons were found.";
  if (warn) note+=L"\n\nRun --standalone-setup to try again.";
  else note=L"\n\nKeep the installed packages in their original locations.";
  MessageBoxW(nullptr,(summary+note).c_str(),L"Beautiful Katamari PC  |  DLC",
              MB_OK|MB_SETFOREGROUND|(warn?MB_ICONWARNING:MB_ICONINFORMATION));
}

template<class App>
int run(App& app,const rex::CLIArgList& args) {
  pending_dlc.clear();
  const auto launch=[&](const rex::CLIArgList& options) {
    if (app.Init(options) && app.LaunchTitle()) app.Run();
    return app.Shutdown();
  };
  const bool prepare=args.Has("prepare");
  const bool force=args.Has("standalone-setup");
  if (!prepare && !force && (args.Has("help") || args.Has("version") || args.Has("list-settings")))
    return launch(args);
  std::vector<std::string> pass;
  try {
    const auto root=exe_dir();
    if (prepare) {
      const auto in=args.Get("prepare");
      if (!in || in->empty()) throw std::runtime_error("Select an extracted USA game folder.");
      auto selected=fs::absolute(from_utf8(*in));
      validate(selected);
      if (fs::exists(root/"game")) validate(root/"game");
      else import_game(root,selected,[](auto done,auto total,const fs::path&){
        static int percent=-1;
        const int next=static_cast<int>(100*done/total);
        if (next!=percent) {
          percent=next;
          std::printf("progress %.2f Copying game files\n",next/100.0);
          std::fflush(stdout);
        }
      });
      return 0;
    }
    fs::path game;
    const auto all=args.GetAll();
    for (std::size_t i=0;i<all.size();++i) {
      const std::string_view a=all[i];
      if (a=="--standalone-setup" || a.starts_with("--standalone-setup=")) continue;
      if (a=="--game_data_root" || a=="--title.game_root") {
        if (i+1>=all.size() || all[i+1].empty() || all[i+1].starts_with("--"))
          throw std::runtime_error("The game root option needs a folder.");
        game=fs::absolute(from_utf8(all[++i]));
      } else if (a.starts_with("--game_data_root=") || a.starts_with("--title.game_root=")) {
        const auto value=a.substr(a.find('=')+1);
        if (value.empty()) throw std::runtime_error("The game root option needs a folder.");
        game=fs::absolute(from_utf8(value));
      } else pass.push_back(all[i]);
    }
    if (game.empty()) {
      try { game=locate(root); }
      catch (const std::exception& e) {
        prompt(from_utf8(e.what()).wstring()+L"\n\nSelect another game folder?",MB_OKCANCEL|MB_ICONWARNING);
      }
    } else validate(game);
    game=wizard(root,game,force);
    pass.push_back("--title.game_root="+utf8(game));
  } catch (const Cancelled&) {
    return 0;
  } catch (const std::exception& e) {
    if (prepare) { std::fprintf(stderr,"wrong-input game %s\n",e.what()); return 2; }
    error_box(e);
    return 1;
  }
  const auto options=rex::CLIArgList::Parse(pass);
  return launch(options);
}
#endif
} // namespace bk_setup
