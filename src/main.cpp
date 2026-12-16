// Beautiful Katamari PC - SDK 0.15.0 feature-port test
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <rex/app/title_app.h>
#include <rex/ui/ui_system.h>
#include <rex/settings_registry.h>
#include <rex/xam/content_manager.h>
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string_view>
#include <exception>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include "generated/default/beautiful_katamari_init.h"
#include <rex/gpu/graphics_system.h>

// BK_STANDALONE_SETUP_V1
#ifdef _WIN32
#include "bk_standalone_setup.h"
#endif
namespace fs = std::filesystem;
namespace {
struct Choice { const char* text; const char* label; };
class PcSettings final : public rex::ui::DialogBase {
 public:
  bool WantsExclusiveInput() const override { return true; }
  bool Draw(ImGuiIO&) override {
    bool open = true;
    ImGui::SetNextWindowSize(ImVec2(480, 450), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Beautiful Katamari | PC Settings", &open)) {
      ImGui::TextColored(ImVec4(.75f,.91f,.42f,1), "DISPLAY & GRAPHICS");
      Toggle("Fullscreen", "ui.fullscreen");
      Toggle("VSync", "gpu.vsync");
      Choices("Resolution", "ui.resolution", {{"", "Auto"}, {"720p", "720p"}, {"1080p", "1080p"}, {"1440p", "1440p"}, {"3840x2160", "4K"}});
      Choices("Render scale X", "gpu.resolution_scale_x", {{"1","1x"},{"2","2x"},{"3","3x"}});
      Choices("Render scale Y", "gpu.resolution_scale_y", {{"1","1x"},{"2","2x"},{"3","3x"}});
      Choices("Anisotropic filtering", "gpu.anisotropic_override", {{"-1","Game default"},{"0","Off"},{"1","1x"},{"2","2x"},{"3","4x"},{"4","8x"},{"5","16x"}});
      FrameLimit();
      ImGui::Separator();
      ImGui::TextColored(ImVec4(.75f,.91f,.42f,1), "AUDIO");
      Toggle("Mute", "apu.mute");
      auto gain = rex::GetSettingsRegistry().Find("apu.gain");
      if (gain) {
        try {
          int volume = static_cast<int>(std::stod((*gain)->GetText()) * 100.0 + .5);
          if (ImGui::SliderInt("Master volume", &volume, 0, 100, "%d%%"))
            Set("apu.gain", std::to_string(volume / 100.0));
        } catch (const std::exception&) { ImGui::TextDisabled("Volume unavailable"); }
      }
      ImGui::Separator();
      ImGui::TextWrapped("F6: performance overlay | F8: advanced settings");
      if (ImGui::Button("Save settings")) {
        auto saved = rex::app::SaveSettings();
        status_ = saved ? "Saved." : "Could not save settings.";
      }
      if (!rex::GetSettingsRegistry().GetRestartPending().empty())
        ImGui::TextWrapped("Some changes require restarting the game.");
      if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
      ImGui::TextDisabled("CPU shader emulation remains at SDK defaults.");
    }
    ImGui::End();
    return open;
  }
 private:
  std::string status_;
  void Set(const char* key, std::string_view value) {
    auto setting = rex::GetSettingsRegistry().Find(key);
    if (!setting) { status_ = std::string("Unavailable: ") + key; return; }
    auto result = (*setting)->SetText(rex::SettingLayer::kRuntime, value);
    status_ = result ? "Changed. Save to keep the settings." : std::string("Change refused: ") + key;
  }
  void Toggle(const char* label, const char* key) {
    auto setting = rex::GetSettingsRegistry().Find(key);
    if (!setting) return;
    bool checked = (*setting)->GetText() == "true";
    if (ImGui::Checkbox(label, &checked)) Set(key, checked ? "true" : "false");
  }
  // BK_FRAME_MENU_V1. The SDK ignores the guest vblank rate with VSync off.
  void FrameLimit() {
    auto fps = rex::GetSettingsRegistry().Find("gpu.frame_limit");
    auto hz = rex::GetSettingsRegistry().Find("gpu.vblank_rate");
    if (!fps || !hz) {
      ImGui::TextDisabled("Frame limit unavailable");
      return;
    }
    const auto raw = (*fps)->GetText();
    double current = 60.0;
    try { current = std::stod(raw); } catch (const std::exception&) {}
    if (!(current > 0.0 && current <= 120.0)) current = 120.0;
    const char* preview = current == 60 ? "60 FPS" : current == 90 ? "90 FPS" :
                          current == 120 ? "120 FPS" : raw.c_str();
    if (ImGui::BeginCombo("Frame limit", preview)) {
      for (const auto& option : {Choice{"60", "60 FPS"}, Choice{"90", "90 FPS"}, Choice{"120", "120 FPS"}}) {
        if (!ImGui::Selectable(option.label, current == std::stod(option.text))) continue;
        const auto layer = rex::SettingLayer::kRuntime;
        const auto previous = (*hz)->GetText();
        if (!(*hz)->SetText(layer, option.text)) {
          status_ = "Could not change guest refresh rate.";
        } else if (!(*fps)->SetText(layer, option.text)) {
          auto restored = (*hz)->SetText(layer, previous);
          status_ = restored ? "Could not change frame limit." : "Check both timing settings in F8.";
        } else {
          status_ = "Changed. Save to keep the settings.";
        }
      }
      ImGui::EndCombo();
    }
    ImGui::TextDisabled("World map up to 60 FPS. Game maximum 120 FPS.");
  }
  void Choices(const char* label, const char* key, std::initializer_list<Choice> choices) {
    auto setting = rex::GetSettingsRegistry().Find(key);
    if (!setting) return;
    const auto current = (*setting)->GetText();
    const char* preview = current.c_str();
    const auto equal = [&](const char* text) {
      if (current == text) return true;
      if (std::string_view(key) != "gpu.frame_limit") return false;
      try { return std::stod(current) == std::stod(text); } catch (...) { return false; }
    };
    for (const auto& c : choices) if (equal(c.text)) preview = c.label;
    if (ImGui::BeginCombo(label, preview)) {
      for (const auto& c : choices) {
        if (ImGui::Selectable(c.label, equal(c.text))) Set(key, c.text);
      }
      ImGui::EndCombo();
    }
  }
};

class Performance final : public rex::ui::DialogBase {
 public:
  bool Draw(ImGuiIO& io) override {
    if (io.DeltaTime > 0) {
      samples_[next_] = io.DeltaTime * 1000.0f;
      next_ = (next_ + 1) % static_cast<int>(samples_.size());
      count_ = (std::min)(count_ + 1, static_cast<int>(samples_.size()));
    }
    float average = 0;
    for (int i = 0; i < count_; ++i) average += samples_[i];
    if (count_) average /= count_;
    ImGui::SetNextWindowPos(ImVec2(14,14), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(.83f);
    const auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("##BKPerformance", nullptr, flags)) {
      ImGui::TextColored(ImVec4(.75f,.91f,.42f,1), "HOST PERFORMANCE");
      if (auto* graphics = REX_GRAPHICS()) {
        const auto stats = graphics->GetFrameStats();
        ImGui::Text("Game FPS: %.1f", stats.fps);
        ImGui::Text("Game frame time: %.2f ms", stats.frame_time_ms);
        ImGui::Text("Total frames: %llu", static_cast<unsigned long long>(stats.frame_count));
      }
      ImGui::Separator();
      ImGui::Text("UI FPS: %.1f", average > 0 ? 1000.0f / average : 0.0f);
      ImGui::Text("UI frame time: %.2f ms", average);
      if (count_ > 1) ImGui::PlotLines("##FrameTimes", samples_.data(), count_, count_ == 120 ? next_ : 0, nullptr, 0.0f, (std::max)(33.3f, *std::max_element(samples_.begin(), samples_.end())), ImVec2(220,64));
      ImGui::TextDisabled("F6 hide / show");
    }
    ImGui::End();
    return true;
  }
 private:
  std::array<float,120> samples_{};
  int next_ = 0, count_ = 0;
};
std::unique_ptr<rex::ui::IDialog> MakeSettings(rex::ui::IUISystem&) { return std::make_unique<PcSettings>(); }
std::unique_ptr<rex::ui::IDialog> MakePerformance(rex::ui::IUISystem&) { return std::make_unique<Performance>(); }
constexpr rex::ui::OverlayConfig overlays[] = {
  {"bk_settings", {rex::VirtualKey::kF4}, MakeSettings},
  {"bk_performance", {rex::VirtualKey::kF6}, MakePerformance},
};

void InstallDlc(rex::kernel::TitleRuntime& title, const fs::path& folder, bool interactive = false) {
  // Deliberately opt-in; no extraction, license overrides or game-file changes.
  std::ofstream log("bk-dlc-install.log", std::ios::trunc);
  std::error_code ec;
  if (!fs::is_directory(folder, ec)) {
    log << "DLC directory unavailable\n";
#ifdef _WIN32
    if (interactive) bk_setup::dlc_result(0, 0, 0, true);
#endif
    return;
  }
  auto& content = title.GetContentManager();
  std::set<std::array<rex::u8,20>> installed;
  for (const auto& package : content.ListInstalledPackages()) installed.insert(package.info.content_id);
  decltype(installed) seen;
  unsigned added = 0, existing = 0, failed = 0;
  fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
#ifdef _WIN32
    const auto attrs = GetFileAttributesW(it->path().c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
      it.disable_recursion_pending();
      continue;
    }
#endif
    std::error_code type_error;
    if (!it->is_regular_file(type_error) || type_error) continue;
    const auto path = it->path();
    auto info = content.InspectPackage(path);
    if (!info || info->title_id != 0x4E4D07DC || info->content_type != rex::kernel::XContentType::kMarketplaceContent) {
      log << "Skipped nonmatching package: " << path << '\n'; continue;
    }
    if (!seen.insert(info->content_id).second) continue;
    if (installed.contains(info->content_id)) { ++existing; log << "Already installed: " << path << '\n'; continue; }
    rex::xam::InstallOptions options;
    options.require_running_title = true;
    options.extract = false;
    auto result = content.InstallContent(path, options);
    if (result) { ++added; installed.insert(info->content_id); log << "Installed in place: " << path << '\n'; }
    else { ++failed; log << "Install failed: " << path << '\n'; }
  }
  if (ec) log << "Directory scan error: " << ec.message() << '\n';
  log << "Added: " << added << ", existing: " << existing << ", failed: " << failed << '\n';
  log << "SDK installed package count: " << content.ListInstalledPackages().size() << '\n';
#ifdef _WIN32
  if (interactive) bk_setup::dlc_result(added, existing, failed, static_cast<bool>(ec));
#endif
}
} // namespace

class BeautifulKatamariApp : public rex::app::TitleApp {
 public:
  BeautifulKatamariApp() : TitleApp("beautiful_katamari", GetRecompiledModule()) {}
 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    auto result = TitleApp::OnConfigure(settings);
    if (!result) return result;
    // BK_FRAME_DEFAULTS_V1. Saved settings and launch arguments take priority.
    auto fps = settings.SetText(rex::SettingLayer::kTitle, "gpu.frame_limit", "60");
    if (!fps) return fps;
    auto hz = settings.SetText(rex::SettingLayer::kTitle, "gpu.vblank_rate", "60");
    if (!hz) return hz;
    auto sync = settings.SetText(rex::SettingLayer::kTitle, "gpu.vsync", "true");
    if (!sync) return sync;
    return settings.SetText(rex::SettingLayer::kTitle, "ui.bind.settings", "F8");
  }
  rex::Result<void> OnInit() override {
    auto result = TitleApp::OnInit();
    if (!result) return result;
    return GetUI().AddOverlays(overlays);
  }
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    auto result = TitleApp::OnTitleLaunch(title);
    if (!result) return result;
    // BK_FRAME_START_V1. Translate legacy unlimited and excessive limits at launch.
    for (const char* key : {"gpu.frame_limit", "gpu.vblank_rate"}) {
      auto entry = rex::GetSettingsRegistry().Find(key);
      if (!entry) continue;
      const auto raw = (*entry)->GetText();
      double value;
      try { value = std::stod(raw); } catch (const std::exception&) { continue; }
      if (value > 120.0 || (value == 0.0 && std::string_view(key) == "gpu.frame_limit")) {
        auto adjusted = (*entry)->SetText(rex::SettingLayer::kRuntime, "120");
        if (!adjusted) std::fprintf(stderr, "BK: could not normalize %s. The 120 FPS ceiling remains active.\n", key);
      }
    }
#ifdef _WIN32
    if (!bk_setup::pending_dlc.empty()) {
      auto selected = std::exchange(bk_setup::pending_dlc, fs::path{});
      InstallDlc(title, selected, true);
    } else
#endif
    if (const wchar_t* folder = _wgetenv(L"BK_INSTALL_DLC"); folder && *folder)
      InstallDlc(title, fs::path(folder));
    return rex::Ok();
  }
};
#ifdef _WIN32
REX_TITLE_APP_MAIN(BeautifulKatamariApp, bk_setup::run)
#else
REX_TITLE_APP(BeautifulKatamariApp)
#endif
