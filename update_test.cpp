// SPDX-License-Identifier: GPL-3.0-only
#include "art.hpp"
#include "updates.hpp"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  using namespace updates;
  try {
    // Stand in for the GUI to exercise the restart handoff without opening
    // the user's Windows profile. Only entered in a staged test copy.
    if (fs::path(argv[0]).filename() == L"Lilium.exe") {
      if (argc == 3 && W(argv[1]) == L"--apply-update")
        return apply(argv[2]);
      if (argc == 2 && W(argv[1]) == L"--verify-controls")
        return 0;
      if (argc == 1)
        return ofstream("restarted.txt") << "ok" ? 0 : 1;
      return 26;
    }
    if (argc == 2 && W(argv[1]) == L"--handoff") {
      auto staged = fs::current_path();
      return run(staged / L"Lilium.exe",
                 L"--apply-update " + to_wstring(GetCurrentProcessId()),
                 staged, false) ? 0 : 27;
    }
    if (argc == 2 && W(argv[1]) == L"--online") {
      auto result = lookup();
      wprintf(L"GitHub response state %d for %ls\n",
              int(result.state), result.release.tag.c_str());
      return result.state == State::Empty || result.state == State::Current ||
                     result.state == State::Available
                 ? 0
                 : 1;
    }
    // Exercise the real network path only with an independently pinned ZIP.
    if (argc == 5 && W(argv[1]) == L"--published") {
      auto result = lookup(argv[2]);
      if (result.state != State::Available || result.release.tag != argv[3] ||
          result.release.digest != W(L"sha256:") + argv[4])
        return 21;
      auto root = fs::current_path() / (L"live update " + to_wstring(GetTickCount64()));
      if (!fs::create_directory(root))
        return 22;
      auto ready = download(result.release, root);
      W check = L"--check-version " + result.release.tag;
      if (ready.state != State::Ready ||
          !run(ready.app / L"Lilium.exe", check, ready.app))
        return 23;
      ofstream(root / L"Lilium.exe") << "old";
      ofstream(root / L"FFmpeg-build.txt") << "old";
      ofstream(root / L"personal.txt") << "keep";
      if (!install(ready.app, false) || fs::file_size(root / L"personal.txt") != 4 ||
          !run(root / L"Lilium.exe", check, root))
        return 24;
      wprintf(L"Live GitHub upgrade from simulated %ls to %ls passed\n", argv[2], argv[3]);
      return 0;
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
      auto staged = stage(root, r, data);
      auto tester = folder() / L"update_test.exe";
      fs::copy_file(tester, staged / L"Lilium.exe", fs::copy_options::overwrite_existing);
      if (!run(tester, L"--handoff", staged))
        return 28;
      for (int i = 0; i < 200 && !fs::exists(root / L"restarted.txt"); ++i)
        Sleep(50);
      if (!fs::exists(root / L"restarted.txt") ||
          !fs::exists(staged.parent_path() / L"previous" / L"Lilium.exe"))
        return 29;
      puts("Checksum rejection, staged version, rollback, restart handoff and "
           "preserved user files passed");
      return 0;
    }
    auto parse = [](const W &item) {
      Feed feed(L"v1.0.0-beta.2");
      feed.page(L"[" + item + L"]");
      return packageFor(feed);
    };
    Feed alpha(L"v0.2.0-alpha.6"), beta(L"v1.0.0-beta.2"), stable(L"v1.0.0");
    for (auto f : {&alpha, &beta, &stable}) {
      f->page(LR"([{"draft":false,"prerelease":true,"tag_name":"v2.0.0-alpha.1"},
                   {"draft":true,"prerelease":false,"tag_name":"v4.0.0"},
                   {"draft":false,"prerelease":true,"tag_name":"v1.0.0-beta.3"},
                   {"draft":false,"prerelease":false,"tag_name":"v3.0.0-beta.2"},
                   {"draft":false,"prerelease":true,"tag_name":"v3.0.0"}])");
      f->page(LR"([{"draft":false,"prerelease":true,"tag_name":"v1.0.0-beta.10"},
                   {"draft":false,"prerelease":false,"tag_name":"v0.1.0"}])");
    }
    if (alpha.tag != L"v2.0.0-alpha.1" || beta.tag != L"v1.0.0-beta.10" ||
        packageFor(stable).bytes || stable.tag != L"v0.1.0")
      return 19;
    beta.page(LR"([{"draft":false,"prerelease":false,"tag_name":"v1.0.0"}])");
    if (beta.tag != L"v1.0.0" || beta.best <= beta.installed ||
        parse(LR"({"draft":false,"prerelease":true,"tag_name":"v1.0.0-beta.2"})").bytes)
      return 20;
    for (auto bad : {L"v1.0.0-beta.0", L"v1.0.0-beta.01", L"v1.0.0-alpha.",
                     L"v1.0.0-beta.2/", L"v1.0.0-rc.2", L"v1.0.0-beta.1234567"}) {
      try {
        version(bad);
        return 25;
      } catch (int) {}
    }
    if (version(L"v1.0.0-beta.2") <= version(L"v1.0.0-alpha.99"))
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
