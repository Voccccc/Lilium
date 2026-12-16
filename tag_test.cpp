// SPDX-License-Identifier: GPL-3.0-only
#include "tags.hpp"
int wmain(int argc, wchar_t **argv) {
  if (argc != 2)
    return 1;
  try {
    auto root = fs::path(L"tag-test") / to_wstring(GetTickCount64());
    fs::create_directories(root);
    auto path = root / fs::path(argv[1]).filename();
    fs::copy_file(argv[1], path);
    metadata::saveFile(path, {L"冬の花", L"Artist É", L"Lilium"});
    metadata::validateAudio(argv[1], path);
    bool backup = false;
    for (auto &entry : fs::directory_iterator(root))
      if (entry.path().extension() == L".bak") {
        backup = true;
        metadata::validateAudio(argv[1], entry.path());
      }
    return backup ? 0 : 2;
  } catch (...) {
    return 3;
  }
}
