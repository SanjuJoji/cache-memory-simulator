// Json.h - a very small JSON reader/writer.
// The simulator only needs to read the request sent by the web page and to
// write one reply, so a full JSON library would be overkill. This one handles
// objects, arrays, strings, numbers, true/false/null and reports the position
// of any syntax error.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolValue = false;
    double numberValue = 0.0;
    std::string stringValue;
    std::vector<Value> arrayValue;
    std::vector<std::pair<std::string, Value>> objectValue;

    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }

    // Object member lookup. Returns nullptr when missing or not an object.
    const Value* find(const std::string& key) const;

    bool asNumber(double& out) const;
    bool asString(std::string& out) const;
};

// Parses `text`. On failure returns false and fills `error`.
bool parse(const std::string& text, Value& out, std::string& error);

// Escapes a string so it can be placed between double quotes in JSON.
std::string escape(const std::string& text);

// Formats a double with at most 4 decimals and no trailing zeros, so that
// "2" is written as "2" and not "2.0000".
std::string number(double value);

// Small writer that keeps the reply building code readable.
class Writer {
  public:
    void beginObject();
    void endObject();
    void beginArray();
    void endArray();
    void key(const std::string& name);
    void value(double v);
    void value(int v);
    void value(const std::string& v);
    void value(bool v);
    std::string str() const { return buffer_; }

  private:
    void separate();
    std::string buffer_;
    bool firstInScope_ = true;
    std::vector<bool> firstStack_; // true when the current scope is empty
    bool pendingKey_ = false;
};

} // namespace json
