#include "packer/packer_cli.h"

#include <exception>
#include <iostream>

int main(int argc, char **argv) {
  try {
    const auto opts = parsePackerArgs(argc, argv);
    return runPacker(opts, argv[0]);
  } catch (const std::exception &ex) {
    std::cerr << "cps2_packer error: " << ex.what() << "\n";
    return 1;
  }
}
