#include "common/scaffold.h"

#include <cctype>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

std::string sanitizeTargetName(std::string raw) {
  if (raw.empty()) {
    return "cps2_mod";
  }
  for (char &c : raw) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
      c = '_';
    }
  }
  if (std::isdigit(static_cast<unsigned char>(raw.front()))) {
    raw.insert(raw.begin(), '_');
  }
  return raw;
}

void writeTextFile(const fs::path &path, const std::string &content) {
  if (fs::exists(path)) {
    throw std::runtime_error("Refusing to overwrite existing file: " +
                             path.string());
  }
  std::ofstream out(path);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to create file: " + path.string());
  }
  out << content;
}

std::string formatSdkCmakeExpr(const fs::path &canonicalTargetDir,
                               const fs::path &canonicalSdkDir) {
  const fs::path repoRoot = canonicalSdkDir.parent_path();
  std::error_code ec;
  const fs::path relToRoot = fs::relative(canonicalTargetDir, repoRoot, ec);
  if (!ec && !relToRoot.empty() && relToRoot.native().rfind("..", 0) != 0) {
    const fs::path relSdk =
        fs::relative(canonicalSdkDir, canonicalTargetDir, ec);
    if (!ec && !relSdk.empty()) {
      return "${CMAKE_CURRENT_SOURCE_DIR}/" + relSdk.generic_string();
    }
  }
  return canonicalSdkDir.generic_string();
}

void writePatchProject(const ScaffoldOptions &opts, const std::string &name,
                       const std::string &sdkPathStr) {
  const std::string baseZipHint =
      opts.baseZipPath.empty()
          ? ""
          : fs::weakly_canonical(opts.baseZipPath).generic_string();

  std::string cmake;
  cmake += "cmake_minimum_required(VERSION 3.20)\n\n";
  cmake += "set(_default_sdk_dir \"" + sdkPathStr + "\")\n";
  cmake += "if(DEFINED ENV{CPS2_SDK_DIR} AND NOT \"$ENV{CPS2_SDK_DIR}\" "
           "STREQUAL \"\")\n"
           "    set(_default_sdk_dir \"$ENV{CPS2_SDK_DIR}\")\n"
           "endif()\n";
  cmake += "set(CPS2_SDK_DIR \"${_default_sdk_dir}\" CACHE PATH \"Path to "
           "cps2-sdk/sdk\")\n";
  cmake += "set(CMAKE_TOOLCHAIN_FILE "
           "\"${CPS2_SDK_DIR}/cmake/m68k-toolchain.cmake\")\n\n";
  cmake += "project(" + name + " LANGUAGES C CXX)\n\n";

  cmake += "set(_default_base_zip \"" + baseZipHint + "\")\n";
  cmake +=
      "if(DEFINED ENV{CPS2_BASE_ZIP} AND NOT \"$ENV{CPS2_BASE_ZIP}\" STREQUAL "
      "\"\")\n"
      "    set(_default_base_zip \"$ENV{CPS2_BASE_ZIP}\")\n"
      "endif()\n\n"
      "set(BASE_ROM_ZIP \"${_default_base_zip}\" CACHE FILEPATH \"Path to base "
      "CPS2 ROM zip\")\n"
      "if(NOT BASE_ROM_ZIP OR NOT EXISTS \"${BASE_ROM_ZIP}\")\n"
      "    message(FATAL_ERROR\n"
      "        \"Base ROM zip not found. Pass "
      "-DBASE_ROM_ZIP=/path/to/game.zip \"\n"
      "        \"or set the CPS2_BASE_ZIP environment variable.\"\n"
      "    )\n"
      "endif()\n\n"
      "set(CPS2_BUILD_EXAMPLES OFF CACHE BOOL \"\" FORCE)\n"
      "add_subdirectory(\"${CPS2_SDK_DIR}\" sdk_build)\n\n"
      "get_filename_component(_rom_zip_name \"${BASE_ROM_ZIP}\" NAME)\n"
      "set(OUT_ROM_ZIP \"${CMAKE_CURRENT_BINARY_DIR}/${_rom_zip_name}\")\n\n"
      "cps2_add_patch(" +
      name +
      "\n"
      "    BASE_ZIP   \"${BASE_ROM_ZIP}\"\n"
      "    OUT_ZIP    \"${OUT_ROM_ZIP}\"\n"
      "    RAM_ORIGIN " +
      opts.ramOriginHex +
      "\n"
      "    RAM_LENGTH " +
      opts.ramLengthHex +
      "\n"
      "    INCLUDE_DIRS\n"
      "        \"${CMAKE_CURRENT_SOURCE_DIR}/include\"\n"
      "        \"${CMAKE_CURRENT_BINARY_DIR}\"\n"
      "    SOURCES\n"
      "        src/main.cpp\n"
      ")\n";

  const std::string patchH =
      "#pragma once\n\n"
      "#include \"cps2_patch.h\"\n"
      "#include <stdint.h>\n\n"
      "namespace mod {\n\n"
      "// Game-specific 68000 ROM hook sites and Work RAM (0xff0000+) "
      "addresses\n"
      "namespace addr {\n"
      "// constexpr uint32_t kGameplayTick = 0x001234u;\n"
      "// constexpr uint32_t kP1Health     = 0xff8450u;\n"
      "} // namespace addr\n\n"
      "struct ModState {\n"
      "  uint32_t frame_counter = 0u;\n"
      "};\n\n"
      "extern ModState g_state;\n\n"
      "} // namespace mod\n";

  const std::string mainCpp =
      "#include \"patch.h\"\n\n"
      "namespace mod {\n"
      "ModState g_state{};\n"
      "} // namespace mod\n\n"
      "// Runs once per frame on the 68000 VBlank interrupt (Supervisor "
      "Stack).\n"
      "// Note: cps2_patcher automatically initializes .data and .bss before "
      "hooks run.\n"
      "CPS2_VBLANK_HOOK(on_vblank) {\n"
      "  ++mod::g_state.frame_counter;\n"
      "}\n\n"
      "// Tips for fast hooks:\n"
      "// - Mark rare/menu helpers CPS2_COLD so -flto keeps hot hook frames "
      "small.\n"
      "// - Cache static/periodic HUDs in DirtyObjBatch or ThrottledObjBatch "
      "instead\n"
      "//   of reformatting text every frame.\n"
      "// - Pass cps2::patch::SkipInit on secondary hot hooks once an earlier "
      "hook\n"
      "//   handles one-time .data/.bss init.\n"
      "// - Set RAM_ORIGIN in CMakeLists.txt to unused Work RAM (0xffxxxx) "
      "before\n"
      "//   building .mra files for MiSTer or real hardware.\n"
      "//\n"
      "// Example: Hooking a user-mode gameplay routine with a large C++ call "
      "tree.\n"
      "// Pass cps2::patch::PrivateStack so deep calls do not overflow "
      "the game's\n"
      "// small per-task User Stack (USP):\n"
      "//\n"
      "// CPS2_HOOK(mod::addr::kGameplayTick, on_game_tick,\n"
      "//           cps2::patch::PrivateStack | cps2::patch::SkipInit) {\n"
      "//   cps2::write16(mod::addr::kP1Health, 0x0120u);\n"
      "// }\n";

  const std::string gitignore = "build/\n*.zip\n*.mra\n";

  writeTextFile(opts.targetDir / "CMakeLists.txt", cmake);
  writeTextFile(opts.targetDir / "include" / "patch.h", patchH);
  writeTextFile(opts.targetDir / "src" / "main.cpp", mainCpp);
  writeTextFile(opts.targetDir / ".gitignore", gitignore);
}

void writeHomebrewProject(const ScaffoldOptions &opts, const std::string &name,
                          const std::string &sdkPathStr) {
  std::string cmake;
  cmake += "cmake_minimum_required(VERSION 3.20)\n\n";
  cmake += "set(_default_sdk_dir \"" + sdkPathStr + "\")\n";
  cmake += "if(DEFINED ENV{CPS2_SDK_DIR} AND NOT \"$ENV{CPS2_SDK_DIR}\" "
           "STREQUAL \"\")\n"
           "    set(_default_sdk_dir \"$ENV{CPS2_SDK_DIR}\")\n"
           "endif()\n";
  cmake += "set(CPS2_SDK_DIR \"${_default_sdk_dir}\" CACHE PATH \"Path to "
           "cps2-sdk/sdk\")\n";
  cmake += "set(CMAKE_TOOLCHAIN_FILE "
           "\"${CPS2_SDK_DIR}/cmake/m68k-toolchain.cmake\")\n\n";
  cmake += "project(" + name + " LANGUAGES C CXX ASM)\n\n";
  cmake +=
      "option(CPS2_ENCRYPT \"Encrypt output program ROM and generate .key\" "
      "OFF)\n\n"
      "set(CPS2_BUILD_EXAMPLES OFF CACHE BOOL \"\" FORCE)\n"
      "add_subdirectory(\"${CPS2_SDK_DIR}\" sdk_build)\n\n"
      "cps2_add_homebrew(" +
      name +
      "\n"
      "    SOURCES      src/main.cpp\n"
      "    INCLUDE_DIRS \"${CMAKE_CURRENT_SOURCE_DIR}/include\"\n"
      ")\n";

  const std::string gameH = "#pragma once\n\n"
                            "#include \"cps2.h\"\n"
                            "#include <stdint.h>\n\n"
                            "namespace game {\n\n"
                            "constexpr int kScreenWidth  = cps2::kScreenWidth;\n"
                            "constexpr int kScreenHeight = cps2::kScreenHeight;\n\n"
                            "struct GameState {\n"
                            "  uint32_t frame_counter = 0u;\n"
                            "};\n\n"
                            "extern GameState g_state;\n\n"
                            "} // namespace game\n";

  const std::string mainCpp =
      "#include \"game.h\"\n\n"
      "namespace game {\n"
      "GameState g_state{};\n"
      "} // namespace game\n\n"
      "void cps2::on_vblank() {\n"
      "  ++game::g_state.frame_counter;\n"
      "  cps2::text::print_uint(10, 14, 0, game::g_state.frame_counter, 6);\n"
      "  cps2::palette::commit();\n"
      "}\n\n"
      "int main() {\n"
      "  cps2::video::init(cps2::LayerMask::Scroll1 | cps2::LayerMask::Obj);\n"
      "  cps2::sprite::clear_all();\n\n"
      "  cps2::palette::set_backdrop(cps2::rgb(0x01, 0x02, 0x05));\n"
      "  cps2::text::set_color(0, cps2::color::kWhite);\n"
      "  cps2::palette::commit();\n\n"
      "  cps2::text::clear();\n"
      "  cps2::text::print(10, 12, 0, \"HELLO CPS2!\");\n\n"
      "  for (;;) {\n"
      "    cps2::halt_until_vblank();\n"
      "  }\n"
      "}\n";

  const std::string gitignore = "build/\n*.zip\n*.mra\n";

  writeTextFile(opts.targetDir / "CMakeLists.txt", cmake);
  writeTextFile(opts.targetDir / "include" / "game.h", gameH);
  writeTextFile(opts.targetDir / "src" / "main.cpp", mainCpp);
  writeTextFile(opts.targetDir / ".gitignore", gitignore);
}

} // namespace

fs::path resolveDefaultSdkDir(const fs::path &argv0) {
  std::error_code ec;
  fs::path exePath = fs::weakly_canonical(argv0, ec);
  if (ec || exePath.empty()) {
    return {};
  }
  fs::path dir = exePath.parent_path();
  for (int i = 0; i < 5 && !dir.empty(); ++i) {
    const fs::path candidate = dir / "sdk";
    if (fs::exists(candidate / "CMakeLists.txt")) {
      return fs::weakly_canonical(candidate, ec);
    }
    dir = dir.parent_path();
  }
  return {};
}

void generateProjectScaffold(const ScaffoldOptions &opts) {
  if (opts.targetDir.empty()) {
    throw std::runtime_error("Project directory path cannot be empty");
  }

  fs::path resolvedSdk = opts.sdkDir;
  if (resolvedSdk.empty()) {
    throw std::runtime_error(
        "Could not auto-detect cps2-sdk/sdk directory; pass --sdk-dir <path>");
  }
  if (!fs::exists(resolvedSdk / "CMakeLists.txt")) {
    throw std::runtime_error("Invalid --sdk-dir (CMakeLists.txt not found): " +
                             resolvedSdk.string());
  }
  resolvedSdk = fs::weakly_canonical(resolvedSdk);

  const std::string projName = sanitizeTargetName(
      opts.projectName.empty() ? opts.targetDir.filename().string()
                               : opts.projectName);

  fs::create_directories(opts.targetDir / "src");
  fs::create_directories(opts.targetDir / "include");

  const fs::path canonicalTarget = fs::weakly_canonical(opts.targetDir);
  const std::string sdkPathStr =
      formatSdkCmakeExpr(canonicalTarget, resolvedSdk);

  if (opts.isPatch) {
    writePatchProject(opts, projName, sdkPathStr);
  } else {
    writeHomebrewProject(opts, projName, sdkPathStr);
  }

  std::cout << "Created CPS2 " << (opts.isPatch ? "patch" : "homebrew")
            << " project '" << projName << "' in "
            << fs::weakly_canonical(opts.targetDir).string() << "\n"
            << "Next steps:\n"
            << "  cmake -S \"" << opts.targetDir.string() << "\" -B \""
            << (opts.targetDir / "build").string() << "\"\n"
            << "  cmake --build \"" << (opts.targetDir / "build").string()
            << "\"\n";
}
