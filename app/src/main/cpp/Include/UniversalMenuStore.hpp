#pragma once

#include <string>
#include <vector>

namespace UM {
namespace Store {

// Tiny persistent key -> list-of-strings store written to the host app's
// private files directory: /data/user/<u>/<pkg>/files/UniversalMenu/store.cfg
// Each entry is stored as repeated "key=value" lines (no newlines allowed in
// keys/values). Order inside a key's list is preserved.
void Init();
void Tick(float now);

void Set(const std::string& key, const std::vector<std::string>& values);
void SetOne(const std::string& key, const std::string& value);
void Remove(const std::string& key);
std::vector<std::string> Get(const std::string& key);
std::string GetOne(const std::string& key, const std::string& def = "");

void MarkDirty();
void Flush(bool force = false);

} // namespace Store
} // namespace UM
