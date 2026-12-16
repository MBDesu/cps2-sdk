#pragma once
#ifndef MODULE_COMMON_SCAFFOLD_H
#define MODULE_COMMON_SCAFFOLD_H

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

struct ScaffoldOptions {
  bool isPatch = true;
  fs::path targetDir;
  std::string projectName;
  fs::path sdkDir;
  fs::path baseZipPath;
  std::string ramOriginHex = "0x660000";
  std::string ramLengthHex = "0x004000";
};

fs::path resolveDefaultSdkDir(const fs::path &argv0);
void generateProjectScaffold(const ScaffoldOptions &opts);

#endif // MODULE_COMMON_SCAFFOLD_H
