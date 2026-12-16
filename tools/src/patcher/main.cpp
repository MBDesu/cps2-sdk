#include "patcher/patcher_cli.h"

#include <exception>
#include <iostream>

int main(int argc, char **argv) {
  try {
    const auto opts = parsePatcherArgs(argc, argv);
    return runPatcher(opts, argv[0]);
  } catch (const std::exception &ex) {
    std::cerr << "cps2_patcher error: " << ex.what() << "\n";
    return 1;
  }
}
