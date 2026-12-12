// nacho-recomp launcher: just enough JSON to read what nacho_setup.py reports.
//
// One event per line, objects, arrays, strings, numbers, true, false and null.
// A value that isn't there, or isn't of the asked type, reads as empty, so the
// screens can ask for anything without checking first.

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacho {

class Json {
 public:
  enum class Type { kNull, kBool, kNumber, kString, kArray, kObject };

  // Parses one value; false (and a null) when |text| isn't JSON.
  static bool Parse(std::string_view text, Json* out);

  Type type() const { return type_; }
  bool is_null() const { return type_ == Type::kNull; }

  // The member of an object (null when it has none).
  const Json& operator[](std::string_view key) const;
  // The item of an array (null past its end).
  const Json& operator[](size_t index) const;
  size_t size() const { return type_ == Type::kArray ? items_.size() : members_.size(); }
  const std::vector<Json>& items() const { return items_; }

  bool boolean(bool fallback = false) const { return type_ == Type::kBool ? bool_ : fallback; }
  double number(double fallback = 0.0) const { return type_ == Type::kNumber ? number_ : fallback; }
  const std::string& text() const { return string_; }  // empty unless a string

 private:
  friend class JsonParser;
  Type type_ = Type::kNull;
  bool bool_ = false;
  double number_ = 0.0;
  std::string string_;
  std::vector<Json> items_;
  std::vector<std::pair<std::string, Json>> members_;
};

}  // namespace nacho
