# CLI Tools (C++17)

A small collection of self-contained command-line utilities written in modern
C++ (C++17, no external dependencies). Each tool lives in a single `.cpp` file
under [`src/`](src).

- **Author / Maintainer:** LIN HAIYU &lt;kimjinxiangyu@gmail.com&gt;
- **GitHub:** [jinxiangyu0718](https://github.com/jinxiangyu0718)
- **Repository:** https://github.com/jinxiangyu0718/opensouerce

This project is owned and maintained by **LIN HAIYU**
(email: **kimjinxiangyu@gmail.com**), who is the sole author and copyright
holder of all source code herein.

| Tool | What it does |
|------|--------------|
| [`dedup_sort`](src/dedup_sort.cpp) | Remove duplicate lines and/or sort a text file |
| [`filesync`](src/filesync.cpp)     | One-way directory sync (a mini `rsync`) |
| [`csvjson`](src/csvjson.cpp)       | Convert between CSV and JSON |
| [`regrep`](src/regrep.cpp)         | Regex-based `grep` clone (`std::regex`) |

## Building

Any C++17 compiler works. Two options are provided.

### Make

```bash
make            # builds all tools into ./bin
make clean
```

### CMake

```bash
cmake -B build
cmake --build build
```

On Windows with MSVC you can compile a single tool directly, e.g.:

```bat
cl /std:c++17 /EHsc /O2 src\regrep.cpp
```

> Note: with GCC older than 9, `<filesystem>` needs `-lstdc++fs`
> (already handled by the CMake build).

## Usage

### dedup_sort

```bash
dedup_sort [options] [file]
  -u, --unique         Remove duplicate lines
  -s, --sort           Sort ascending
  -r, --reverse        Sort descending
  -i, --ignore-case    Case-insensitive comparison
  -c, --count          Prefix each line with its occurrence count
  -o, --output <file>  Write to file instead of stdout
```

```bash
# Unique, sorted, case-insensitive
dedup_sort -u -s -i names.txt

# Show how many times each line appears
dedup_sort -c access.log
```

### filesync

```bash
filesync [options] SOURCE DEST
  -n, --dry-run   Show actions without changing anything
  -d, --delete    Remove items in DEST missing from SOURCE (mirror)
  -v, --verbose   List every file inspected
```

```bash
# Preview a mirror sync
filesync -n -d ./photos /backup/photos

# Actually mirror it
filesync -d ./photos /backup/photos
```

Files are transferred only when size or modification time differs.

### csvjson

```bash
csvjson [options] [file]
  -f, --from <fmt>   Input format: csv | json (default: auto)
  -t, --to <fmt>     Output format: csv | json (default: opposite)
  -o, --output <f>   Write to file instead of stdout
  -p, --pretty       Pretty-print JSON output
```

```bash
# CSV -> pretty JSON
csvjson -p data.csv

# JSON -> CSV
csvjson -t csv data.json -o data.csv
```

CSV parsing follows RFC-4180 quoting (`"`-wrapped fields, `""` escapes). A
minimal built-in JSON parser handles objects, arrays, strings, numbers,
booleans, and null.

### regrep

```bash
regrep [options] PATTERN [file ...]
  -i, --ignore-case    Case-insensitive matching
  -v, --invert         Select non-matching lines
  -n, --line-number    Prefix matches with line numbers
  -c, --count          Print only the count of matching lines
  -l, --files          Print only names of files with matches
  -r, --recursive      Recurse into directory arguments
      --color          Highlight matches with ANSI colors
```

```bash
# Case-insensitive search with line numbers
regrep -in "error|warning" server.log

# Recursively find TODOs across a tree
regrep -rn "TODO" src/
```

Patterns use ECMAScript regex syntax (`std::regex`). Exit status follows the
`grep` convention: `0` if any line matched, `1` if none, `2` on error.

## Author

**LIN HAIYU** &lt;kimjinxiangyu@gmail.com&gt; — GitHub:
[jinxiangyu0718](https://github.com/jinxiangyu0718)

## License

[MIT](LICENSE) © 2026 LIN HAIYU &lt;kimjinxiangyu@gmail.com&gt;
