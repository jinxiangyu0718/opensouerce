// dedup_sort - Remove duplicate lines and/or sort a text file.
//
// Author: LIN HAIYU <kimjinxiangyu@gmail.com>
// Part of: https://github.com/jinxiangyu0718/opensouerce
//
// Usage:
//   dedup_sort [options] [file]
//
// Options:
//   -u, --unique         Remove duplicate lines.
//   -s, --sort           Sort lines ascending.
//   -r, --reverse        Sort lines descending (implies --sort).
//   -i, --ignore-case    Case-insensitive comparison for dedup/sort.
//   -c, --count          Prefix each line with its occurrence count.
//   -o, --output <file>  Write result to <file> instead of stdout.
//   -h, --help           Show this help.
//
// If no file is given, reads from standard input.
//
// Build: g++ -std=c++17 -O2 -o dedup_sort dedup_sort.cpp

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

struct Options {
    bool unique = false;
    bool sort = false;
    bool reverse = false;
    bool ignore_case = false;
    bool count = false;
    std::string input_path;   // empty => stdin
    std::string output_path;  // empty => stdout
};

std::string to_lower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

void print_help() {
    std::cout <<
        "dedup_sort - remove duplicate lines and/or sort a text file\n\n"
        "Usage: dedup_sort [options] [file]\n\n"
        "  -u, --unique         Remove duplicate lines\n"
        "  -s, --sort           Sort lines ascending\n"
        "  -r, --reverse        Sort lines descending (implies --sort)\n"
        "  -i, --ignore-case    Case-insensitive comparison\n"
        "  -c, --count          Prefix each line with its occurrence count\n"
        "  -o, --output <file>  Write to file instead of stdout\n"
        "  -h, --help           Show this help\n\n"
        "With no file, reads standard input.\n";
}

bool parse_args(int argc, char** argv, Options& opt, std::string& err) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-u" || a == "--unique") {
            opt.unique = true;
        } else if (a == "-s" || a == "--sort") {
            opt.sort = true;
        } else if (a == "-r" || a == "--reverse") {
            opt.sort = true;
            opt.reverse = true;
        } else if (a == "-i" || a == "--ignore-case") {
            opt.ignore_case = true;
        } else if (a == "-c" || a == "--count") {
            opt.count = true;
            opt.unique = true;  // counting implies deduplication
        } else if (a == "-o" || a == "--output") {
            if (i + 1 >= argc) { err = "missing argument for " + a; return false; }
            opt.output_path = argv[++i];
        } else if (a == "-h" || a == "--help") {
            print_help();
            std::exit(0);
        } else if (!a.empty() && a[0] == '-' && a != "-") {
            err = "unknown option: " + a;
            return false;
        } else {
            if (!opt.input_path.empty()) { err = "multiple input files given"; return false; }
            opt.input_path = a;
        }
    }
    return true;
}

std::vector<std::string> read_lines(std::istream& in) {
    std::vector<std::string> lines;
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        if (first) {
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line.erase(0, 3);  // strip UTF-8 BOM
            first = false;
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();  // tolerate CRLF
        lines.push_back(line);
    }
    return lines;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    std::string err;
    if (!parse_args(argc, argv, opt, err)) {
        std::cerr << "dedup_sort: " << err << "\nTry 'dedup_sort --help'.\n";
        return 2;
    }

    std::vector<std::string> lines;
    if (opt.input_path.empty()) {
        lines = read_lines(std::cin);
    } else {
        std::ifstream in(opt.input_path);
        if (!in) {
            std::cerr << "dedup_sort: cannot open '" << opt.input_path << "'\n";
            return 1;
        }
        lines = read_lines(in);
    }

    auto key = [&](const std::string& s) {
        return opt.ignore_case ? to_lower(s) : s;
    };

    // Deduplicate while preserving first-seen order; track counts.
    std::vector<std::string> result;
    std::vector<long long> counts;
    if (opt.unique) {
        std::unordered_map<std::string, size_t> seen;  // key -> index in result
        for (const auto& l : lines) {
            std::string k = key(l);
            auto it = seen.find(k);
            if (it == seen.end()) {
                seen.emplace(k, result.size());
                result.push_back(l);
                counts.push_back(1);
            } else {
                counts[it->second]++;
            }
        }
    } else {
        result = lines;
        counts.assign(result.size(), 1);
    }

    // Sort, keeping counts attached to their line.
    if (opt.sort) {
        std::vector<size_t> order(result.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            const std::string ka = key(result[a]);
            const std::string kb = key(result[b]);
            return opt.reverse ? (ka > kb) : (ka < kb);
        });
        std::vector<std::string> sr;
        std::vector<long long> sc;
        sr.reserve(result.size());
        sc.reserve(counts.size());
        for (size_t idx : order) { sr.push_back(result[idx]); sc.push_back(counts[idx]); }
        result.swap(sr);
        counts.swap(sc);
    }

    std::ostream* out = &std::cout;
    std::ofstream ofs;
    if (!opt.output_path.empty()) {
        ofs.open(opt.output_path);
        if (!ofs) {
            std::cerr << "dedup_sort: cannot write '" << opt.output_path << "'\n";
            return 1;
        }
        out = &ofs;
    }

    for (size_t i = 0; i < result.size(); ++i) {
        if (opt.count) (*out) << counts[i] << '\t';
        (*out) << result[i] << '\n';
    }
    return 0;
}
