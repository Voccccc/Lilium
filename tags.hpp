// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "catalog.hpp"
#include <taglib/fileref.h>
#include <taglib/tag.h>
namespace metadata {
struct Changes {
  W title, artist, album;
  bool write = false, batch = false;
};
inline bool audioPacket(Media &file) {
  for (;;) {
    av_packet_unref(file.p);
    auto rc = av_read_frame(file.f, file.p);
    if (rc == AVERROR_EOF)
      return false;
    check(rc);
    if (file.p->stream_index == file.id)
      return true;
  }
}
inline void validateAudio(W before, W after) {
  Media a, b;
  a.open(before);
  b.open(after);
  if (a.rate != b.rate || a.ch != b.ch || a.bits != b.bits ||
      a.c->codec_id != b.c->codec_id)
    throw 1;
  int packets = 0;
  while (audioPacket(a)) {
    if (!audioPacket(b) || a.p->size != b.p->size ||
        memcmp(a.p->data, b.p->data, a.p->size))
      throw 1;
    packets++;
  }
  if (!packets || audioPacket(b))
    throw 1;
}
inline void saveFile(const W &path, const Changes &change) {
  auto original = fs::path(path);
  if (!fs::is_regular_file(original) || fs::is_symlink(original) ||
      fs::hard_link_count(original) != 1)
    throw 1;
  auto timestamp = fs::last_write_time(original);
  GUID id{};
  check(CoCreateGuid(&id));
  wchar_t uid[40];
  StringFromGUID2(id, uid, 40);
  auto temp = original.parent_path() /
              (W(L".lilium-") + uid + original.extension().wstring());
  W backup = path + L".lilium-" + uid + L".bak";
  if (!CopyFileW(path.c_str(), temp.c_str(), TRUE))
    throw 1;
  try {
    {
      TagLib::FileRef ref(temp.c_str(), false);
      if (ref.isNull() || !ref.tag())
        throw 1;
      auto *t = ref.tag();
      if (!change.title.empty())
        t->setTitle(TagLib::String(change.title));
      if (!change.artist.empty())
        t->setArtist(TagLib::String(change.artist));
      if (!change.album.empty())
        t->setAlbum(TagLib::String(change.album));
      if (!ref.save())
        throw 1;
    }
    {
      TagLib::FileRef ref(temp.c_str(), false);
      if (ref.isNull() || !ref.tag())
        throw 1;
      auto *t = ref.tag();
      if ((!change.title.empty() && t->title().toWString() != change.title) ||
          (!change.artist.empty() &&
           t->artist().toWString() != change.artist) ||
          (!change.album.empty() && t->album().toWString() != change.album))
        throw 1;
    }
    validateAudio(path, temp);
    if (fs::last_write_time(original) != timestamp || fs::exists(backup))
      throw 1;
    if (!ReplaceFileW(path.c_str(), temp.c_str(), backup.c_str(), 0, nullptr,
                      nullptr))
      throw 1;
  } catch (...) {
    if (fs::exists(original))
      DeleteFileW(temp.c_str());
    throw;
  }
}
} // namespace metadata
