// regrep - A small regex-based grep clone built on std::regex (ECMAScript).
//
// Author: LIN HAIYU <kimjinxiangyu@gmail.com>
// Part of: https://github.com/jinxiangyu0718/opensouerce
//
// Usage:
//   regrep [options] PATTERN [file ...]
//
// Options:
//   -i, --ignore-case   Case-insensitive matching.
//   -v, --invert        Select lines that do NOT match.
//   -n, --line-number   Prefix matching lines with their line number.
//   -c, --count         Print only a count of matching lines per file.
//   -l, --files         Print only names of files that contain a match.
//   -H, --with-filename Always print the filename (default when >1 file).
//   -h, --no-filename   Never print the filename.
//   -r, --recursive     Recurse into directories given as arguments.
//       --color         Highlight matches (ANSI) when writing to a terminal.
//       --help          Show this help.
//
// With no files (and not recursive), reads standard input.
//
// Build: g++ -std=c++17 -O2 -o regrep regrep.cpp

#include <cstdlib>
#include <iostream>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

#include <filesystem>

namespace fs = std::filesystem;

namespace {

struct Options {
    bool ignore_case = false;
    bool invert = false;
    bool line_number = false;
    bool count_only = false;
    bool files_only = false;
    bool recursive = false;
    bool color = false;
    int with_filename = -1;  // -1 auto, 0 never, 1 always
    std::string pattern;
    std::vector<std::string> paths;
};

void print_help() {
    std::cout <<
        "regrep - regex-based grep clone\n\n"
        "Usage: regrep [options] PATTERN [file ...]\n\n"
        "  -i, --ignore-case    Case-insensitive matching\n"
        "  -v, --invert         Select non-matching lines\n"
        "  -n, --line-number    Prefix matches with line numbers\n"
        "  -c, --count          Print only the count of matching lines\n"
        "  -l, --files          Print only names of files with matches\n"
        "  -H, --with-filename  Always print the filename\n"
        "  -h, --no-filename    Never print the filename\n"
        "  -r, --recursive      Recurse into directory arguments\n"
        "      --color          Highlight matches with ANSI colors\n"
        "      --help           Show this help\n\n"
        "With no files and no -r, reads standard input.\n";
}

// Apply a single short flag character. Returns false on an unknown flag.
bool apply_short(char c, Options& opt) {
    switch (c) {
        case 'i': opt.ignore_case = true; return true;
        case 'v': opt.invert = true; return true;
        case 'n': opt.line_number = true; return true;
        case 'c': opt.count_only = true; return true;
        case 'l': opt.files_only = true; return true;
        case 'H': opt.with_filename = 1; return true;
        case 'h': opt.with_filename = 0; return true;
        case 'r': opt.recursive = true; return true;
        default: return false;
    }
}

bool parse_args(int argc, char** argv, Options& opt, std::string& err) {
    bool have_pattern = false;
    bool options_done = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (!options_done && a.size() > 1 && a[0] == '-') {
            if (a == "--") { options_done = true; }
            else if (a == "--ignore-case") opt.ignore_case = true;
            else if (a == "--invert") opt.invert = true;
            else if (a == "--line-number") opt.line_number = true;
            else if (a == "--count") opt.count_only = true;
            else if (a == "--files") opt.files_only = true;
            else if (a == "--with-filename") opt.with_filename = 1;
            else if (a == "--no-filename") opt.with_filename = 0;
            else if (a == "--recursive") opt.recursive = true;
            else if (a == "--color") opt.color = true;
            else if (a == "--help") { print_help(); std::exit(0); }
            else if (a[1] != '-') {
                // Bundled short flags, e.g. "-in" == "-i -n".
                for (size_t k = 1; k < a.size(); ++k) {
                    if (!apply_short(a[k], opt)) { err = std::string("unknown option: -") + a[k]; return false; }
                }
            }
            else { err = "unknown option: " + a; return false; }
        } else if (!have_pattern) {
            opt.pattern = a;
            have_pattern = true;
        } else {
            opt.paths.push_back(a);
        }
    }
    if (!have_pattern) { err = "no PATTERN given"; return false; }
    return true;
}

// Highlight every match on a line with ANSI red.
std::string highlight(const std::string& line, const std::regex& re) {
    std::string out;
    auto begin = std::sregex_iterator(line.begin(), line.end(), re);
    auto end = std::sregex_iterator();
    size_t last = 0;
    for (auto it = begin; it != end; ++it) {
        auto m = *it;
        size_t pos = static_cast<size_t>(m.position());
        size_t len = static_cast<size_t>(m.length());
        out.append(line, last, pos - last);
        if (len > 0) {
            out += "\033[1;31m";
            out.append(line, pos, len);
            out += "\033[0m";
        }
        last = pos + len;
        if (len == 0) { if (last < line.size()) out.push_back(line[last]); ++last; }  // avoid infinite loop on empty match
    }
    if (last < line.size()) out.append(line, last, std::string::npos);
    return out;
}

struct Grepper {
    const Options& opt;
    const std::regex& re;
    bool show_name;

    explicit Grepper(const Options& o, const std::regex& r, bool sn) : opt(o), re(r), show_name(sn) {}

    // Returns number of matching lines found in the stream.
    long long process(std::istream& in, const std::string& name) {
        std::string line;
        long long line_no = 0;
        long long matches = 0;
        std::vector<std::string> buffer;  // used for -l early exit / -c
        while (std::getline(in, line)) {
            ++line_no;
            if (line_no == 1 && line.size() >= 3 &&
                (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line.erase(0, 3);  // strip UTF-8 BOM
            if (!line.empty() && line.back() == '\r') line.pop_back();
            bool matched = std::regex_search(line, re);
            if (matched == opt.invert) continue;  // XOR with invert flag
            ++matches;

            if (opt.files_only) return matches;      // one match is enough
            if (opt.count_only) continue;            // defer output

            std::string prefix;
            if (show_name) prefix += name + ":";
            if (opt.line_number) prefix += std::to_string(line_no) + ":";
            std::string body = (opt.color && !opt.invert) ? highlight(line, re) : line;
            std::cout << prefix << body << "\n";
        }
        if (opt.count_only) {
            if (show_name) std::cout << name << ":";
            std::cout << matches << "\n";
        }
        return matches;
    }
};

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    std::string err;
    if (!parse_args(argc, argv, opt, err)) {
        std::cerr << "regrep: " << err << "\nTry 'regrep --help'.\n";
        return 2;
    }

    auto flags = std::regex::ECMAScript;
    if (opt.ignore_case) flags |= std::regex::icase;
    std::regex re;
    try {
        re = std::regex(opt.pattern, flags);
    } catch (const std::regex_error& e) {
        std::cerr << "regrep: invalid pattern: " << e.what() << "\n";
        return 2;
    }

    // Expand directory arguments when -r is set.
    std::vector<std::string> files = opt.paths;
    if (opt.recursive) {
        std::vector<std::string> expanded;
        std::error_code ec;
        for (const auto& p : opt.paths) {
            if (fs::is_directory(p, ec)) {
                for (auto it = fs::recursive_directory_iterator(p, fs::directory_options::skip_permission_denied, ec);
                     it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) { ec.clear(); continue; }
                    if (fs::is_regular_file(it->path(), ec)) expanded.push_back(it->path().string());
                }
            } else {
                expanded.push_back(p);
            }
        }
        files.swap(expanded);
    }

    // Decide whether to show filenames.
    bool show_name;
    if (opt.with_filename == 1) show_name = true;
    else if (opt.with_filename == 0) show_name = false;
    else show_name = files.size() > 1;

    long long total = 0;
    int any_error = 0;

    if (files.empty()) {
        Grepper g(opt, re, opt.with_filename == 1);
        total += g.process(std::cin, "(stdin)");
    } else {
        for (const auto& f : files) {
            std::ifstream in(f);
            if (!in) {
                std::cerr << "regrep: cannot open '" << f << "'\n";
                any_error = 1;
                continue;
            }
            Grepper g(opt, re, show_name);
            long long m = g.process(in, f);
            if (opt.files_only && m > 0) std::cout << f << "\n";
            total += m;
        }
    }

    if (any_error) return 2;
    return total > 0 ? 0 : 1;  // grep convention: 1 == no matches
}
