#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shobjidl.h>

#include "generated/default/beautiful_katamari_init.h"
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include "bk_settings_menu.h"

// BK_AUDIO_V5: app-owned flags, registered before startup config loading.
REXCVAR_DEFINE_INT32(bk_master_volume, 100, "Audio", "Katamari master volume (percent)")
    .range(0, 100);
REXCVAR_DEFINE_BOOL(bk_master_mute, false, "Audio", "Katamari master mute");

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "user32.lib")

namespace fs = std::filesystem;

namespace {

bool IsValidGameFolder(const fs::path& path) {
    if (path.empty())
        return false;

    std::error_code ec;

    for (const auto* file : {
        "default.xex",
        "d02.dat",
        "d03.dat",
        "d04.dat",
        "d05.dat"
    }) {
        if (!fs::is_regular_file(path / file, ec))
            return false;
    }

    return fs::is_directory(path / "data", ec);
}

fs::path FromUtf8(const std::string& value) {
    return fs::path(
        std::u8string(value.begin(), value.end()));
}

fs::path PickGameFolder() {
    fs::path result;

    // Run the native dialog in its own COM STA.
    std::thread picker([&]() {
        HRESULT hr = CoInitializeEx(
            nullptr, COINIT_APARTMENTTHREADED);

        if (FAILED(hr))
            return;

        IFileOpenDialog* dialog = nullptr;

        hr = CoCreateInstance(
            CLSID_FileOpenDialog,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&dialog));

        if (SUCCEEDED(hr)) {
            DWORD options = 0;
            dialog->GetOptions(&options);

            dialog->SetOptions(
                options |
                FOS_PICKFOLDERS |
                FOS_FORCEFILESYSTEM |
                FOS_PATHMUSTEXIST |
                FOS_NOCHANGEDIR);

            dialog->SetTitle(
                L"Select Beautiful Katamari game folder");

            if (SUCCEEDED(dialog->Show(nullptr))) {
                IShellItem* item = nullptr;

                if (SUCCEEDED(dialog->GetResult(&item))) {
                    PWSTR path = nullptr;

                    if (SUCCEEDED(item->GetDisplayName(
                        SIGDN_FILESYSPATH, &path))) {
                        result = fs::path(path);
                        CoTaskMemFree(path);
                    }

                    item->Release();
                }
            }

            dialog->Release();
        }

        CoUninitialize();
    });

    picker.join();
    return result;
}

fs::path ReadRememberedPath(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    std::string value;
    std::getline(input, value);
    return FromUtf8(value);
}

bool RememberPath(
    const fs::path& file,
    const fs::path& folder) {

    std::ofstream output(
        file, std::ios::binary | std::ios::trunc);

    auto utf8 = folder.u8string();

    output.write(
        reinterpret_cast<const char*>(utf8.data()),
        static_cast<std::streamsize>(utf8.size()));

    output.close();
    return !output.fail();
}

void CreateDefaultConfig(const fs::path& file) {
    if (fs::exists(file))
        return;

    std::ofstream config(file);

    config
        << "# Beautiful Katamari PC\n"
        << "log_level = \"error\"\n"
        << "execute_unclipped_draw_vs_on_cpu = true\n"
        << "vsync = true\n"
        << "vulkan_allow_present_mode_immediate = false\n"
        << "vulkan_allow_present_mode_mailbox = false\n"
        << "vulkan_allow_present_mode_fifo_relaxed = false\n";
}

} // namespace

class KatamariWindowsApp : public rex::ReXApp {
public:
    using rex::ReXApp::ReXApp;

    static std::unique_ptr<rex::ui::WindowedApp> Create(
        rex::ui::WindowedAppContext& ctx) {

        return std::unique_ptr<KatamariWindowsApp>(
            new KatamariWindowsApp(
                ctx, "beautiful_katamari", PPCImageConfig));
    }

    void OnConfigurePaths(
        rex::PathConfig& paths) override {

        CreateDefaultConfig(paths.config_path);
        bk_config_path_ = paths.config_path;
    }

    std::optional<rex::PathConfig> OnFinalizePaths(
        const rex::PathConfig& defaults,
        std::function<void(rex::PathConfig)> resume) override {

        (void)resume;

        rex::PathConfig paths = defaults;

        const auto exe_dir =
            paths.config_path.parent_path();

        const auto remembered =
            exe_dir / "game_path.txt";

        const auto local_game = exe_dir / "game";

        // 1. Portable game directory.
        if (IsValidGameFolder(local_game)) {
            paths.game_data_root = local_game;
            return paths;
        }

        // 2. Existing startup path.
        if (IsValidGameFolder(paths.game_data_root))
            return paths;

        // 3. Read the cvar AFTER the TOML has loaded.
        using namespace rex;

        const auto configured =
            FromUtf8(REXCVAR_GET(game_data_root));

        if (IsValidGameFolder(configured)) {
            paths.game_data_root = configured;
            return paths;
        }

        // 4. Previously selected game folder.
        const auto saved = ReadRememberedPath(remembered);

        if (IsValidGameFolder(saved)) {
            paths.game_data_root = saved;
            return paths;
        }

        // 5. First-time setup.
        while (true) {
            const auto selected = PickGameFolder();

            if (selected.empty()) {
                paths.game_data_root.clear();
                return paths;
            }

            if (IsValidGameFolder(selected)) {
                paths.game_data_root = selected;

                if (!RememberPath(remembered, selected)) {
                    MessageBoxW(
                        nullptr,
                        L"The selected folder could not be saved.",
                        L"Beautiful Katamari PC",
                        MB_OK | MB_ICONWARNING);
                }

                return paths;
            }

            MessageBoxW(
                nullptr,
                L"Invalid game folder.\n\n"
                L"Select the extracted Beautiful Katamari "
                L"folder containing default.xex, d02.dat "
                L"through d05.dat, and the data directory.",
                L"Beautiful Katamari PC",
                MB_OK | MB_ICONWARNING);
        }
    }

    // BK_CUSTOM_SETTINGS_V2
    bool SetupEnvironment() override {
        if (!rex::ReXApp::SetupEnvironment()) return false;
        bk::ApplyStartupDisplayGuard();
        bk::ApplyMasterAudio(bk::MasterVolume(), bk::MasterMuted());
        return true;
    }

    void OnConfigureFonts(ImFontAtlas* atlas) override {
        wchar_t windir[MAX_PATH]{};
        const UINT n = GetWindowsDirectoryW(windir, MAX_PATH);
        if (n && n < MAX_PATH) {
            auto path = std::filesystem::path(windir) / "Fonts" / "segoeui.ttf";
            std::error_code ec;
            if (std::filesystem::is_regular_file(path, ec)) {
                try {
                    auto utf8 = path.u8string();
                    settings_font_ = atlas->AddFontFromFileTTF(
                        reinterpret_cast<const char*>(utf8.c_str()), 18.0f);
                } catch (...) {
                    settings_font_ = nullptr;
                }
            }
        }
    }
    // BK_PERF_V4
    void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
        if (!bk::SafeModeRequested() && rex::cvar::GetFlagByName("bk_show_perf_overlay") == "true") {
            performance_overlay_ = std::make_unique<bk::PerformanceOverlay>(drawer, settings_font_);
        }
        rex::ui::RegisterBind("bind_bk_performance", "F6", "Toggle performance overlay", [this, drawer] {
            if (performance_overlay_) performance_overlay_.reset();
            else performance_overlay_ = std::make_unique<bk::PerformanceOverlay>(drawer, settings_font_);
        });
        rex::ui::UnregisterBind("bind_settings");
        rex::ui::RegisterBind("bind_settings", "F4", "Toggle PC settings", [this, drawer] {
            advanced_settings_.reset();
            if (pc_settings_) pc_settings_.reset();
            else pc_settings_ = std::make_unique<bk::SettingsMenu>(drawer, bk_config_path_, settings_font_);
        });
        rex::ui::RegisterBind("bind_bk_advanced", "F8", "Toggle advanced SDK settings", [this, drawer] {
            pc_settings_.reset();
            if (advanced_settings_) advanced_settings_.reset();
            else advanced_settings_ = std::make_unique<rex::ui::SettingsDialog>(drawer, bk_config_path_);
        });
    }

    void OnShutdown() override {
        rex::ui::UnregisterBind("bind_bk_performance");
        performance_overlay_.reset();
        rex::ui::UnregisterBind("bind_bk_advanced");
        pc_settings_.reset();
        advanced_settings_.reset();
    }

private:
    std::filesystem::path bk_config_path_;
    ImFont* settings_font_ = nullptr;
    std::unique_ptr<bk::SettingsMenu> pc_settings_;
    std::unique_ptr<bk::PerformanceOverlay> performance_overlay_;
    std::unique_ptr<rex::ui::SettingsDialog> advanced_settings_;

public:
    // BK_RELEASE_V6: title and native window icons.
    void OnPostSetup() override {
        rex::ReXApp::OnPostSetup();
        if (window()) {
            window()->SetTitle("Beautiful Katamari | PC Recomp");
            // SDL owns the native window. Only modify our own exact title.
            EnumWindows([](HWND hwnd, LPARAM) -> BOOL {
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                if (pid != GetCurrentProcessId()) return TRUE;
                wchar_t title[256]{};
                GetWindowTextW(hwnd, title, 256);
                if (lstrcmpW(title, L"Beautiful Katamari | PC Recomp") != 0)
                    return TRUE;
                HINSTANCE module = GetModuleHandleW(nullptr);
                HICON big = static_cast<HICON>(LoadImageW(module,
                    MAKEINTRESOURCEW(101), IMAGE_ICON,
                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
                HICON small_icon = static_cast<HICON>(LoadImageW(module,
                    MAKEINTRESOURCEW(101), IMAGE_ICON,
                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
                if (big) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
                if (small_icon) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small_icon));
                return FALSE;
            }, 0);
        }
        bk::ApplyMasterAudio(bk::MasterVolume(), bk::MasterMuted());
    }

    void OnPreSetup(rex::RuntimeConfig& config) override {
        config.gpu_plugin = "xenos";
    }
};

REX_DEFINE_APP(beautiful_katamari, KatamariWindowsApp::Create)
