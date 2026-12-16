// SPDX-License-Identifier: GPL-3.0-only
#include "releases.hpp"
int wmain() {
  try {
    W id = L"00000000-0000-0000-0000-000000000001";
    auto release = [](W id) {
      return L"{\"id\":\"" + id +
             L"\",\"artist-credit\":[{\"name\":\"Écho\"}],\"title\":\"Moon\","
             L"\"date\":\"1996-02-02\",\"status\":\"Official\",\"score\":100}";
    };
    W json = L"{\"count\":1,\"releases\":[" + release(id) + L"]}";
    if (releases::match(json, L"moon", L"Écho", L"1996") != id)
      return 1;
    if (!releases::match(json, L"Moon", L"Other", L"").empty())
      return 2;
    if (!releases::match(json, L"Moon", L"Écho", L"1997").empty())
      return 3;
    W more = L"{\"count\":2,\"releases\":[" + release(id) + L"," +
             release(L"00000000-0000-0000-0000-000000000002") + L"]}";
    if (!releases::match(more, L"Moon", L"Écho", L"").empty())
      return 4;
    if (releases::query(L"Blue & Green", L"Écho").find(L"%C3%89") == W::npos)
      return 5;
    return 0;
  } catch (...) {
    return 6;
  }
}
