// filesync - A tiny rsync-like one-way directory synchronizer.
//
// Author: LIN HAIYU <kimjinxiangyu@gmail.com>
// Part of: https://github.com/jinxiangyu0718/opensouerce
//
// Copies files from SOURCE into DEST, transferring only files that are new or
// changed (compared by size and modification time). Optionally mirrors the
// source by deleting files in DEST that no longer exist in SOURCE.
//
// Usage:
//   filesync [options] SOURCE DEST
//
// Options:
//   -n, --dry-run   Show what would happen without changing anything.
//   -d, --delete    Delete files/dirs in DEST that are not in SOURCE (mirror).
//   -v, --verbose   List every file inspected, not just transfers.
//   -h, --help      Show this help.
//
// Build: g++ -std=c++17 -O2 -o filesync filesync.cpp   (link -lstdc++fs on old GCC)

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#include <filesystem>

namespace fs = std::filesystem;

namespace {

struct Options {
    bool dry_run = false;
    bool del = false;
    bool verbose = false;
    fs::path source;
    fs::path dest;
};

struct Stats {
    long long copied = 0;
    long long updated = 0;
    long long skipped = 0;
    long long deleted = 0;
    long long errors = 0;
};

void print_help() {
    std::cout <<
        "filesync - one-way directory synchronizer (mini rsync)\n\n"
        "Usage: filesync [options] SOURCE DEST\n\n"
        "  -n, --dry-run   Show actions without changing anything\n"
        "  -d, --delete    Remove items in DEST missing from SOURCE (mirror)\n"
        "  -v, --verbose   List every file inspected\n"
        "  -h, --help      Show this help\n";
}

bool parse_args(int argc, char** argv, Options& opt, std::string& err) {
    std::vector<std::string> positionals;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-n" || a == "--dry-run") opt.dry_run = true;
        else if (a == "-d" || a == "--delete") opt.del = true;
        else if (a == "-v" || a == "--verbose") opt.verbose = true;
        else if (a == "-h" || a == "--help") { print_help(); std::exit(0); }
        else if (!a.empty() && a[0] == '-' && a != "-") { err = "unknown option: " + a; return false; }
        else positionals.push_back(a);
    }
    if (positionals.size() != 2) { err = "expected SOURCE and DEST"; return false; }
    opt.source = positionals[0];
    opt.dest = positionals[1];
    return true;
}

// Two files are considered equal if both size and mtime match.
bool needs_transfer(const fs::path& src, const fs::path& dst, std::error_code& ec) {
    if (!fs::exists(dst, ec)) return true;
    auto ssize = fs::file_size(src, ec);
    if (ec) return true;
    auto dsize = fs::file_size(dst, ec);
    if (ec) return true;
    if (ssize != dsize) return true;
    auto st = fs::last_write_time(src, ec);
    if (ec) return true;
    auto dt = fs::last_write_time(dst, ec);
    if (ec) return true;
    return st != dt;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    std::string err;
    if (!parse_args(argc, argv, opt, err)) {
        std::cerr << "filesync: " << err << "\nTry 'filesync --help'.\n";
        return 2;
    }

    std::error_code ec;
    if (!fs::exists(opt.source, ec) || !fs::is_directory(opt.source, ec)) {
        std::cerr << "filesync: source '" << opt.source.string() << "' is not a directory\n";
        return 1;
    }

    const std::string prefix = opt.dry_run ? "[dry-run] " : "";
    Stats stats;

    // Ensure destination root exists.
    if (!fs::exists(opt.dest, ec)) {
        std::cout << prefix << "mkdir " << opt.dest.string() << "\n";
        if (!opt.dry_run) {
            fs::create_directories(opt.dest, ec);
            if (ec) { std::cerr << "filesync: cannot create '" << opt.dest.string() << "': " << ec.message() << "\n"; return 1; }
        }
    }

    // Pass 1: copy new/changed files from source to dest, mirror directories.
    for (auto it = fs::recursive_directory_iterator(opt.source, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) { std::cerr << "filesync: walk error: " << ec.message() << "\n"; stats.errors++; ec.clear(); continue; }
        const fs::path& sp = it->path();
        fs::path rel = fs::relative(sp, opt.source, ec);
        if (ec) { ec.clear(); continue; }
        fs::path dp = opt.dest / rel;

        std::error_code dec;
        if (fs::is_directory(sp, dec)) {
            if (!fs::exists(dp, dec)) {
                std::cout << prefix << "mkdir " << dp.string() << "\n";
                if (!opt.dry_run) { fs::create_directories(dp, dec); if (dec) stats.errors++; }
            } else if (opt.verbose) {
                std::cout << "dir   " << rel.string() << "\n";
            }
        } else if (fs::is_regular_file(sp, dec)) {
            bool exists_dst = fs::exists(dp, dec);
            if (needs_transfer(sp, dp, dec)) {
                std::cout << prefix << (exists_dst ? "update " : "copy   ") << rel.string() << "\n";
                if (!opt.dry_run) {
                    fs::create_directories(dp.parent_path(), dec);
                    fs::copy_file(sp, dp, fs::copy_options::overwrite_existing, dec);
                    if (dec) { std::cerr << "filesync: copy failed for '" << rel.string() << "': " << dec.message() << "\n"; stats.errors++; }
                    else fs::last_write_time(dp, fs::last_write_time(sp, dec), dec);  // preserve mtime
                }
                if (exists_dst) stats.updated++; else stats.copied++;
            } else {
                if (opt.verbose) std::cout << "skip   " << rel.string() << "\n";
                stats.skipped++;
            }
        }
    }

    // Pass 2: optional mirror delete of extras in dest.
    if (opt.del && fs::exists(opt.dest, ec)) {
        std::vector<fs::path> to_delete;
        for (auto it = fs::recursive_directory_iterator(opt.dest, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            fs::path rel = fs::relative(it->path(), opt.dest, ec);
            if (ec) { ec.clear(); continue; }
            if (!fs::exists(opt.source / rel, ec)) to_delete.push_back(it->path());
        }
        // Delete deepest paths first so directories become empty before removal.
        std::sort(to_delete.begin(), to_delete.end(),
                  [](const fs::path& a, const fs::path& b) { return a.string().size() > b.string().size(); });
        for (const auto& p : to_delete) {
            std::cout << prefix << "delete " << fs::relative(p, opt.dest, ec).string() << "\n";
            if (!opt.dry_run) {
                std::error_code dec;
                fs::remove(p, dec);
                if (dec) stats.errors++; else stats.deleted++;
            } else {
                stats.deleted++;
            }
        }
    }

    std::cout << "\n" << prefix << "done: "
              << stats.copied << " copied, "
              << stats.updated << " updated, "
              << stats.skipped << " unchanged, "
              << stats.deleted << " deleted, "
              << stats.errors << " errors\n";
    return stats.errors ? 1 : 0;
}
