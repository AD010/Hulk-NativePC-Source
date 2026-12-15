// Synthetic-only NativePC options write regression; no user TOML touched.
#include "../native_port/src/native_pc_options_store.h"
#include "../native_port/src/native_game_data_root_store.h"
#include "../native_port/src/native_pc_menu_actions.h"
#include "../native_port/src/native_pc_menu_rows.h"
#include "../native_port/src/eor_original_pc_menu.h"
#include "../native_port/src/native_pc_bindings.h"
#include "../native_port/src/native_resolution.h"
#include "../native_port/src/native_camera_projection.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <source_location>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <thread>

namespace {
void Expect(bool yes, const char* error,
            const std::source_location where=std::source_location::current()) {
  if (!yes) {
    std::fprintf(stderr,"[HULK/OPTIONS-TEST] %s:%u: %s\n",where.file_name(),
                 static_cast<unsigned>(where.line()),error);
    std::fflush(stderr);
    throw std::runtime_error(error);
  }
}
std::string Read(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
void Write(const std::filesystem::path& p, const std::string& s) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f.write(s.data(), static_cast<std::streamsize>(s.size()));
  if (!f) throw std::runtime_error("Cannot write synthetic TOML");
}
} // namespace

int main() try {
  using hulk::options::Save;
  const auto config = std::filesystem::temp_directory_path() /
                      "hulk-native-pc-settings-unit.toml";
  const auto sidecar = std::filesystem::path(config).concat(".nativepc-writing");
  const std::string original = "game_data_root = \"C:/Private/USA\"\r\n"
      "# preserve unrelated game graphics\r\n"
      "native_x_renderer_resolution_scale = 2.0\r\n"
      "vsync = true\r\n"
      "hulk_guest_swap_fps_cap = 0\r\n"
      "window_width = 1280\r\n"
      "window_height = 800\r\n"
      "video_mode_width = 1280\r\n"
      "video_mode_height = 720\r\n"
      "native_x_renderer_scaling = \"bilinear\"\r\n"
      "native_x_renderer_antialiasing = \"smaa\"\r\n"
      "native_x_renderer_sharpness = 0.0\r\n"
      "native_x_renderer_trace = false\r\n";
  // Native display migration is separate from the legacy diagnostic writer.
  // It is atomic, idempotent, preserves UTF-8 BOM, CRLF, input and paths.
  const auto migration=std::filesystem::path(config).concat(".migration");
  Write(migration,"\xEF\xBB\xBF" "native_x_renderer = true\r\n" + original +
      "render_target_path_vulkan = \"rtv\"\r\n"
      "resolution_scale = 2\r\n"
      "draw_resolution_scale_x = 2\r\n"
      "draw_resolution_scale_y = 2\r\n"
      "hulk_bind_forward = \"W\"\r\n"
      "# native_x_renderer is a retired option\r\n");
  Expect(hulk::options::RemoveRetiredDisplayOptions(migration),"Native display migration failed");
  const auto clean=Read(migration);
  Expect(clean.starts_with("\xEF\xBB\xBF" "game_data_root") &&
         clean.find("native_x_renderer =")==std::string::npos &&
         clean.find("native_x_renderer_resolution_scale")==std::string::npos &&
         clean.find("video_mode_height")==std::string::npos &&
         clean.find("draw_resolution_scale_x")==std::string::npos &&
         clean.find("hulk_bind_forward = \"W\"\r\n")!=std::string::npos &&
         clean.find("window_width = 1280\r\n")!=std::string::npos &&
         clean.find("# native_x_renderer is a retired option")!=std::string::npos,
         "Native display migration damaged preferences or retained retired keys");
  Expect(hulk::options::RemoveRetiredDisplayOptions(migration) && Read(migration)==clean,
         "Native display migration not idempotent");
  const auto ambiguous=clean+"[custom]\r\nnative_x_renderer = true\r\n";
  Write(migration,ambiguous);
  Expect(!hulk::options::RemoveRetiredDisplayOptions(migration) && Read(migration)==ambiguous,
         "Migration must preserve an ambiguous TOML");
  std::filesystem::remove(migration);
  Write(config, original);
  Expect(Save(config, "vsync", "false"), "Vsync TOML update failed");
  Expect(Save(config, "hulk_eor_vulkan_replay", "true"),
         "Direct EoR Vulkan runtime selector was not persisted");
  Expect(Save(config, "hulk_eor_xdk_capture", "true"),
         "Read-only original XDK Draw source observer was not persisted");
  Expect(Save(config, "hulk_eor_xdk_source_mesh_capture", "true"),
         "Real source VB/IB capture selector was not persisted");
  Expect(Save(config, "native_x_renderer_resolution_scale", "1.0"),
         "Native render scale update failed");
  Expect(Save(config, "native_x_renderer_scaling", "nis"),
         "Native filter update failed");
  Expect(Save(config, "native_x_renderer_antialiasing", "off"),
         "Post-AA disable while retaining guest 4x MSAA failed");
  Expect(Save(config, "native_x_renderer_sharpness", "0.250000"),
         "Native sharpness update failed");
  Expect(Save(config, "hulk_original_havok_catchup", "true"),
         "Original fixed-step Havok option failed to persist");
  Expect(!Save(config, "hulk_original_havok_catchup", "60"),
         "Invalid Havok option value was accepted");
  Expect(Save(config,"hulk_world_full_mips","true") &&
         Save(config,"hulk_world_full_mips","false") &&
         !Save(config,"hulk_world_full_mips","4") &&
         Read(config).find("hulk_world_full_mips = false")!=std::string::npos,
         "Original full-resolution world texture preference failed persistence");
  const auto* mip_row=hulk::options::FindPcMenuRow("hulk_world_full_mips");
  Expect(mip_row && hulk::options::IsPcMenuChoice(*mip_row,"true") &&
         hulk::options::IsPcMenuChoice(*mip_row,"false"),"World mip preference missing from native menu");
  Expect(Save(config, "hulk_guest_swap_fps_cap", "30"),
         "Native guest FPS cap update failed");

  Expect(Save(config, "hulk_bind_forward", "Up"), "Forward key rebinding failed");
  Expect(Save(config, "hulk_bind_primary", "MouseRight"),
         "Mouse attack rebinding failed");
  Expect(hulk::options::IsBindingOption("hulk_bind_forward") &&
         !hulk::options::IsBindingOption("hulk_bind_fake_action"),
         "Only source-supported native actions may be rebound");
  Expect(hulk::options::AnyBindingKey("Tab,  eScApE  ", hulk::options::IsEscapeKey) &&
         hulk::options::AnyBindingKey(" Esc, Space", hulk::options::IsEscapeKey) &&
         !hulk::options::AnyBindingKey("E, Escape2, ,", hulk::options::IsEscapeKey),
         "Escape aliases and multi-key overrides select the intended game action");
  Expect(hulk::options::IsBindingToken("MouseRight") &&
         !hulk::options::IsBindingToken("MouseWheelDown"),
         "Keyboard/mouse selector accepted an unsupported token");
  // Display enumeration supplies arbitrary supported dimensions to the
  // original settings action, with deduplication and correct wraparound.
  {
    using namespace hulk::display;
    const std::array<HostSize,6> modes{{{2560,1600},{1366,768},{1920,1200},
        {1366,768},{0,0},{16384,16384}}};
    Expect(ParseHostSize("1366x768")==HostSize{1366,768} &&
           !ParseHostSize("1366x768foo") && !ParseHostSize("0x768"),
           "Native physical mode parsing failed");
    Expect(NextHostDisplayMode(modes,"1366x768",true)=="1920x1200" &&
           NextHostDisplayMode(modes,"2560x1600",true)=="0x0" &&
           NextHostDisplayMode(modes,"0x0",true)=="1366x768" &&
           NextHostDisplayMode(modes,"1366x768",false)=="0x0" &&
           NextHostDisplayMode(modes,"0x0",false)=="2560x1600" &&
           NextHostDisplayMode(modes,"1800x1000",false)=="1366x768",
           "Physical mode enumeration order, deduplication or wrap failed");
    Expect(ParseHostSize("0x0")==HostSize{0,0} &&
           ResolveHostSize({0,0},{2560,1600})==HostSize{2560,1600} &&
           ResolveHostSize({1920,1080},{2560,1600})==HostSize{1920,1080} &&
           !ResolveHostSize({0,720},{2560,1600}) &&
           !ResolveHostSize({0,0},{0,0}), "Automatic desktop mode must resolve a real positive extent");
    const auto* row=hulk::options::FindPcMenuRow("window_size");
    Expect(row && hulk::options::IsPcMenuChoice(*row,"1366x768"),
           "Native settings rejected a real nonpreset display mode");
  }
  // Host-only W/H: change both TOML keys together, never overwrite
  // guest video_mode_width/height or xenos render-target descriptors.
  Expect(hulk::options::SaveWindowSize(config, 0, 0),
         "Automatic desktop resolution was not saved");
  Expect(Read(config).find("window_width = 0")!=std::string::npos &&
         Read(config).find("window_height = 0")!=std::string::npos,
         "Automatic desktop resolution was not atomic");
  Expect(hulk::options::SaveWindowSize(config, 2560, 1600),
         "Native 16:10 window preset save failed");
  Expect(hulk::options::SaveWindowSize(config, 1234, 999),
         "Arbitrary valid custom monitor aspect should be saved");
  Expect(hulk::options::SaveWindowSize(config, 1080, 1920),
         "Portrait host resolution should be saved");
  Expect(hulk::options::SaveWindowSize(config, 7680, 4320),
         "Native 8K host resolution should be saved");
  Expect(hulk::options::SaveWindowSize(config, 400, 8000) &&
         hulk::options::SaveWindowSize(config, 8000, 400) &&
         hulk::options::SaveWindowSize(config, 2561, 1601),
         "Physical custom dimensions must not be filtered by aspect or parity");
  Expect(hulk::options::SaveWindowSize(config, 2560, 1600),
         "Selecting a known resolution after custom edit should work");
  Expect(!hulk::options::SaveWindowSize(config, 0, 999) &&
         !hulk::options::SaveWindowSize(config, 1920, 0) &&
         !hulk::options::SaveWindowSize(config, 1920, 60) &&
         !hulk::options::SaveWindowSize(config, 16384, 16384) &&
         !hulk::options::SaveWindowSize(config, 8193, 400),
         "Unsafe zero or unsupported window extent must be refused");
  Expect(!Save(config, "window_width", "1024"),
         "A single window-width update would split the W/H transaction");
  const auto changed = Read(config);
  Expect(changed.find("game_data_root = \"C:/Private/USA\"\r\n") != std::string::npos,
         "User data path was lost");
  Expect(changed.find("native_x_renderer_trace = false\r\n") != std::string::npos,
         "Untouched options were changed");
  Expect(changed.find("window_width = 2560\r\n") != std::string::npos &&
         changed.find("window_height = 1600\r\n") != std::string::npos,
         "The original host window dimensions were not updated together");
  Expect(changed.find("video_mode_width = 1280\r\n") != std::string::npos &&
         changed.find("video_mode_height = 720\r\n") != std::string::npos,
         "Saving host resolution damaged Xbox guest video-mode dimensions");
  Expect(changed.find("native_x_renderer_scaling = \"nis\"\r\n") != std::string::npos,
         "Filter TOML string was not quoted");
  Expect(changed.find("native_x_renderer_antialiasing = \"off\"\r\n") != std::string::npos,
         "Native AA TOML string was not quoted");
  Expect(changed.find("native_x_renderer_sharpness = 0.250000\r\n") != std::string::npos,
         "Sharpness number was changed");
  Expect(changed.find("vsync = false\r\n") != std::string::npos,
         "Vsync value did not persist");
  Expect(changed.find("hulk_eor_vulkan_replay = true\r\n") != std::string::npos,
         "EoR worker selection was not persisted");
  Expect(changed.find("hulk_eor_xdk_capture = true\r\n") != std::string::npos &&
         changed.find("hulk_eor_xdk_source_mesh_capture = true\r\n") !=
             std::string::npos,
         "Original source observer/mesh capture was not persisted in one TOML");
  Expect(changed.find("hulk_original_havok_catchup = true") != std::string::npos,
         "Havok option missing in persisted TOML");
  Expect(changed.find("hulk_guest_swap_fps_cap = 30\r\n") != std::string::npos,
         "FPS cap value did not persist");
  Expect(changed.find(R"toml(hulk_bind_forward = "Up")toml") != std::string::npos,
         "Forward key TOML string was not quoted and persisted");
  Expect(changed.find(R"toml(hulk_bind_primary = "MouseRight")toml") != std::string::npos,
         "Mouse attack TOML string was not quoted and persisted");
  Expect(changed.find("# preserve unrelated game graphics\r\n") != std::string::npos,
         "TOML comment was lost");
  Expect(!std::filesystem::exists(sidecar),
         "Failed to remove temporary, nonpermanent TOML file");

  for (auto [key, value] : {
      std::pair{"vsync", "maybe"},
      std::pair{"hulk_eor_vulkan_replay", "auto"},
      std::pair{"hulk_eor_xdk_capture", "on"},
      std::pair{"hulk_eor_xdk_source_mesh_capture", "unbounded"},
      std::pair{"hulk_eor_vulkan_replay", "true\ninjected=true"},
      std::pair{"native_x_renderer_scaling", "smaa"},
      std::pair{"native_x_renderer_antialiasing", "dlss_quality"},
      std::pair{"native_x_renderer_antialiasing", "on\\ninjected=true"},
      std::pair{"native_x_renderer_sharpness", "nan"},
      std::pair{"native_x_renderer_sharpness", "0.8"},
      std::pair{"native_x_renderer_sharpness", "0x1p-2"},
      std::pair{"native_x_renderer_sharpness", ".5"},
      std::pair{"native_x_renderer_sharpness", "0."},
      std::pair{"native_x_renderer_sharpness", "00.5"},
      std::pair{"native_x_renderer_sharpness", "0,5"},
      std::pair{"hulk_mouse_horizontal_multiplier", "01.0"},
      std::pair{"hulk_mouse_sensitivity", "0.0"},
      std::pair{"hulk_mouse_sensitivity", "20.1"},
      std::pair{"hulk_mouse_sensitivity", "nan"},
      std::pair{"hulk_original_subtitles", "2"},
      std::pair{"hulk_guest_swap_fps_cap", "-1"},
      std::pair{"game_data_root", "C:/untrusted"},
      std::pair{"hulk_bind_forward", "MouseWheelDown"},
      std::pair{"hulk_bind_fake_action", "W"},
      std::pair{"hulk_bind_primary", "A\\ninjected=true"},
      std::pair{"native_x_renderer_scaling", "nis\ninjected=true"},
  }) {
    Expect(!Save(config, key, value), "Unsafe setting should be rejected");
    Expect(Read(config) == changed, "Unsafe setting modified user TOML");
  }
  // This is the math for the ORIGINAL USA Hulk 3D camera hook, after its
  // PPC address, matrix layout and view lifetime are verified in Ghidra.
  // A host aspect is not a license to stretch UI, shadow or XDK surfaces.
  constexpr double guest_aspect = 16.0 / 9.0;
  const auto proj_16_9 = hulk::camera::AspectForView(
      1920.0, 1080.0, guest_aspect, 1.0);
  const auto proj_16_10 = hulk::camera::AspectForView(
      2560.0, 1600.0, guest_aspect, 1.0);
  const auto proj_ultra = hulk::camera::AspectForView(
      3440.0, 1440.0, guest_aspect, 1.0);
  const auto proj_4_3 = hulk::camera::AspectForView(
      1024.0, 768.0, guest_aspect, 1.0);
  Expect(proj_16_9.has_value() && proj_16_10.has_value() &&
         proj_ultra.has_value() && proj_4_3.has_value(),
         "Original 3D camera aspect math rejected legitimate resolutions");
  Expect(std::abs(proj_16_9->horizontal_focal_multiplier - 1.0) < 1e-8,
         "Original 16:9 camera must not be modified");
  Expect(proj_16_10->horizontal_focal_multiplier==1.0 &&
         std::abs(proj_16_10->vertical_focal_multiplier-0.9)<1e-8,
         "Real 16:10 must extend vertical FOV without cropping the sides");
  Expect(proj_ultra->horizontal_focal_multiplier < 1.0 &&
         proj_ultra->vertical_focal_multiplier==1.0 &&
         proj_4_3->horizontal_focal_multiplier==1.0 &&
         std::abs(proj_4_3->vertical_focal_multiplier-0.75)<1e-8 &&
         proj_4_3->vertical_fov_radians>proj_16_9->vertical_fov_radians,
         "Ultrawide must expand Hor+, 4:3 must expand Vert+ without cropping");
  Expect(proj_ultra->horizontal_fov_radians >
         proj_16_10->horizontal_fov_radians,
         "Original vertical-FOV-preserving projection would crop ultrawide");
  Expect(!hulk::camera::AspectForView(2560.0, 0.0, guest_aspect, 1.0) &&
         !hulk::camera::AspectForView(2560.0, 1600.0, guest_aspect, 0.0),
         "Invalid projection FOV/framebuffer must fail closed");
  const auto full_16_10 = hulk::display::FullScreen3DContract(2560, 1600);
  Expect(full_16_10.valid && full_16_10.host_width == 2560 &&
         full_16_10.host_height == 1600 &&
         std::abs(full_16_10.scale_x - 2.0) < 1e-8 &&
         std::abs(full_16_10.scale_y - 20.0/9.0) < 1e-8 &&
         std::abs(full_16_10.projection_x_multiplier - 1.0) < 1e-8 &&
         std::abs(full_16_10.projection_y_multiplier - 0.9) < 1e-8,
         "16:10 must extend vertical FOV with no side crop or stretched geometry");
  const auto full_16_9 = hulk::display::FullScreen3DContract(3840, 2160);
  Expect(full_16_9.valid &&
         std::abs(full_16_9.projection_x_multiplier - 1.0) < 1e-8,
         "Native 16:9 must not change 3D projection geometry");
  const auto full_ultra = hulk::display::FullScreen3DContract(3440, 1440);
  Expect(full_ultra.valid && full_ultra.host_width == 3440 &&
         full_ultra.host_height == 1440 &&
         full_ultra.projection_x_multiplier < 1.0 &&
         full_ultra.projection_y_multiplier == 1.0,
         "21:9 must extend horizontal FOV, not crop vertical scene");
  const auto full_4_3 = hulk::display::FullScreen3DContract(1024, 768);
  const auto full_32_9 = hulk::display::FullScreen3DContract(5120, 1440);
  const auto full_portrait=hulk::display::FullScreen3DContract(1080,1920);
  Expect(full_4_3.valid &&
         std::abs(full_4_3.projection_y_multiplier - 0.75)<1e-8 &&
         full_4_3.projection_x_multiplier==1.0 &&
         full_32_9.valid &&
         std::abs(full_32_9.projection_x_multiplier-0.5)<1e-8 &&
         full_portrait.valid &&
         full_portrait.projection_y_multiplier<0.35 &&
         full_portrait.projection_x_multiplier==1.0,
         "All supported aspect formats must expand the missing FOV axis");
  Expect(!hulk::display::FullScreen3DContract(0, 1080).valid &&
         !hulk::display::FullScreen3DContract(16384,16384).valid,
         "Invalid host pixel budget must not allocate GPU render targets");
  const auto fit_16_10 = hulk::display::FitOriginalPicture(2560, 1600);
  Expect(fit_16_10.valid && fit_16_10.width == 2560 &&
         fit_16_10.height == 1440 && fit_16_10.y == 80 &&
         fit_16_10.scale == 2.0 && fit_16_10.has_bars,
         "16:10 native 2560x1440 render/letterbox contract changed");
  const auto fit_16_9 = hulk::display::FitOriginalPicture(3840, 2160);
  Expect(fit_16_9.valid && fit_16_9.width == 3840 &&
         fit_16_9.height == 2160 && fit_16_9.scale == 3.0 &&
         !fit_16_9.has_bars,
         "4K native 3840x2160 render-size calculation changed");
  const auto fit_ultra = hulk::display::FitOriginalPicture(3440, 1440);
  Expect(fit_ultra.valid && fit_ultra.width == 2560 &&
         fit_ultra.height == 1440 && fit_ultra.x == 440 &&
         fit_ultra.scale == 2.0 && fit_ultra.has_bars,
         "Ultrawide should preserve safe game camera aspect until hook");
  const auto fit_small = hulk::display::FitOriginalPicture(1024, 768);
  Expect(fit_small.valid && fit_small.width == 1024 &&
         fit_small.height == 576 && fit_small.y == 96 &&
         fit_small.scale == 1.0,
         "Below-720p NativeX must not create sub-1x guest draw targets");
  // These fractional modes previously lost one pixel to floating-point
  // truncation, producing an inconsistent authored HUD safe rectangle.
  const auto fit_fractional=hulk::display::FitOriginalPicture(368,237,1280,720);
  Expect(fit_fractional.valid && fit_fractional.width==368 &&
         fit_fractional.height==207 && fit_fractional.y==15,
         "Fractional physical HUD fit must use exact integer ratios");
  const auto fit_other_source=hulk::display::FitOriginalPicture(490,306,1920,1080);
  Expect(fit_other_source.valid && fit_other_source.width==490 &&
         fit_other_source.height==275,
         "The limiting axis must use the entire physical client");
  for(const auto size:std::array<hulk::display::HostSize,18>{{
      {800,600},{1280,1024},{1366,768},{1920,1080},{1920,1200},
      {2560,1600},{3440,1440},{3840,2160},{5120,1440},{7680,4320},
      {1080,1920},{1920,1920},{2561,1601},{1234,999},{8000,400},
      {400,8000},{320,8192},{8192,200}}}) {
    const auto full=hulk::display::FullScreen3DContract(size.width,size.height);
    Expect(full.valid && full.host_width==size.width && full.host_height==size.height &&
           std::abs(full.scale_x*full.projection_x_multiplier-
                    full.scale_y*full.projection_y_multiplier)<1e-8,
           "Native physical projection must preserve pixel aspect without crop");
    const auto fit=hulk::display::FitOriginalPicture(size.width,size.height);
    Expect(fit.valid && fit.width<=size.width && fit.height<=size.height &&
           (fit.width==size.width || fit.height==size.height),
           "Display aspect must have an exact physical limiting axis");
    const uint64_t presented=(uint64_t(size.width)<<48u)|(uint64_t(size.height)<<32u)|
        (uint64_t(1280)<<16u)|720u;
    const auto first=hulk::display::MapPresentedNativeMenuPoint(presented,size,fit.x,fit.y);
    const auto last=hulk::display::MapPresentedNativeMenuPoint(presented,size,
        fit.x+fit.width-1u,fit.y+fit.height-1u);
    Expect(first && last && (*first)[0]==0.0f && (*first)[1]==0.0f &&
           (*last)[0]<1.0f && (*last)[1]<1.0f &&
           !hulk::display::MapPresentedNativeMenuPoint(presented,size,fit.x+fit.width,fit.y) &&
           !hulk::display::MapPresentedNativeMenuPoint(presented,size,fit.x,fit.y+fit.height),
           "Native menu pointer must match the exact half-open HUD viewport");
  }
  Expect(!hulk::display::FitOriginalPicture(0, 720).valid,
         "Zero-resolution framebuffer must fail closed");
  Write(config, "hulk_mouse_invert_x = true\nhulk_mouse_invert_y = true\nvsync = false\n");
  hulk::options::SetLiveConfigPath(config);
  Expect(hulk::options::SaveOriginalLookInversion(false,std::nullopt),
         "Original EoR yaw disabled option was not persisted");
  Expect(Read(config)=="hulk_mouse_invert_x = false\nhulk_mouse_invert_y = true\nvsync = false\n",
         "Original yaw update overwrote independent pitch or unrelated setting");
  Expect(hulk::options::SaveOriginalLookInversion(true,false),
         "Original EoR both-axis settings transaction failed");
  Expect(Read(config)=="hulk_mouse_invert_x = true\nhulk_mouse_invert_y = false\nvsync = false\n",
         "Original EoR both-axis settings did not survive transaction");
  for(unsigned attempt=0;attempt<100;++attempt) {
    Write(config,"hulk_mouse_invert_x = false\nhulk_mouse_invert_y = true\nvsync = false\n");
    bool original_ok=false,host_ok=false;
    std::thread original_menu([&]{original_ok=hulk::options::SaveOriginalLookInversion(true,false);});
    std::thread pc_menu([&]{host_ok=Save(config,"vsync","true");});
    original_menu.join();pc_menu.join();
    Expect(original_ok && host_ok,"Concurrent original and PC option writes failed");
    Expect(Read(config)=="hulk_mouse_invert_x = true\nhulk_mouse_invert_y = false\nvsync = true\n",
           "Concurrent menu writes lost a setting");
  }
  // Asset-folder selection is another writer of the very same TOML.
  // Verify cross-component concurrency, not just two calls to Save().
  for(unsigned attempt=0;attempt<100;++attempt) {
    Write(config,"game_data_root = \"old\"\nvsync = false\n");
    bool folder_ok=false,setting_ok=false;
    std::thread folder([&]{folder_ok=hulk::assets::config::SaveGameDataRoot(config,
        std::filesystem::path("C:/Games/Hulk"));});
    std::thread setting([&]{setting_ok=Save(config,"vsync","true");});
    folder.join();setting.join();
    Expect(folder_ok && setting_ok,"Concurrent asset root and setting writes failed");
    Expect(Read(config)=="game_data_root = \"C:/Games/Hulk\"\nvsync = true\n",
           "Asset root or setting lost during shared TOML transaction");
  }
  // The original EoR UI and ImGui can use the same settings transaction.
  // Rejected values must never reach the engine; restart-only values
  // must not invoke an unsafe live swapchain/device reconfiguration.
  unsigned live_calls=0;
  unsigned display_calls=0;
  const auto apply=[&](std::string_view key,std::string_view value) {
    if(key=="display_mode") {
      ++display_calls;
      return hulk::display::ParseHostDisplayMode(value).has_value();
    }
    ++live_calls;
    Expect(key=="vsync" && value=="false","Unexpected live PC setting");
    return true;
  };
  const auto live_commit=hulk::options::CommitLivePcMenuValue("vsync","false",apply);
  Expect(live_commit.persisted && live_commit.live_applied && !live_commit.RestartRequired() &&
         live_calls==1,"Shared PC menu live setting was not applied");
  const auto deferred=hulk::options::CommitLivePcMenuValue("fullscreen","true",apply);
  Expect(deferred.persisted && !deferred.live_applied && deferred.RestartRequired() &&
         live_calls==1,"Restart-only setting reached live engine");
  const auto deferred_binding=hulk::options::CommitOriginalPcMenuValue("hulk_bind_confirm","Space",apply);
  Expect(deferred_binding.RestartRequired() && live_calls==1,
         "Original menu confirmation key must not change during navigation");
  const auto aliases=hulk::options::CommitOriginalPcMenuValue("hulk_bind_confirm","Space,Enter",apply);
  Expect(aliases.persisted && aliases.RestartRequired() && live_calls==1,
         "Menu navigation must persist both keys without changing a held binding");
  for(const char* bad:{"Space,",",Esc","W,,Enter","MouseLeft,Unknown","Enter,\nSpace","F,\""})
    Expect(!hulk::options::CommitOriginalPcMenuValue("hulk_bind_confirm",bad,apply).persisted,
           "Invalid keyboard list reached settings storage");
  const auto invalid_binding=hulk::options::CommitOriginalPcMenuValue("hulk_bind_confirm","InvalidKey",apply);
  Expect(!invalid_binding.persisted && live_calls==1,"Invalid deferred binding reached live engine");
  const auto rejected=hulk::options::CommitLivePcMenuValue("vsync","invalid",apply);
  Expect(!rejected.persisted && !rejected.live_applied && !rejected.RestartRequired() &&
         live_calls==1,"Invalid setting reached live engine");
  {
    const auto failing_setter=[](std::string_view,std::string_view)->bool {
      throw std::runtime_error("synthetic host setter failure");
    };
    const auto committed=hulk::options::CommitOriginalPcMenuValue("vsync","false",failing_setter);
    Expect(committed.RestartRequired() && Read(config).find("vsync = false")!=std::string::npos,
           "A failed live setter lost a persisted native menu change");
    unsigned called=0;
    const auto failed_persist=hulk::options::CommitPcMenuValue("vsync","true",
        failing_setter,[&](std::string_view,std::string_view){++called;return true;});
    Expect(!failed_persist.persisted && called==0,"Failed persistence reached live setter");
  }
  {
    using hulk::display::HostDisplayModeName;
    using hulk::display::ParseHostDisplayMode;
    for(const auto mode:{"Windowed","Borderless","Exclusive"}) {
      const auto flags=ParseHostDisplayMode(mode);
      Expect(flags.has_value(),"Display mode parser rejected supported choice");
      const auto f=flags->fullscreen?"true":"false";
      const auto e=flags->exclusive?"true":"false";
      Expect(HostDisplayModeName(f,e)==mode,"Display mode flags failed roundtrip");
      const auto result=hulk::options::CommitOriginalPcMenuValue("display_mode",mode,apply);
      Expect(result.persisted && result.live_applied && !result.RestartRequired() &&
             live_calls==1 && display_calls>0,
             "Display mode was saved but not applied to the native window");
      const auto saved=Read(config);
      Expect(saved.find(std::string("fullscreen = ")+f)!=std::string::npos &&
             saved.find(std::string("fullscreen_exclusive = ")+e)!=std::string::npos &&
             saved.find("display_mode =")==std::string::npos,"Display mode was not saved as two real flags");
    }
    const auto before=Read(config);
    const auto display_calls_before_invalid=display_calls;
    Expect(!hulk::options::CommitOriginalPcMenuValue("display_mode","invalid",apply).persisted &&
           Read(config)==before && live_calls==1 &&
           display_calls==display_calls_before_invalid,
           "Invalid display mode modified config or reached the native handler");
    Expect(HostDisplayModeName("false","true")=="Windowed" &&
           HostDisplayModeName("1","0")=="Borderless" &&
           HostDisplayModeName("unknown","false").empty(),"Display flag observation mismatch");
  }
  Expect(hulk::options::SaveLiveWindowSize(2560,1600),"Shared native resolution save failed");
  const auto persisted=Read(config);
  Expect(persisted.find("window_width = 2560")!=std::string::npos &&
         persisted.find("window_height = 1600")!=std::string::npos &&
         persisted.find("fullscreen = true")!=std::string::npos &&
         persisted.find("vsync = false")!=std::string::npos,
         "Shared menu changes were not persisted");
  {
    using namespace hulk::eor::ui;
    OriginalPcStorageMenu menu;
    PcMenuVisual visual;
    auto paint=[&](const PcMenuVisual& frame){visual=frame;return true;};
    bool muted=false;
    auto read=[&](std::string_view key) -> std::string {
      if(key=="window_size")return "1920x1200";
      if(key=="hulk_original_music_volume" || key=="hulk_original_sfx_volume" ||
         key=="hulk_original_dialog_volume")return "50";
      return key=="audio_mute" && muted?"true":"false";
    };
    auto action=[&](std::string_view key,std::string_view value){
      return hulk::options::CommitOriginalPcMenuValue(key,value,
          [&](std::string_view k,std::string_view v){
            Expect(k=="audio_mute","Restart-only setting applied while navigating");
            muted=v=="true";return true;
          });
    };
    auto event=[&](PcEvent ev){return menu.Handle(10,20,ev,true,paint,read,action);};
    Expect(menu.Enter(10,20,paint) && event(PcEvent::Select) && visual.title=="PC Settings" &&
           visual.count==kPcSettingsCategories.size(),"Original categories unavailable");
    // Select what the player actually sees rather than assuming fixed category
    // offsets. A new settings page must not break unrelated audio tests.
    const auto select_category=[&](std::string_view name,const auto& send) {
      Expect(visual.title=="PC Settings" && visual.count>0 && visual.count<=visual.rows.size(),
             "Original category list unavailable");
      const auto selected="> "+std::string(name);
      const auto category_attempts=visual.count;
      for(size_t category_index=0;category_index<category_attempts;++category_index) {
        if(std::find(visual.rows.begin(),visual.rows.end(),selected)!=visual.rows.end()) {
          Expect(send(PcEvent::Select),"Original category could not open");return;
        }
        Expect(send(PcEvent::Down),"Original category navigation failed");
      }
      throw std::runtime_error("Original category missing: "+std::string(name));
    };
    select_category("Display",event);
    Expect(visual.title.starts_with("Display") && event(PcEvent::Down),
           "Original settings page did not select its resolution row");
    Expect(event(PcEvent::Increase) && visual.compact.find("2560x1600 (restart)")!=std::string::npos,
           "Original resolution action did not display its pending setting");
    const auto text=Read(config);
    Expect(text.find("window_width = 2560")!=std::string::npos &&
           text.find("window_height = 1600")!=std::string::npos &&
           text.find("window_size =")==std::string::npos,"Resolution transaction malformed");
    Expect(event(PcEvent::Back),"Original Display page could not return");
    select_category("Graphics",event);
    Expect(visual.title.starts_with("Graphics") && event(PcEvent::Back),
           "Original Graphics page could not open and return");
    select_category("Controls",event);
    Expect(visual.title.starts_with("Controls") && event(PcEvent::Back),
           "Original Controls page could not open and return");
    select_category("Enhancements",event);
    Expect(visual.title.starts_with("Enhancements") &&
           std::none_of(visual.rows.begin(),visual.rows.end(),[](const auto& menu_row){
             return menu_row.find("Native Documents saves")!=std::string::npos;
           }) && event(PcEvent::Back),"Original Enhancements page exposes retired storage toggle");
    select_category("Audio",event);
    Expect(visual.title.starts_with("Audio") && !muted && Read(config)==text,
           "Original page navigation unexpectedly changed settings");
    Expect(event(PcEvent::Increase) && muted,"Original audio page failed to apply mute");
    Expect(event(PcEvent::Down) && event(PcEvent::Increase) &&
           visual.compact.find("Music volume = 60 (restart)")!=std::string::npos,
           "Original music preference not selectable");
    Expect(event(PcEvent::Down) && event(PcEvent::Decrease) &&
           visual.compact.find("Effects volume = 40 (restart)")!=std::string::npos,
           "Original effects preference not selectable");
    Expect(event(PcEvent::Down) && event(PcEvent::Increase) &&
           visual.compact.find("Dialogue volume = 60 (restart)")!=std::string::npos,
           "Original dialogue preference not selectable");
    const auto audio_text=Read(config);
    Expect(audio_text.find("hulk_original_music_volume = 60")!=std::string::npos &&
           audio_text.find("hulk_original_sfx_volume = 40")!=std::string::npos &&
           audio_text.find("hulk_original_dialog_volume = 60")!=std::string::npos,
           "Original audio preferences not persisted");
    Expect(hulk::options::IsLivePcMenuOption("hulk_original_havok_catchup"),
           "Live Havok scheduler switch should not require restart");
    Expect(event(PcEvent::Back) && visual.title=="PC Settings" &&
           event(PcEvent::Back) && visual.count==0,"Original settings page failed to return");
    // Settings owns only navigation; quitting belongs to the original main menu.
    Expect(event(PcEvent::Select) && visual.title=="PC Settings" &&
           visual.count==kPcSettingsCategories.size() && visual.count==5,
           "Settings must expose exactly five categories");
    for (const auto& category:kPcSettingsCategories) {
      Expect(std::none_of(visual.rows.begin(),visual.rows.end(),[](const auto& row){
        return row.find("Exit to Windows")!=std::string::npos;
      }),"Settings must not expose the retired exit action");
      select_category(category.name,event);
      Expect(visual.title.starts_with(category.name) &&
             event(PcEvent::Back) && visual.title=="PC Settings",
             "Repeated category navigation failed");
    }
    Expect(event(PcEvent::Back) && visual.count==0 && Read(config)==audio_text,
           "Settings navigation must return without modifying preferences");
  }
  {
    const auto* fog=hulk::options::FindPcMenuRow("hulk_original_fog_distance_multiplier");
    Expect(fog && hulk::eor::ui::PcStorageRowOption(*fog,hulk::eor::ui::PcSettingsSection::Graphics),
           "Original graphics page lacks fog-distance control");
    unsigned fog_calls=0;
    const auto fog_apply=[&](std::string_view key,std::string_view value){
      ++fog_calls;return key=="hulk_original_fog_distance_multiplier" && value=="4";
    };
    Expect(hulk::options::CommitOriginalPcMenuValue(fog->key,"4",fog_apply).live_applied &&
           fog_calls==1,"Fog multiplier not applied live");
    Expect(!hulk::options::CommitOriginalPcMenuValue(fog->key,"5",fog_apply).persisted &&
           fog_calls==1,"Invalid fog multiplier accepted");
    Expect(Read(config).find("hulk_original_fog_distance_multiplier = 4")!=std::string::npos,
           "Fog distance preference not saved");
  }
  {
    for(const auto& item : std::array<std::pair<std::string_view,std::string_view>,3>{{
      {"hulk_city_far_plane","8000.0"},
      {"hulk_city_zone_buffer","500.0"},
      {"hulk_city_lod_multiplier","5.0"}}}) {
      const auto* row=hulk::options::FindPcMenuRow(item.first);
      Expect(row && hulk::eor::ui::PcStorageRowOption(*row,hulk::eor::ui::PcSettingsSection::Graphics),
             "Missing city distance row in original graphics page");
      Expect(hulk::options::IsPcMenuChoice(*row,item.second),"City preset not selectable");
      unsigned lod_live_calls=0;
      const auto result=hulk::options::CommitOriginalPcMenuValue(item.first,item.second,
          [&](std::string_view,std::string_view){++lod_live_calls;return true;});
      Expect(result.persisted && result.RestartRequired() && !lod_live_calls,
             "Archive-only setting must persist without claiming live application");
      Expect(Read(config).find(std::string(item.first)+" = "+std::string(item.second))!=std::string::npos,
             "City preset missing from existing configuration");
      Expect(!hulk::options::CommitOriginalPcMenuValue(item.first,"99999.0",
          [](std::string_view,std::string_view){return true;}).persisted,
             "Invalid city preset accepted");
    }
  }
  {
    Expect(!hulk::options::FindPcMenuRow("hulk_native_pc_saves"),
           "Mandatory native storage must not be a menu toggle");
    unsigned save_live_calls=0;
    auto apply_save=[&](std::string_view,std::string_view){++save_live_calls;return true;};
    const auto before=Read(config);
    for(const auto value:{"true","false","invalid"})
      Expect(!hulk::options::CommitOriginalPcMenuValue("hulk_native_pc_saves",value,apply_save).persisted,
             "Retired storage policy accepted a user menu change");
    Expect(save_live_calls==0 && Read(config)==before,
           "A mounted save root or its configuration was changed during gameplay");
  }
  {
    const auto* fps=hulk::options::FindPcMenuRow("hulk_guest_swap_fps_cap");
    Expect(fps && hulk::eor::ui::PcStorageNextValue(*fps,"144",true)=="165" &&
           hulk::eor::ui::PcStorageNextValue(*fps,"165",true)=="240" &&
           hulk::eor::ui::PcStorageNextValue(*fps,"240",true)=="0",
           "High refresh FPS presets do not cycle correctly");
    unsigned calls=0;
    const auto apply_fps=[&](std::string_view key,std::string_view value){
      ++calls;return key=="hulk_guest_swap_fps_cap"&&(value=="165"||value=="240");
    };
    Expect(hulk::options::CommitOriginalPcMenuValue(fps->key,"165",apply_fps).live_applied &&
           hulk::options::CommitOriginalPcMenuValue(fps->key,"240",apply_fps).live_applied &&
           calls==2,"High refresh FPS settings failed");
    Expect(!hulk::options::CommitOriginalPcMenuValue(fps->key,"241",apply_fps).persisted &&
           calls==2,"Invalid FPS above SDK cap was accepted");
    Expect(Read(config).find("hulk_guest_swap_fps_cap = 240")!=std::string::npos,
           "High refresh FPS preference not persisted");
  }
  hulk::options::PcMenuPageSession page;
  unsigned bind_rows=0;
  for(const auto& row:hulk::options::kPcMenuRows)
    if(row.kind==hulk::options::PcMenuRowKind::Binding) {
      ++bind_rows;
      Expect(hulk::options::IsBindingOption(row.key),"Unexpected menu binding");
    }
  Expect(bind_rows==21,"Menu binding coverage incomplete");
  unsigned original_bind_rows=0,deferred_bind_rows=0;
  for(const auto& row:hulk::options::kPcMenuRows)
    if(row.kind==hulk::options::PcMenuRowKind::Binding &&
       hulk::eor::ui::PcStorageRowOption(row,hulk::eor::ui::PcSettingsSection::Controls)){
      ++original_bind_rows;
      if(hulk::options::OriginalPcMenuDeferredBinding(row.key))++deferred_bind_rows;
    }
  Expect(original_bind_rows==21 && deferred_bind_rows==9,
         "Original EoR controls do not expose all bindings with navigation protection");
  page.Enter(10,1);
  Expect(!page.Select(10,2,"vsync","false",apply).persisted,
         "Stale page generation accepted");
  Expect(!page.Select(10,1,"vsync","invalid",apply).persisted,
         "Unknown menu choice accepted");
  Expect(page.Select(10,1,"vsync","false",apply).live_applied,
         "Native menu row was not applied");
  Expect(page.Resolution(10,1,2560,1600),"Native menu resolution rejected");
  Expect(page.Select(10,1,"hulk_eor_xdk_source_mesh_capture","true",apply).RestartRequired(),
         "Source mesh capture was not persisted as restart-only");
  const auto capture=Read(config);
  Expect(capture.find("hulk_eor_xdk_source_mesh_capture = true")!=std::string::npos &&
         capture.find("hulk_eor_xdk_capture = true")!=std::string::npos,
         "Source mesh capture lost its parent capture dependency");
  unsigned exits=0;
  Expect(!page.ConfirmExit(10,1,true,[&]{++exits;}),
         "Exit without confirmation request accepted");
  Expect(page.RequestExit(10,1),"Exit request failed");
  Expect(!page.Select(10,1,"vsync","false",apply).persisted,
         "Setting applied while exit confirmation pending");
  Expect(page.ConfirmExit(10,1,false,[&]{++exits;}) && exits==0,
         "Cancel exit closed game");
  Expect(page.RequestExit(10,1) &&
         page.ConfirmExit(10,1,true,[&]{++exits;}) && exits==1,
         "Confirmed exit not delivered exactly once");
  Expect(!page.Owns(10,1),"Closed page retained ownership");
  hulk::options::SetLiveConfigPath({});
  Write(config, "vsync = true\nvsync = false\n");
  Expect(!Save(config, "vsync", "true"), "Duplicate TOML keys must be refused");
  Expect(Read(config) == "vsync = true\nvsync = false\n",
         "Duplicate keys modified unexpectedly");
  // The live CVar registry uses a flat TOML document. A missing key
  // must never be silently inserted inside a nested table or string.
  for(const std::string unsupported:{
      "game_data_root = \"\"\n[graphics]\nvsync = true\n",
      "[graphics]\nwindow_width = 1280\n",
      "\"vsync\" = true\n",
      "description = \"\"\"\nvsync = true\n\"\"\"\n",
      "description = '''\nvsync = true\n'''\n"}) {
    Write(config,unsupported);
    Expect(!Save(config,"vsync","false") && Read(config)==unsupported,
           "Unsupported TOML scope modified by menu");
  }
  Write(config, "game_data_root = \"\"\n");
  Expect(Save(config, "vsync", "true"),
         "Missing but known setting should be appended once");
  Expect(Read(config).find("vsync = true\n") != std::string::npos,
         "New setting was not appended");
  // Native Windows editors often preserve UTF-8 BOM. Replacing the
  // first setting must keep the BOM without adding a second TOML key.
  Write(config, "\xEF\xBB\xBF" "vsync = true\r\n");
  Expect(Save(config, "vsync", "false"),
         "UTF-8 BOM-prefixed first key update failed");
  const std::string bom = Read(config);
  Expect(bom.size() >= 6 &&
         static_cast<unsigned char>(bom[0]) == 0xef &&
         static_cast<unsigned char>(bom[1]) == 0xbb &&
         static_cast<unsigned char>(bom[2]) == 0xbf,
         "UTF-8 BOM was discarded during NativePC options save");
  Expect(bom.find("vsync = false") == 3 &&
         bom.find("vsync =", 4) == std::string::npos,
         "BOM caused a second or stale first TOML setting");
  std::filesystem::remove(config);
  Expect(!Save(config, "vsync", "true"),
         "Do not create a second permanent TOML when the original is missing");
  return 0;
} catch(const std::exception& error) {
  std::fprintf(stderr,"[HULK/OPTIONS-TEST] failed: %s\n",error.what());
  return 1;
} catch(...) {
  std::fputs("[HULK/OPTIONS-TEST] unknown exception\n",stderr);
  return 1;
}
