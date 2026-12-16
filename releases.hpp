// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "catalog.hpp"
namespace releases {
inline bool valid(W id) {
  if (id.size() != 36)
    return false;
  for (int i = 0; i < 36; i++) {
    bool dash = i == 8 || i == 13 || i == 18 || i == 23;
    if (dash ? id[i] != '-' : !iswxdigit(id[i]))
      return false;
  }
  return true;
}
inline W query(W album, W artist) {
  auto quote = [](W s) {
    W out;
    for (auto ch : s) {
      if (wcschr(L"\\\"+-!(){}[]^~*?:/|&", ch))
        out += L'\\';
      out += ch;
    }
    return out;
  };
  W raw = L"release:\"" + quote(album) + L"\" AND artist:\"" + quote(artist) +
          L"\"";
  W out = L"/ws/2/release/?fmt=json&limit=25&query=";
  constexpr wchar_t hex[] = L"0123456789ABCDEF";
  for (unsigned char c : utf(raw)) {
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
        (c >= 'A' && c <= 'Z'))
      out += wchar_t(c);
    else {
      out += L'%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}
inline W match(W json, W album, W artist, W date) {
  Database db;
  db.open(L":memory:");
  set<W> results;
  db.sql(
      R"(SELECT json_extract(value,'$.id'),json_extract(value,'$.title'),json_extract(value,'$."artist-credit"[0].name'),json_extract(value,'$.date'),json_extract(value,'$.status') FROM json_each(?, '$.releases') WHERE json_array_length(value,'$."artist-credit"')=1 AND CAST(json_extract(value,'$.score') AS INTEGER)>=95 AND json_extract(?,'$.count')<=25)",
      {json, json}, [&](auto r) {
        if (valid(r[0]) && _wcsicmp(album.c_str(), r[1].c_str()) == 0 &&
            _wcsicmp(artist.c_str(), r[2].c_str()) == 0 &&
            r[4] == L"Official" &&
            (date.size() < 4 || date.substr(0, 4) == r[3].substr(0, 4)))
          results.insert(r[0]);
      });
  return results.size() == 1 ? *results.begin() : L"";
}
} // namespace releases
