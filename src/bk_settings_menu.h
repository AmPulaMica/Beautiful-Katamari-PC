#pragma once
#include <windows.h>
#include <imgui.h>
#include <rex/cvar.h>
#include <rex/audio/downmix.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/overlay/settings_overlay.h>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace bk {
namespace fs = std::filesystem;

// The current SDK writes flat TOML. Preserve unrelated settings verbatim,
// including paths, instead of using its problematic string serializer.
inline bool SaveFlatConfig(const fs::path& path,
                           const std::map<std::string, std::string>& values,
                           std::string& error) {
    if (path.empty()) { error = "Config path unavailable."; return false; }
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec) { error = "Cannot inspect config file."; return false; }
    std::string retained;
    if (exists) {
        std::ifstream in(path, std::ios::binary);
        if (!in) { error = "Cannot read existing config."; return false; }
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            // Refuse complex TOML instead of risking damage to it.
            const auto first = line.find_first_not_of(" \t");
            if (first != std::string::npos && line[first] != '#') {
                if (line[first] == '[' || line.find("\"\"\"") != std::string::npos ||
                    line.find("'''") != std::string::npos) {
                    error = "Complex TOML detected. Config left unchanged.";
                    return false;
                }
                const auto eq = line.find('=', first);
                if (eq == std::string::npos) {
                    error = "Unsupported TOML line. Config left unchanged.";
                    return false;
                }
                const auto end = line.find_last_not_of(" \t", eq - 1);
                if (end != std::string::npos && end >= first) {
                    auto key = line.substr(first, end - first + 1);
                    if (key.size() >= 2 &&
                        ((key.front() == '"' && key.back() == '"') ||
                         (key.front() == '\'' && key.back() == '\''))) {
                        key = key.substr(1, key.size() - 2);
                    }
                    if (values.count(key)) continue;
                }
            }
            if (line == "# Beautiful Katamari PC settings") continue;
            retained += line + '\n';
        }
        if (in.bad()) { error = "Failed reading config."; return false; }
    }
    auto temp = path;
    temp += L".bk.tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) { error = "Cannot create temporary config."; return false; }
    out << retained << "\n# Beautiful Katamari PC settings\n";
    for (const auto& [key, val] : values) out << key << " = " << val << '\n';
    out.close();
    if (!out) { fs::remove(temp, ec); error = "Failed writing config."; return false; }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(temp, ec);
        error = "Could not replace config. Original left unchanged.";
        return false;
    }
    return true;
}


// Use a conservative work-area estimate across available monitors. The
// reserved margin covers ordinary window decorations and taskbar space.
struct DesktopFit { int width = 0, height = 0; };
inline BOOL CALLBACK CollectWorkArea(HMONITOR monitor, HDC, LPRECT, LPARAM param) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return TRUE;
    auto& fit = *reinterpret_cast<DesktopFit*>(param);
    const int w = int(info.rcWork.right - info.rcWork.left);
    const int h = int(info.rcWork.bottom - info.rcWork.top);
    fit.width = fit.width ? (std::min)(fit.width, w) : w;
    fit.height = fit.height ? (std::min)(fit.height, h) : h;
    return TRUE;
}
inline DesktopFit WindowBudget() {
    DesktopFit fit;
    EnumDisplayMonitors(nullptr, nullptr, CollectWorkArea,
                        reinterpret_cast<LPARAM>(&fit));
    fit.width = (std::max)(0, fit.width - 64);
    fit.height = (std::max)(0, fit.height - 96);
    return fit;
}
inline bool FitsWindow(const std::string& resolution) {
    int w = 0, h = 0;
    if (resolution == "720p") { w = 1280; h = 720; }
    else if (resolution == "1080p") { w = 1920; h = 1080; }
    else if (resolution == "1440p") { w = 2560; h = 1440; }
    else if (resolution == "4k") { w = 3840; h = 2160; }
    else {
        char extra = 0;
        if (std::sscanf(resolution.c_str(), "%dx%d%c", &w, &h, &extra) != 2)
            return false;
    }
    const auto fit = WindowBudget();
    return w > 0 && h > 0 && w <= fit.width && h <= fit.height;
}
inline bool SafeModeRequested() {
    wchar_t value[8]{};
    return GetEnvironmentVariableW(L"BK_SAFE_MODE", value, 8) == 1 && value[0] == L'1';
}
inline void ApplyStartupDisplayGuard() {
    using rex::cvar::GetFlagByName;
    using rex::cvar::SetFlagByName;
    // BK_FPS_V3: preserve the guest's normal vblank timing.
    SetFlagByName("vsync", "true");
    if (SafeModeRequested()) {
        SetFlagByName("bk_host_fps_limit", "0");
        SetFlagByName("fullscreen", "true");
        SetFlagByName("resolution", "720p");
        SetFlagByName("resolution_scale", "1");
        SetFlagByName("draw_resolution_scale_x", "1");
        SetFlagByName("draw_resolution_scale_y", "1");
        SetFlagByName("anisotropic_override", "3");
        SetFlagByName("vsync", "true");
        SetFlagByName("vulkan_allow_present_mode_immediate", "false");
        SetFlagByName("vulkan_allow_present_mode_mailbox", "false");
        SetFlagByName("vulkan_allow_present_mode_fifo_relaxed", "false");
        SetFlagByName("execute_unclipped_draw_vs_on_cpu", "true");
    } else if (GetFlagByName("fullscreen") == "false" &&
               !FitsWindow(GetFlagByName("resolution"))) {
        // Preserve the saved file. Only recover this launch.
        SetFlagByName("fullscreen", "true");
        SetFlagByName("resolution", "720p");
    }
}

// BK_PERF_V4: passive, non-interactive overlay. F6 toggles it for this session.
class PerformanceOverlay final : public rex::ui::ImGuiDialog {
public:
    PerformanceOverlay(rex::ui::ImGuiDrawer* drawer, ImFont* font)
        : ImGuiDialog(drawer), font_(font) {}
protected:
    void OnDraw(ImGuiIO&) override {
        if (!reader_) {
            if (HMODULE module = GetModuleHandleW(L"rexruntime.dll"))
                reader_ = reinterpret_cast<Reader>(GetProcAddress(module, "BK_GetHostPerfV1"));
        }
        // Refresh numbers at most four times a second to keep them readable.
        const double now = ImGui::GetTime();
        if (now >= next_update_) {
            next_update_ = now + .25;
            count_ = reader_ ? reader_(samples_.data(), static_cast<int>(samples_.size())) : 0;
            count_ = (std::max)(0, (std::min)(count_, static_cast<int>(samples_.size())));
            float total = 0.0f;
            for (int i = 0; i < count_; ++i) total += samples_[i];
            average_ms_ = count_ ? total / count_ : 0.0f;
            fps_ = average_ms_ > 0.0f ? 1000.0f / average_ms_ : 0.0f;
        }
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 14, vp->WorkPos.y + 14), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(.83f);
        if (font_) ImGui::PushFont(font_);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12,10));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.065f,.09f,.12f,1));
        ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(.67f,.90f,.35f,1));
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
        if (ImGui::Begin("##BKPerformance", nullptr, flags)) {
            ImGui::TextColored(ImVec4(.75f,.91f,.42f,1), "HOST PERFORMANCE");
            if (!reader_) {
                ImGui::TextUnformatted("Updated runtime DLL required.");
            } else if (!count_) {
                ImGui::TextUnformatted("Waiting for frame samples...");
            } else {
                ImGui::Text("%.1f FPS", fps_);
                ImGui::Text("Frame time: %.2f ms avg", average_ms_);
                ImGui::Text("Latest: %.2f ms", samples_[count_ - 1]);
                float top = 33.33f;
                for (int i = 0; i < count_; ++i) top = (std::max)(top, samples_[i]);
                ImGui::PlotLines("##FrameTimes", samples_.data(), count_, 0, nullptr,
                                 0.0f, top, ImVec2(220,64));
                ImGui::TextDisabled("Last %d present intervals", count_);
            }
            ImGui::TextDisabled("F6 hide / show");
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        if (font_) ImGui::PopFont();
    }
private:
    using Reader = int (*)(float*, int);
    Reader reader_ = nullptr;
    ImFont* font_ = nullptr;
    std::array<float,120> samples_{};
    int count_ = 0;
    double next_update_ = 0.0;
    float average_ms_ = 0.0f, fps_ = 0.0f;
};

// BK_AUDIO_V5: reuse the SDK's mutex-protected output gain.
inline int MasterVolume() {
    return (std::clamp)(rex::cvar::Query<int32_t>("bk_master_volume"), 0, 100);
}
inline bool MasterMuted() {
    return rex::cvar::Query<bool>("bk_master_mute");
}
inline void ApplyMasterAudio(int volume, bool muted) {
    rex::audio::SetOutputGain(muted ? 0.0f : float((std::clamp)(volume, 0, 100)) / 100.0f);
}

class SettingsMenu final : public rex::ui::ImGuiDialog {
public:
    SettingsMenu(rex::ui::ImGuiDrawer* drawer, fs::path config, ImFont* font)
        : ImGuiDialog(drawer), config_(std::move(config)), font_(font) {
        using rex::cvar::GetFlagByName;
        fullscreen_ = GetFlagByName("fullscreen") == "true";
        show_perf_ = GetFlagByName("bk_show_perf_overlay") == "true";
        master_volume_ = MasterVolume();
        master_mute_ = MasterMuted();
        // Presentation mode is independent of the guest timing cvar.
        vsync_ = GetFlagByName("vulkan_allow_present_mode_immediate") == "false" &&
                 GetFlagByName("vulkan_allow_present_mode_mailbox") == "false" &&
                 GetFlagByName("vulkan_allow_present_mode_fifo_relaxed") == "false";
        fps_ = GetFlagByName("bk_host_fps_limit");
        if (fps_.empty()) fps_ = "0";
        resolution_ = GetFlagByName("resolution");
        scale_ = GetFlagByName("resolution_scale");
        af_ = GetFlagByName("anisotropic_override");
        if (scale_.empty()) scale_ = "1";
        if (af_.empty()) af_ = "3";
    }
protected:
    void OnDraw(ImGuiIO&) override {
        const auto* viewport = ImGui::GetMainViewport();
        const float width = (std::max)(100.0f, (std::min)(660.0f, viewport->WorkSize.x - 24.0f));
        const float height = (std::max)(100.0f, (std::min)(490.0f, viewport->WorkSize.y - 24.0f));
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * .5f,
                                     viewport->WorkPos.y + viewport->WorkSize.y * .5f),
                                ImGuiCond_Appearing, ImVec2(.5f,.5f));
        ImGui::SetNextWindowSize(ImVec2(width,height), ImGuiCond_Always);
        if (font_) ImGui::PushFont(font_);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22,20));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10,7));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10,11));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.065f,.09f,.12f,.99f));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(.15f,.25f,.19f,1));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.14f,.19f,.23f,1));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.20f,.40f,.25f,1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.28f,.52f,.33f,1));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(.67f,.90f,.35f,1));
        if (ImGui::Begin("Beautiful Katamari | PC Settings", nullptr,
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
            ImGui::TextColored(ImVec4(.75f,.91f,.42f,1), "BEAUTIFUL KATAMARI");
            ImGui::TextDisabled("PC SETTINGS   /   F4 close   /   F8 advanced");
            ImGui::Separator();
            if (ImGui::BeginTabBar("BKSettingsTabs")) {
                if (ImGui::BeginTabItem("Display")) {
                    ImGui::Checkbox("Fullscreen", &fullscreen_);
                    ImGui::Checkbox("Display VSync", &vsync_);
                    Combo("Host FPS limit (experimental)", fps_, fps_limits_);
                    ImGui::TextDisabled("Guest timing stays enabled.");
                    Combo("Resolution preset", resolution_, resolutions_);
                    ImGui::TextWrapped("Changes guest video mode and startup window size.");
                    if (!fullscreen_ && !FitsWindow(resolution_)) {
                        ImGui::TextColored(ImVec4(1,.72f,.28f,1), "Window size is not safe for this desktop.");
                        ImGui::TextWrapped("Select a smaller preset or enable fullscreen. Auto is fullscreen-only in this menu.");
                        if (FitsWindow("720p") && ImGui::Button("Use safe 720p window")) resolution_ = "720p";
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Graphics")) {
                    Combo("Internal rendering scale", scale_, scales_);
                    Combo("Texture filtering", af_, filters_);
                    ImGui::TextWrapped("Native 1x is recommended. Higher scales can increase GPU load or cause rendering issues.");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Audio")) {
                    ImGui::TextUnformatted("Master volume");
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::SliderInt("##BKMasterVolume", &master_volume_, 0, 100, "%d%%")) {
                        PreviewAudio();
                    }
                    if (ImGui::Checkbox("Mute audio", &master_mute_)) PreviewAudio();
                    if (ImGui::Button("Restore audio defaults")) {
                        master_volume_ = 100;
                        master_mute_ = false;
                        PreviewAudio();
                    }
                    ImGui::TextWrapped("Audio changes apply immediately. Press Save settings to keep them for the next launch.");
                    if (rex::cvar::Query<bool>("audio_mute")) {
                        ImGui::TextWrapped("Advanced SDK mute (audio_mute) is also enabled. Disable it in F8 to hear audio.");
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Performance")) {
                    ImGui::Checkbox("Show performance overlay at startup", &show_perf_);
                    ImGui::TextWrapped("F6 toggles the overlay immediately for this session. Save and restart to change its startup visibility.");
                    ImGui::TextWrapped("Measures host presentation calls, not unique guest frames or monitor scanout. Frame time graph shows the most recent 120 intervals.");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Recovery")) {
                    ImGui::TextWrapped("Recommended defaults restore fullscreen, VSync and native rendering. Save and restart to apply.");
                    ImGui::TextWrapped("If the game window is unusable, close the game and run Launch Safe Mode.bat beside the executable. It uses safe display settings for that session.");
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::Separator();
            ImGui::TextDisabled("Save settings, then restart the game.");
            if (ImGui::Button("Save settings", ImVec2(0,36))) Save();
            ImGui::SameLine();
            if (ImGui::Button("Recommended defaults", ImVec2(0,36))) {
                fullscreen_ = true; vsync_ = true; resolution_.clear();
                scale_ = "1"; af_ = "3"; fps_ = "0"; show_perf_ = false;
                master_volume_ = 100; master_mute_ = false; PreviewAudio();
                status_ = "Defaults selected. Press Save settings.";
            }
            if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
        }
        ImGui::End();
        ImGui::PopStyleColor(6);
        ImGui::PopStyleVar(5);
        if (font_) ImGui::PopFont();
    }

private:
    struct Choice { const char* value; const char* label; };
    inline static constexpr std::array<Choice,5> resolutions_{{
        {"","Auto"},{"720p","1280 x 720"},{"1080p","1920 x 1080"},
        {"1440p","2560 x 1440"},{"4k","3840 x 2160"}}};
    inline static constexpr std::array<Choice,7> fps_limits_{{
        {"0","Unlimited"},{"30","30 FPS"},{"60","60 FPS"},
        {"120","120 FPS"},{"144","144 FPS"},{"165","165 FPS"},
        {"240","240 FPS"}}};
    inline static constexpr std::array<Choice,3> scales_{{
        {"1","1x (native)"},{"2","2x"},{"3","3x (experimental)"}}};
    inline static constexpr std::array<Choice,7> filters_{{
        {"-1","Game default"},{"0","Off"},{"1","1x"},{"2","2x"},
        {"3","4x"},{"4","8x"},{"5","16x"}}};
    template <size_t N>
    static void Combo(const char* label, std::string& value,
                      const std::array<Choice,N>& options) {
        std::string preview = "Custom: " + value;
        for (const auto& c : options) if (value == c.value) preview = c.label;
        ImGui::PushID(label);
        ImGui::TextUnformatted(label);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##choice", preview.c_str())) {
            for (const auto& c : options) {
                const bool selected = value == c.value;
                if (ImGui::Selectable(c.label, selected)) value = c.value;
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    template <size_t N>
    static bool Known(const std::string& value, const std::array<Choice,N>& choices) {
        for (const auto& c : choices) if (value == c.value) return true;
        return false;
    }
    void PreviewAudio() {
        // These flags belong to the app; the audio thread only reads the SDK gain.
        rex::cvar::SetFlagByName("bk_master_volume", std::to_string(master_volume_));
        rex::cvar::SetFlagByName("bk_master_mute", master_mute_ ? "true" : "false");
        ApplyMasterAudio(master_volume_, master_mute_);
    }
    void Save() {
        if (!fullscreen_ && !FitsWindow(resolution_)) {
            status_ = "Unsafe window size. Select a smaller resolution or fullscreen.";
            return;
        }
        const auto boolean = [](bool v) { return v ? "true" : "false"; };
        std::map<std::string,std::string> values{
            {"fullscreen",boolean(fullscreen_)},
            {"bk_show_perf_overlay",boolean(show_perf_)},
            {"bk_master_volume",std::to_string(master_volume_)},
            {"bk_master_mute",boolean(master_mute_)},
            {"vsync","true"},
            {"execute_unclipped_draw_vs_on_cpu","true"},
            {"vulkan_allow_present_mode_immediate",boolean(!vsync_)},
            {"vulkan_allow_present_mode_mailbox",boolean(!vsync_)},
            {"vulkan_allow_present_mode_fifo_relaxed","false"}
        };
        if (Known(fps_,fps_limits_)) values["bk_host_fps_limit"] = fps_;
        if (Known(resolution_,resolutions_)) values["resolution"] = "\"" + resolution_ + "\"";
        if (Known(scale_,scales_)) {
            values["resolution_scale"] = scale_;
            values["draw_resolution_scale_x"] = scale_;
            values["draw_resolution_scale_y"] = scale_;
        }
        if (Known(af_,filters_)) values["anisotropic_override"] = af_;
        if (SaveFlatConfig(config_,values,status_)) status_ = "Settings saved. Restart the game to apply.";
    }
    fs::path config_;
    ImFont* font_ = nullptr;
    bool fullscreen_ = true, vsync_ = true, show_perf_ = false;
    int master_volume_ = 100;
    bool master_mute_ = false;
    std::string resolution_, scale_, af_, fps_, status_;
};
} // namespace bk