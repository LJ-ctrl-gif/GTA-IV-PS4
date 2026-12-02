#include <rex/rex_app.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <imgui.h>
#include <zlib.h>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
namespace {
constexpr const char* kRoot = "/data/LibertyRecomp";

struct Scan {
  bool folders = false, xex = false, xexp = false, update = false;
  unsigned long long file_count = 0;
  unsigned long long total_bytes = 0;
  std::string error;
  std::string last_scan;
  bool xex_hash_ok = false, xexp_hash_ok = false;
  unsigned long xex_crc = 0, xexp_crc = 0;
  bool baseline_loaded = false, baseline_matches = false;
  std::string integrity_message = "No checksum baseline saved";
};

std::string FormatBytes(unsigned long long bytes) {
  const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  double value = static_cast<double>(bytes);
  unsigned int unit = 0;
  while (value >= 1024.0 && unit < 4) {
    value /= 1024.0;
    ++unit;
  }
  char buffer[48]{};
  std::snprintf(buffer, sizeof(buffer), "%.2f %s", value, units[unit]);
  return buffer;
}

std::string Now() {
  const std::time_t value = std::time(nullptr);
  std::tm local{};
  localtime_r(&value, &local);
  char buffer[32]{};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
  return buffer;
}

void Log(const std::string& line) {
  std::error_code ec;
  fs::create_directories(fs::path(kRoot) / "Diagnostics", ec);
  std::ofstream out(fs::path(kRoot) / "Diagnostics/setup-manager.log", std::ios::app);
  if (out) out << "[" << Now() << "] " << line << "\n";
}

bool HasData(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(path, ec) && !ec && fs::file_size(path, ec) > 0 && !ec;
}

bool CalculateCrc32(const fs::path& path, unsigned long& result) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return false;
  uLong crc = crc32(0L, Z_NULL, 0);
  char buffer[64 * 1024];
  while (input) {
    input.read(buffer, sizeof(buffer));
    const std::streamsize count = input.gcount();
    if (count > 0)
      crc = crc32(crc, reinterpret_cast<const Bytef*>(buffer),
                  static_cast<uInt>(count));
  }
  if (!input.eof()) return false;
  result = static_cast<unsigned long>(crc);
  return true;
}

bool SaveChecksumBaseline(const Scan& scan) {
  if (!scan.xex_hash_ok || !scan.xexp_hash_ok) return false;
  const fs::path root(kRoot);
  std::error_code ec;
  const auto xex_size = fs::file_size(root / "game/default.xex", ec);
  if (ec) return false;
  const auto xexp_size = fs::file_size(root / "game/default.xexp", ec);
  if (ec) return false;
  const fs::path path = root / "Diagnostics/checksum-baseline.txt";
  std::ofstream out(path, std::ios::trunc);
  if (!out) return false;
  out << "default.xex " << std::hex << std::setw(8) << std::setfill('0')
      << scan.xex_crc << std::dec << " " << xex_size << "\n"
      << "default.xexp " << std::hex << std::setw(8) << std::setfill('0')
      << scan.xexp_crc << std::dec << " " << xexp_size << "\n";
  return static_cast<bool>(out);
}

Scan ScanFiles() {
  Scan s;
  s.last_scan = Now();
  const fs::path root(kRoot), game = root / "game";
  std::error_code ec;
  for (const auto& folder : {root / "source", game, root / "Diagnostics"}) {
    ec.clear();
    fs::create_directories(folder, ec);
    if (ec && s.error.empty()) s.error = folder.string() + ": " + ec.message();
  }
  ec.clear();
  if (!fs::exists(root / "env.txt", ec) && !ec) {
    std::ofstream env(root / "env.txt");
    if (env) env << "# Existing Liberty Recompiled settings are never overwritten.\n";
    else if (s.error.empty()) s.error = "Cannot create env.txt";
  }
  ec.clear();
  s.folders = fs::is_directory(root / "source", ec) && !ec;
  ec.clear();
  s.folders = s.folders && fs::is_directory(game, ec) && !ec;
  ec.clear();
  s.folders = s.folders && fs::is_directory(root / "Diagnostics", ec) && !ec;
  s.xex = HasData(game / "default.xex");
  s.xexp = HasData(game / "default.xexp");
  if (s.xex) s.xex_hash_ok = CalculateCrc32(game / "default.xex", s.xex_crc);
  if (s.xexp) s.xexp_hash_ok = CalculateCrc32(game / "default.xexp", s.xexp_crc);
  if (s.xex_hash_ok && s.xexp_hash_ok) {
    std::ifstream baseline(root / "Diagnostics/checksum-baseline.txt");
    if (baseline) {
      std::map<std::string, std::pair<unsigned long, unsigned long long>> saved;
      std::string name;
      unsigned long crc = 0;
      unsigned long long size = 0;
      while (baseline >> name >> std::hex >> crc >> std::dec >> size)
        saved[name] = {crc, size};
      if (saved.count("default.xex") && saved.count("default.xexp")) {
        s.baseline_loaded = true;
        const bool xex_match = saved["default.xex"].first == s.xex_crc &&
          saved["default.xex"].second == fs::file_size(game / "default.xex");
        const bool xexp_match = saved["default.xexp"].first == s.xexp_crc &&
          saved["default.xexp"].second == fs::file_size(game / "default.xexp");
        s.baseline_matches = xex_match && xexp_match;
        s.integrity_message = s.baseline_matches ? "Checksums match saved baseline" :
          "CHECKSUM MISMATCH - required files changed";
      } else {
        s.integrity_message = "Baseline incomplete; save a new baseline";
      }
    }
  } else {
    s.integrity_message = "Cannot checksum both required files";
  }
  ec.clear();
  s.update = fs::is_directory(game / "update", ec) && !ec;

  // Verify the transferred directory by counting regular files and their
  // aggregate size. This is metadata-only; it never reads or alters file data.
  ec.clear();
  fs::recursive_directory_iterator it(
      game, fs::directory_options::skip_permission_denied, ec), end;
  while (!ec && it != end) {
    std::error_code file_ec;
    if (it->is_regular_file(file_ec) && !file_ec) {
      ++s.file_count;
      const auto size = it->file_size(file_ec);
      if (!file_ec) s.total_bytes += static_cast<unsigned long long>(size);
    }
    it.increment(ec);
  }
  if (ec && s.error.empty()) s.error = "File scan: " + ec.message();

  // Keep a phone-friendly transfer guide beside the status report. GoldHEN's
  // existing FTP service is the receiver; this utility does not open a new
  // network listener or modify the user's existing FTP configuration.
  const fs::path guide_path = root / "transfer-guide.txt";
  ec.clear();
  if (!fs::exists(guide_path, ec) && !ec) {
    std::ofstream guide(guide_path);
    if (guide) {
      guide << "GTA IV SETUP MANAGER - LOCAL TRANSFER GUIDE\n"
            << "1. On PS4, enable GoldHEN FTP in GoldHEN settings.\n"
            << "2. Note the PS4 LAN IP shown by the console network settings.\n"
            << "3. On your Android phone, connect AndFTP to that IP, port 2121, "
               "protocol FTP (plain).\n"
            << "4. Browse to /data/LibertyRecomp/game/ on the PS4.\n"
            << "5. Upload only compatible game files you are authorized to use.\n"
            << "6. Return here and choose SCAN AGAIN after the transfer finishes.\n"
            << "Do not delete or overwrite existing files unless you have a backup.\n";
    } else if (s.error.empty()) {
      s.error = "Cannot create transfer-guide.txt";
    }
  }

  std::ofstream status(root / "setup-status.txt", std::ios::trunc);
  if (status) {
    status << "GTA IV SETUP MANAGER v1.05\nLast scan: " << s.last_scan
           << "\nFolders: " << (s.folders ? "READY" : "ERROR")
           << "\ndefault.xex: " << (s.xex ? "FOUND" : "MISSING")
           << "\ndefault.xexp: " << (s.xexp ? "FOUND" : "MISSING")
           << "\nupdate/: " << (s.update ? "FOUND" : "NOT DETECTED")
           << "\nRegular files: " << s.file_count
           << "\nTotal data: " << FormatBytes(s.total_bytes)
           << "\ndefault.xex CRC32: " << (s.xex_hash_ok ? std::to_string(s.xex_crc) : "UNAVAILABLE")
           << "\ndefault.xexp CRC32: " << (s.xexp_hash_ok ? std::to_string(s.xexp_crc) : "UNAVAILABLE")
           << "\nChecksum baseline: " << s.integrity_message
           << "\nDestination: " << game.string()
           << "\nUse compatible prepared game data you are authorized to use. "
              "The manager does not create substitute game binaries.\n";
  } else if (s.error.empty()) {
    s.error = "Cannot write setup-status.txt";
  }
  Log("scan folders=" + std::to_string(s.folders) +
      " xex=" + std::to_string(s.xex) + " xexp=" + std::to_string(s.xexp) +
      " update=" + std::to_string(s.update) +
      (s.error.empty() ? "" : " error=" + s.error));
  return s;
}

class SetupDialog final : public rex::ui::ImGuiDialog {
 public:
  SetupDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> quit)
      : ImGuiDialog(drawer), quit_(std::move(quit)), scan_(ScanFiles()) {}

 private:
  void OnDraw(ImGuiIO&) override {
    ImGui::SetNextWindowSize(ImVec2(820, 560), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("GTA IV SETUP MANAGER", nullptr,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
      ImGui::TextColored(ImVec4(.95f, .12f, .25f, 1), "GTA IV SETUP MANAGER");
      ImGui::SameLine();
      ImGui::TextDisabled("VERSION 1.05");
      ImGui::Separator();
      const bool ready = scan_.folders && scan_.xex && scan_.xexp;
      ImGui::TextColored(ready ? ImVec4(.25f, .9f, .5f, 1) : ImVec4(1, .3f, .35f, 1),
                         "%s", ready ? "GAME DATA READY" : "SETUP INCOMPLETE");
      ImGui::Spacing();
      ImGui::Text("FOLDER CHECK");
      ImGui::BulletText("source/: %s", scan_.folders ? "READY" : "ERROR");
      ImGui::BulletText("game/: %s", scan_.folders ? "READY" : "ERROR");
      ImGui::BulletText("Diagnostics/: %s", scan_.folders ? "READY" : "ERROR");
      ImGui::Spacing();
      ImGui::Text("GAME FILE CHECK");
      ImGui::BulletText("default.xex: %s", scan_.xex ? "FOUND" : "MISSING");
      ImGui::BulletText("default.xexp: %s", scan_.xexp ? "FOUND" : "MISSING");
      ImGui::BulletText("update/: %s", scan_.update ? "FOUND" : "NOT DETECTED");
      ImGui::BulletText("Files scanned: %llu", scan_.file_count);
      ImGui::BulletText("Total data: %s", FormatBytes(scan_.total_bytes).c_str());
      ImGui::TextDisabled("Last scan: %s", scan_.last_scan.c_str());
      ImGui::Text("FILE INTEGRITY CHECK");
      ImGui::BulletText("default.xex CRC32: %s", scan_.xex_hash_ok ? "CALCULATED" : "UNAVAILABLE");
      ImGui::BulletText("default.xexp CRC32: %s", scan_.xexp_hash_ok ? "CALCULATED" : "UNAVAILABLE");
      ImGui::TextColored(scan_.baseline_loaded ? (scan_.baseline_matches ? ImVec4(.25f,.9f,.5f,1) : ImVec4(1,.3f,.35f,1)) : ImVec4(.7f,.7f,.7f,1), "%s", scan_.integrity_message.c_str());
      ImGui::Text("REQUIRED ITEMS STILL MISSING");
      if (!scan_.xex) ImGui::BulletText("Upload default.xex");
      if (!scan_.xexp) ImGui::BulletText("Upload default.xexp");
      if (!scan_.xex && !scan_.xexp) ImGui::TextDisabled("Both required files must be present and non-empty.");
      else if (!scan_.xex && scan_.xexp) ImGui::TextDisabled("default.xexp found; default.xex is still required.");
      else if (scan_.xex && !scan_.xexp) ImGui::TextDisabled("default.xex found; default.xexp is still required.");
      else ImGui::TextDisabled("Required file presence checks passed.");
      ImGui::Spacing();
      ImGui::Text("ANDROID TO PS4 TRANSFER");
      ImGui::BulletText("Receiver: GoldHEN FTP already running on your PS4");
      ImGui::BulletText("Port: 2121  |  Protocol: FTP (plain)");
      ImGui::TextWrapped("Destination: %s", (fs::path(kRoot) / "game").string().c_str());
      ImGui::TextWrapped("On Android, use AndFTP with your PS4 LAN IP and upload "
                         "your authorized prepared files to the destination above.");
      ImGui::TextWrapped("When upload finishes, select SCAN AGAIN to refresh the "
                         "file checks. Transfer guide: /data/LibertyRecomp/transfer-guide.txt");
      ImGui::TextDisabled("CRC32 compares the two required files with a baseline you save; it does not prove authenticity.");
      ImGui::TextDisabled("This manager does not download or generate copyrighted game data.");
      if (!scan_.error.empty())
        ImGui::TextColored(ImVec4(1, .3f, .35f, 1), "ERROR: %s", scan_.error.c_str());
      ImGui::Separator();
      if (ImGui::Button("SAVE CHECKSUM BASELINE", ImVec2(250, 42))) {
        if (SaveChecksumBaseline(scan_)) { scan_.baseline_loaded = true; scan_.baseline_matches = true; scan_.integrity_message = "Baseline saved for required files"; }
        else scan_.error = "Cannot save baseline; both required files must be present";
      }
      ImGui::SameLine();
      if (ImGui::Button("SCAN AGAIN", ImVec2(180, 42))) {
        try { scan_ = ScanFiles(); }
        catch (const std::exception& e) {
          scan_.error = e.what();
          Log(std::string("rescan exception: ") + e.what());
        }
      }
      ImGui::SameLine();
      if (ImGui::Button("EXIT APP", ImVec2(120, 42)) && quit_) quit_();
    }
    ImGui::End();
  }
  std::function<void()> quit_;
  Scan scan_;
};

class SetupManagerApp final : public rex::ReXApp {
 public:
  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& context) {
    return std::unique_ptr<SetupManagerApp>(new SetupManagerApp(context));
  }
 private:
  explicit SetupManagerApp(rex::ui::WindowedAppContext& context)
      : ReXApp(context, "GTA IV Setup Manager", {}) {}

  // Use the SDK PS4 window/presenter and ImGui, but never create or launch
  // the GTA IV guest runtime from this separate utility.
  bool OnInitialize() override {
    return SetupEnvironment() && SetupPresentation();
  }
  void OnPreSetup(rex::RuntimeConfig& config) override {
    config.gpu_plugin = "xenos";
  }
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    new SetupDialog(drawer, [this] { app_context().QuitFromUIThread(); });
  }
};
}  // namespace

REX_DEFINE_APP(gtaiv_setup_manager, SetupManagerApp::Create)
