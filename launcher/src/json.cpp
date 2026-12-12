// nacho-recomp launcher: just enough JSON (see json.h).

#include "json.h"

#include <cstdlib>

namespace nacho {

namespace {
const Json kNull;
}

class JsonParser {
 public:
  explicit JsonParser(std::string_view text) : text_(text) {}

  bool ParseDocument(Json* out) {
    if (!ParseValue(out, 0)) {
      return false;
    }
    SkipSpace();
    return pos_ == text_.size();
  }

 private:
  static constexpr int kMaxDepth = 64;

  void SkipSpace() {
    while (pos_ < text_.size() &&
           (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\r' || text_[pos_] == '\n')) {
      ++pos_;
    }
  }

  bool Take(char c) {
    SkipSpace();
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool TakeWord(std::string_view word) {
    if (text_.substr(pos_, word.size()) == word) {
      pos_ += word.size();
      return true;
    }
    return false;
  }

  bool ParseValue(Json* out, int depth) {
    if (depth > kMaxDepth) {
      return false;
    }
    SkipSpace();
    if (pos_ >= text_.size()) {
      return false;
    }
    const char c = text_[pos_];
    if (c == '{') {
      return ParseObject(out, depth);
    }
    if (c == '[') {
      return ParseArray(out, depth);
    }
    if (c == '"') {
      out->type_ = Json::Type::kString;
      return ParseString(&out->string_);
    }
    if (TakeWord("true")) {
      out->type_ = Json::Type::kBool;
      out->bool_ = true;
      return true;
    }
    if (TakeWord("false")) {
      out->type_ = Json::Type::kBool;
      out->bool_ = false;
      return true;
    }
    if (TakeWord("null")) {
      out->type_ = Json::Type::kNull;
      return true;
    }
    return ParseNumber(out);
  }

  bool ParseObject(Json* out, int depth) {
    out->type_ = Json::Type::kObject;
    ++pos_;  // {
    if (Take('}')) {
      return true;
    }
    do {
      SkipSpace();
      std::string key;
      if (pos_ >= text_.size() || text_[pos_] != '"' || !ParseString(&key) || !Take(':')) {
        return false;
      }
      Json value;
      if (!ParseValue(&value, depth + 1)) {
        return false;
      }
      out->members_.emplace_back(std::move(key), std::move(value));
    } while (Take(','));
    return Take('}');
  }

  bool ParseArray(Json* out, int depth) {
    out->type_ = Json::Type::kArray;
    ++pos_;  // [
    if (Take(']')) {
      return true;
    }
    do {
      Json value;
      if (!ParseValue(&value, depth + 1)) {
        return false;
      }
      out->items_.push_back(std::move(value));
    } while (Take(','));
    return Take(']');
  }

  bool ParseNumber(Json* out) {
    const size_t start = pos_;
    while (pos_ < text_.size() && (std::string_view("+-.eE0123456789").find(text_[pos_]) !=
                                   std::string_view::npos)) {
      ++pos_;
    }
    if (pos_ == start) {
      return false;
    }
    const std::string number(text_.substr(start, pos_ - start));
    char* end = nullptr;
    out->type_ = Json::Type::kNumber;
    out->number_ = std::strtod(number.c_str(), &end);
    return end == number.c_str() + number.size();
  }

  static void AppendUtf8(std::string* out, unsigned code) {
    if (code < 0x80) {
      out->push_back(char(code));
    } else if (code < 0x800) {
      out->push_back(char(0xC0 | (code >> 6)));
      out->push_back(char(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
      out->push_back(char(0xE0 | (code >> 12)));
      out->push_back(char(0x80 | ((code >> 6) & 0x3F)));
      out->push_back(char(0x80 | (code & 0x3F)));
    } else {
      out->push_back(char(0xF0 | (code >> 18)));
      out->push_back(char(0x80 | ((code >> 12) & 0x3F)));
      out->push_back(char(0x80 | ((code >> 6) & 0x3F)));
      out->push_back(char(0x80 | (code & 0x3F)));
    }
  }

  bool ParseHex4(unsigned* code) {
    if (pos_ + 4 > text_.size()) {
      return false;
    }
    *code = 0;
    for (int i = 0; i < 4; ++i) {
      const char c = text_[pos_++];
      *code <<= 4;
      if (c >= '0' && c <= '9') {
        *code |= unsigned(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        *code |= unsigned(c - 'a' + 10);
      } else if (c >= 'A' && c <= 'F') {
        *code |= unsigned(c - 'A' + 10);
      } else {
        return false;
      }
    }
    return true;
  }

  bool ParseString(std::string* out) {
    ++pos_;  // "
    while (pos_ < text_.size()) {
      const char c = text_[pos_++];
      if (c == '"') {
        return true;
      }
      if (c != '\\') {
        out->push_back(c);
        continue;
      }
      if (pos_ >= text_.size()) {
        return false;
      }
      const char e = text_[pos_++];
      switch (e) {
        case '"': out->push_back('"'); break;
        case '\\': out->push_back('\\'); break;
        case '/': out->push_back('/'); break;
        case 'b': out->push_back('\b'); break;
        case 'f': out->push_back('\f'); break;
        case 'n': out->push_back('\n'); break;
        case 'r': out->push_back('\r'); break;
        case 't': out->push_back('\t'); break;
        case 'u': {
          unsigned code = 0;
          if (!ParseHex4(&code)) {
            return false;
          }
          // A pair of surrogates is one character past U+FFFF.
          if (code >= 0xD800 && code < 0xDC00 && TakeWord("\\u")) {
            unsigned low = 0;
            if (!ParseHex4(&low)) {
              return false;
            }
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
          }
          AppendUtf8(out, code);
          break;
        }
        default:
          return false;
      }
    }
    return false;
  }

  std::string_view text_;
  size_t pos_ = 0;
};

bool Json::Parse(std::string_view text, Json* out) {
  *out = Json();
  JsonParser parser(text);
  if (!parser.ParseDocument(out)) {
    *out = Json();
    return false;
  }
  return true;
}

const Json& Json::operator[](std::string_view key) const {
  if (type_ == Type::kObject) {
    for (const auto& [name, value] : members_) {
      if (name == key) {
        return value;
      }
    }
  }
  return kNull;
}

const Json& Json::operator[](size_t index) const {
  return type_ == Type::kArray && index < items_.size() ? items_[index] : kNull;
}

}  // namespace nacho
