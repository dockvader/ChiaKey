// Writes the fixture lexicon (FixtureLexicon.h) into a directory, for
// run-ibus-e2e.sh. Usage: chiakey_make_fixture_lexicon DIR
#include <cstdio>
#include <string>

#include "FixtureLexicon.h"

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s DIR\n", argv[0]);
    return 2;
  }
  std::string error;
  if (!ChiaKeyLinux::WriteFixtureLexicon(argv[1], &error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  return 0;
}
