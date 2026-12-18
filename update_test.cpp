// SPDX-License-Identifier: GPL-3.0-only
#include "art.hpp"
#include "updates.hpp"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  using namespace updates;
  try {
    if (argc == 2 && W(argv[1]) == L"--online") {
      auto result = lookup();
      wprintf(L"GitHub response state %d (2 = no stable release)\n",
              int(result.state));
      return result.state == State::Empty || result.state == State::Current ||
                     result.state == State::Available
                 ? 0
                 : 1;
    }
    if (argc == 2 && W(argv[1]) == L"--install") {
      // Only test our local package, never execute a downloaded test asset.
      ifstream file("../out/Lilium-win64-preview.zip", ios::binary);
      vector<BYTE> data((istreambuf_iterator<char>(file)), {});
      if (data.empty())
        return 10;
      Release r{current, sha(data), data.size()};
      fs::path root =
          fs::current_path() / (L"update test " + to_wstring(GetTickCount64()));
      if (!fs::create_directory(root))
        return 11;
      data[0] ^= 1;
      try {
        stage(root, r, data);
        return 12;
      } catch (int error) {
        if (error != 3)
          return 13;
      }
      data[0] ^= 1;
      auto app = stage(root, r, data);
      // Catch new notices omitted from the updater even when the ZIP is valid.
      for (const auto &entry : fs::directory_iterator(app)) {
        auto name = entry.path().filename().wstring();
        if (find(begin(files), end(files), name) == end(files))
          return 18;
      }
      if (!run(app / L"Lilium.exe", L"--check-version " + r.tag, app))
        return 14;
      ofstream(root / L"Lilium.exe") << "old";
      ofstream(root / L"avcodec-62.dll") << "old";
      ofstream(root / L"FFmpeg-build.txt") << "old";
      ofstream(root / L"SIGNATURE.md") << "old";
      ofstream(root / L"personal.txt") << "keep";
      auto broken = stage(root, r, data);
      fs::remove(broken / L"Lilium.exe");
      if (install(broken, false) ||
          fs::file_size(root / L"avcodec-62.dll") != 3 ||
          fs::file_size(root / L"SIGNATURE.md") != 3 ||
          fs::exists(root / L"BETA.md") || fs::exists(root / L"avutil-60.dll"))
        return 15;
      if (!install(app, false) || fs::file_size(root / L"Lilium.exe") <= 3 ||
          fs::file_size(root / L"personal.txt") != 4 ||
          !fs::is_regular_file(root / L"SPACE.md") ||
          !fs::is_regular_file(root / L"BETA.md") ||
          fs::file_size(root / L"SIGNATURE.md") <= 3 ||
          fs::file_size(app.parent_path() / L"previous" / L"Lilium.exe") != 3)
        return 16;
      puts("Checksum rejection, staged version, rollback, portable upgrade and "
           "preserved user files passed");
      return 0;
    }
    if (!newer(L"v1.0.0") || newer(L"v0.99.99") || !newer(L"v1.0.1"))
      return 17;
    vector<BYTE> abc{'a', 'b', 'c'};
    auto digest = sha(abc);
    if (digest !=
        L"sha256:"
        L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
      return 2;
    W json =
        LR"({"draft":false,"prerelease":false,"tag_name":"v1.10.1","assets":[{"name":"Lilium-win64.zip","size":123,"state":"uploaded","digest":")" +
        digest + LR"("}]})";
    auto release = parse(json);
    if (release.bytes != 123 || release.digest != digest ||
        version(release.tag) <= version(L"v1.9.99"))
      return 3;
    for (auto [key, value] :
         vector<pair<W, W>>{{L"v1.10.1", L"v2.1.2-beta"},
                            {L"false", L"true"},
                            {L"prerelease\":false", L"prerelease\":true"},
                            {L"123,", L"999999999,"},
                            {L"sha256:", L"md5:"},
                            {L"Lilium-win64.zip", L"other.zip"}}) {
      auto bad = json;
      bad.replace(bad.find(key), key.size(), value);
      bool rejected = false;
      try {
        parse(bad);
      } catch (...) {
        rejected = true;
      }
      if (!rejected)
        return 4;
    }
    if (parse(LR"({"draft":false,"prerelease":false,"tag_name":"v0.1.0"})")
            .bytes)
      return 5;
    return 0;
  } catch (...) {
    return 9;
  }
}
