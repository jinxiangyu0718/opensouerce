// csvjson - Convert between CSV and JSON.
//
// Author: LIN HAIYU <kimjinxiangyu@gmail.com>
// Part of: https://github.com/jinxiangyu0718/opensouerce
//
// CSV -> JSON: produces an array of objects keyed by the header row.
// JSON -> CSV: expects an array of flat objects; the union of keys becomes the
//              header row (order = first appearance).
//
// Usage:
//   csvjson [options] [file]
//
// Options:
//   -t, --to <fmt>   Output format: json or csv. Default: auto (opposite of
//                    the detected input; see --from).
//   -f, --from <fmt> Input format: csv or json. Default: guessed from the file
//                    extension, else from the first non-space character.
//   -o, --output <f> Write to file instead of stdout.
//   -p, --pretty     Pretty-print JSON output (2-space indent).
//   -h, --help       Show this help.
//
// Notes:
//   * A self-contained minimal JSON parser is included (objects, arrays,
//     strings, numbers, booleans, null). Values are emitted to CSV as text.
//   * CSV follows RFC-4180 quoting: fields may be wrapped in double quotes,
//     with "" as an escaped quote.
//
// Build: g++ -std=c++17 -O2 -o csvjson csvjson.cpp

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// ----------------------------- CSV parsing ---------------------------------

// Parse an entire CSV document into rows of string fields (RFC-4180-ish).
std::vector<std::vector<std::string>> parse_csv(const std::string& text) {
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string field;
    bool in_quotes = false;
    bool field_started = false;

    auto push_field = [&]() { row.push_back(field); field.clear(); field_started = false; };
    auto push_row = [&]() { push_field(); rows.push_back(row); row.clear(); };

    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') { field.push_back('"'); ++i; }
                else in_quotes = false;
            } else {
                field.push_back(c);
            }
        } else {
            if (c == '"' && !field_started) { in_quotes = true; field_started = true; }
            else if (c == ',') push_field();
            else if (c == '\r') { /* swallow, handled with \n */ }
            else if (c == '\n') push_row();
            else { field.push_back(c); field_started = true; }
        }
    }
    // Flush trailing field/row if the file did not end with a newline.
    if (!field.empty() || !row.empty() || field_started) push_row();
    return rows;
}

bool csv_needs_quoting(const std::string& s) {
    for (char c : s)
        if (c == ',' || c == '"' || c == '\n' || c == '\r') return true;
    return false;
}

std::string csv_escape(const std::string& s) {
    if (!csv_needs_quoting(s)) return s;
    std::string out = "\"";
    for (char c : s) { if (c == '"') out += "\"\""; else out.push_back(c); }
    out.push_back('"');
    return out;
}

// ----------------------------- JSON model ----------------------------------

struct JsonValue;
using JsonPtr = std::shared_ptr<JsonValue>;

struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    std::string str;                                  // Number stored as its literal text, and String
    std::vector<JsonPtr> arr;
    std::vector<std::pair<std::string, JsonPtr>> obj; // preserves key order
};

// A tiny recursive-descent JSON parser.
class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}

    JsonPtr parse() {
        skip_ws();
        JsonPtr v = parse_value();
        skip_ws();
        if (pos_ != s_.size()) fail("trailing characters after JSON value");
        return v;
    }

private:
    const std::string& s_;
    size_t pos_ = 0;

    [[noreturn]] void fail(const std::string& msg) {
        throw std::runtime_error("JSON parse error at offset " + std::to_string(pos_) + ": " + msg);
    }
    char peek() { return pos_ < s_.size() ? s_[pos_] : '\0'; }
    char get() { return pos_ < s_.size() ? s_[pos_++] : '\0'; }
    void skip_ws() { while (pos_ < s_.size() && std::isspace((unsigned char)s_[pos_])) ++pos_; }

    JsonPtr parse_value() {
        skip_ws();
        char c = peek();
        switch (c) {
            case '{': return parse_object();
            case '[': return parse_array();
            case '"': { auto v = std::make_shared<JsonValue>(); v->type = JsonValue::String; v->str = parse_string(); return v; }
            case 't': case 'f': return parse_bool();
            case 'n': return parse_null();
            default:
                if (c == '-' || std::isdigit((unsigned char)c)) return parse_number();
                fail("unexpected character");
        }
    }

    JsonPtr parse_object() {
        auto v = std::make_shared<JsonValue>(); v->type = JsonValue::Object;
        get();  // {
        skip_ws();
        if (peek() == '}') { get(); return v; }
        while (true) {
            skip_ws();
            if (peek() != '"') fail("expected string key");
            std::string key = parse_string();
            skip_ws();
            if (get() != ':') fail("expected ':'");
            JsonPtr val = parse_value();
            v->obj.emplace_back(key, val);
            skip_ws();
            char c = get();
            if (c == ',') continue;
            if (c == '}') break;
            fail("expected ',' or '}'");
        }
        return v;
    }

    JsonPtr parse_array() {
        auto v = std::make_shared<JsonValue>(); v->type = JsonValue::Array;
        get();  // [
        skip_ws();
        if (peek() == ']') { get(); return v; }
        while (true) {
            v->arr.push_back(parse_value());
            skip_ws();
            char c = get();
            if (c == ',') continue;
            if (c == ']') break;
            fail("expected ',' or ']'");
        }
        return v;
    }

    std::string parse_string() {
        get();  // opening quote
        std::string out;
        while (true) {
            if (pos_ >= s_.size()) fail("unterminated string");
            char c = get();
            if (c == '"') break;
            if (c == '\\') {
                char e = get();
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned code = parse_hex4();
                        append_utf8(out, code);
                        break;
                    }
                    default: fail("invalid escape");
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    unsigned parse_hex4() {
        unsigned code = 0;
        for (int i = 0; i < 4; ++i) {
            char c = get();
            code <<= 4;
            if (c >= '0' && c <= '9') code |= (c - '0');
            else if (c >= 'a' && c <= 'f') code |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') code |= (c - 'A' + 10);
            else fail("invalid \\u escape");
        }
        return code;
    }

    static void append_utf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    JsonPtr parse_number() {
        size_t start = pos_;
        if (peek() == '-') get();
        while (std::isdigit((unsigned char)peek())) get();
        if (peek() == '.') { get(); while (std::isdigit((unsigned char)peek())) get(); }
        if (peek() == 'e' || peek() == 'E') {
            get();
            if (peek() == '+' || peek() == '-') get();
            while (std::isdigit((unsigned char)peek())) get();
        }
        auto v = std::make_shared<JsonValue>(); v->type = JsonValue::Number;
        v->str = s_.substr(start, pos_ - start);
        return v;
    }

    JsonPtr parse_bool() {
        auto v = std::make_shared<JsonValue>(); v->type = JsonValue::Bool;
        if (s_.compare(pos_, 4, "true") == 0) { pos_ += 4; v->b = true; }
        else if (s_.compare(pos_, 5, "false") == 0) { pos_ += 5; v->b = false; }
        else fail("invalid literal");
        return v;
    }

    JsonPtr parse_null() {
        if (s_.compare(pos_, 4, "null") == 0) { pos_ += 4; return std::make_shared<JsonValue>(); }
        fail("invalid literal");
    }
};

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

// Render a JSON value as text used for a CSV cell (strings/numbers/bools raw).
std::string json_scalar_to_text(const JsonPtr& v) {
    if (!v) return "";
    switch (v->type) {
        case JsonValue::Null: return "";
        case JsonValue::Bool: return v->b ? "true" : "false";
        case JsonValue::Number: return v->str;
        case JsonValue::String: return v->str;
        default: {
            // Nested array/object: emit compact JSON so no data is lost.
            std::ostringstream os;
            std::function<void(const JsonPtr&)> emit = [&](const JsonPtr& n) {
                if (!n) { os << "null"; return; }
                switch (n->type) {
                    case JsonValue::Null: os << "null"; break;
                    case JsonValue::Bool: os << (n->b ? "true" : "false"); break;
                    case JsonValue::Number: os << n->str; break;
                    case JsonValue::String: os << '"' << json_escape(n->str) << '"'; break;
                    case JsonValue::Array: {
                        os << '[';
                        for (size_t i = 0; i < n->arr.size(); ++i) { if (i) os << ','; emit(n->arr[i]); }
                        os << ']';
                        break;
                    }
                    case JsonValue::Object: {
                        os << '{';
                        for (size_t i = 0; i < n->obj.size(); ++i) {
                            if (i) os << ',';
                            os << '"' << json_escape(n->obj[i].first) << "\":";
                            emit(n->obj[i].second);
                        }
                        os << '}';
                        break;
                    }
                }
            };
            emit(v);
            return os.str();
        }
    }
}

// --------------------------- Conversions -----------------------------------

std::string csv_to_json(const std::string& text, bool pretty) {
    auto rows = parse_csv(text);
    // Drop a single trailing empty row that a final newline can produce.
    if (!rows.empty() && rows.back().size() == 1 && rows.back()[0].empty()) rows.pop_back();
    if (rows.empty()) return pretty ? "[]\n" : "[]";

    const auto& header = rows[0];
    std::ostringstream os;
    const std::string nl = pretty ? "\n" : "";
    const std::string in1 = pretty ? "  " : "";
    const std::string in2 = pretty ? "    " : "";
    const std::string colon = pretty ? ": " : ":";

    os << "[" << nl;
    for (size_t r = 1; r < rows.size(); ++r) {
        const auto& row = rows[r];
        os << in1 << "{" << nl;
        for (size_t c = 0; c < header.size(); ++c) {
            std::string val = c < row.size() ? row[c] : "";
            os << in2 << "\"" << json_escape(header[c]) << "\"" << colon
               << "\"" << json_escape(val) << "\"";
            if (c + 1 < header.size()) os << ",";
            os << nl;
        }
        os << in1 << "}";
        if (r + 1 < rows.size()) os << ",";
        os << nl;
    }
    os << "]";
    if (pretty) os << "\n";
    return os.str();
}

std::string json_to_csv(const std::string& text) {
    JsonParser parser(text);
    JsonPtr root = parser.parse();
    if (root->type != JsonValue::Array)
        throw std::runtime_error("JSON->CSV expects a top-level array of objects");

    // Build the header from the union of keys, in first-appearance order.
    std::vector<std::string> header;
    std::map<std::string, size_t> seen;
    for (const auto& item : root->arr) {
        if (item->type != JsonValue::Object)
            throw std::runtime_error("JSON->CSV expects each array element to be an object");
        for (const auto& kv : item->obj)
            if (seen.emplace(kv.first, header.size()).second) header.push_back(kv.first);
    }

    std::ostringstream os;
    for (size_t i = 0; i < header.size(); ++i) { if (i) os << ','; os << csv_escape(header[i]); }
    os << "\r\n";
    for (const auto& item : root->arr) {
        std::map<std::string, std::string> cells;
        for (const auto& kv : item->obj) cells[kv.first] = json_scalar_to_text(kv.second);
        for (size_t i = 0; i < header.size(); ++i) {
            if (i) os << ',';
            auto it = cells.find(header[i]);
            os << csv_escape(it == cells.end() ? "" : it->second);
        }
        os << "\r\n";
    }
    return os.str();
}

// ------------------------------- CLI ---------------------------------------

struct Options {
    std::string from;    // "csv" | "json" | ""
    std::string to;      // "csv" | "json" | ""
    std::string input_path;
    std::string output_path;
    bool pretty = false;
};

void print_help() {
    std::cout <<
        "csvjson - convert between CSV and JSON\n\n"
        "Usage: csvjson [options] [file]\n\n"
        "  -f, --from <fmt>   Input format: csv | json (default: auto)\n"
        "  -t, --to <fmt>     Output format: csv | json (default: opposite)\n"
        "  -o, --output <f>   Write to file instead of stdout\n"
        "  -p, --pretty       Pretty-print JSON output\n"
        "  -h, --help         Show this help\n\n"
        "With no file, reads standard input.\n";
}

std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-f" || a == "--from") { if (++i >= argc) { std::cerr << "csvjson: missing arg for " << a << "\n"; return 2; } opt.from = lower(argv[i]); }
        else if (a == "-t" || a == "--to") { if (++i >= argc) { std::cerr << "csvjson: missing arg for " << a << "\n"; return 2; } opt.to = lower(argv[i]); }
        else if (a == "-o" || a == "--output") { if (++i >= argc) { std::cerr << "csvjson: missing arg for " << a << "\n"; return 2; } opt.output_path = argv[i]; }
        else if (a == "-p" || a == "--pretty") opt.pretty = true;
        else if (a == "-h" || a == "--help") { print_help(); return 0; }
        else if (!a.empty() && a[0] == '-' && a != "-") { std::cerr << "csvjson: unknown option: " << a << "\n"; return 2; }
        else { if (!opt.input_path.empty()) { std::cerr << "csvjson: multiple input files\n"; return 2; } opt.input_path = a; }
    }

    // Read input.
    std::string data;
    {
        std::ostringstream ss;
        if (opt.input_path.empty()) {
            ss << std::cin.rdbuf();
        } else {
            std::ifstream in(opt.input_path, std::ios::binary);
            if (!in) { std::cerr << "csvjson: cannot open '" << opt.input_path << "'\n"; return 1; }
            ss << in.rdbuf();
        }
        data = ss.str();
        if (data.size() >= 3 && (unsigned char)data[0] == 0xEF &&
            (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
            data.erase(0, 3);  // strip UTF-8 BOM
    }

    // Decide input format.
    if (opt.from.empty()) {
        std::string ext;
        auto dot = opt.input_path.find_last_of('.');
        if (dot != std::string::npos) ext = lower(opt.input_path.substr(dot + 1));
        if (ext == "csv") opt.from = "csv";
        else if (ext == "json") opt.from = "json";
        else {
            size_t i = 0;
            while (i < data.size() && std::isspace((unsigned char)data[i])) ++i;
            opt.from = (i < data.size() && (data[i] == '[' || data[i] == '{')) ? "json" : "csv";
        }
    }
    if (opt.to.empty()) opt.to = (opt.from == "csv") ? "json" : "csv";

    if (opt.from != "csv" && opt.from != "json") { std::cerr << "csvjson: bad --from '" << opt.from << "'\n"; return 2; }
    if (opt.to != "csv" && opt.to != "json") { std::cerr << "csvjson: bad --to '" << opt.to << "'\n"; return 2; }

    std::string result;
    try {
        if (opt.from == "csv" && opt.to == "json") result = csv_to_json(data, opt.pretty);
        else if (opt.from == "json" && opt.to == "csv") result = json_to_csv(data);
        else if (opt.from == "json" && opt.to == "json") {
            // Reformat: parse then re-emit via CSV round-trip is lossy, so just
            // pass through when identical formats are requested.
            result = data;
        } else {
            result = data;  // csv -> csv: pass-through
        }
    } catch (const std::exception& e) {
        std::cerr << "csvjson: " << e.what() << "\n";
        return 1;
    }

    if (opt.output_path.empty()) {
        std::cout << result;
        if (!result.empty() && result.back() != '\n') std::cout << "\n";
    } else {
        std::ofstream out(opt.output_path, std::ios::binary);
        if (!out) { std::cerr << "csvjson: cannot write '" << opt.output_path << "'\n"; return 1; }
        out << result;
    }
    return 0;
}
