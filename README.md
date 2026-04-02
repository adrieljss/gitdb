<div align="center">
  <img src="misc/gitdb-with-text.png" alt="GitDB Logo" width="300" />
  <h1>GitDB - git-like Database</h1>
</div>

GitDB is a key-value database made in C++ using modified BTrees where you can branch from a specific time without copying the whole database, branching actually costs nothing.

## Getting Started

- Prereqs
  - CMake 3.16+
  - A C++23 compiler (MSVC, Clang, or GCC)

1. Configure

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
# Optional:
# - Enable examples: -DGITDB_BUILD_EXAMPLES=ON
# - Disable tests:   -DGITDB_BUILD_TESTS=OFF
```

2. Build

```sh
cmake --build build --config Release -- -j 4
```

3. Binaries

- build/gitdb_repl — interactive REPL
- build/gitdb_tests — test suite
- build/gitdb_basic_usage — example (if built with -DGITDB_BUILD_EXAMPLES=ON)

## REPL

Here are some commands to try out if you want to just try things out in GitDB.

> **GitDB is designed for you to commit each time you make (one or more) changes**
> committing costs nothing, so you should do it whenever possible (preferably every time you do something).

Run the REPL:

```sh
./build/gitdb_repl
```

By default it opens a repository under the current directory called .gitdb. You can create/open another path using repo commands.

Commands:

- See the Command Reference section at the end of this document for a concise table of all commands and usage.

Tips:

- Timestamps are **strictly** in ISO-8601 UTC: YYYY-MM-DDTHH:MM:SSZ (e.g., 2024-03-01T12:34:56Z).
- Strings can be quoted using "..." with escapes (\n, \t, \", \\).
- **Commit often,** commits are cheap and enable easy time travel.
- **Use scan for prefix queries (scan \<prefix\>),** match uses regex and traverses all nodes, so prefer it only when needed. Use match .\* to display all keys.

Example session:

```text
repo init ./mydb
put "user:1" "alice"
put "user:2" "bob"
commit create "add users"
scan "user:"              # list keys with prefix
get "user:1"              # "alice"
put "user:1" "newalice"   # "newalice"
commit create "edit alice"
get "user:1" [iso8601]    # queries user:1 data at a specific time
match "^user:\\d+$"       # regex matching keys
commit log                # view history
branch create feature <HEAD_HEX>
branch checkout feature
put "user:3" "charlie"
commit create "add charlie"
diff refs main feature    # show changes between refs (from main to feature)
diff refs feature main    # (from feature to main)
```

## Library Quickstart

Include the headers and use the Repository API (most of the time you only need Repository, since everything is there).

```cpp
#include "gitdb/gitdb.hpp"
using namespace gitdb;

int main() {
  Repository repo("./.gitdb");
  repo.put("hello", "world");
  auto h = repo.commit("initial").value();

  auto v = repo.get("hello");
  if (v) { std::string s(v->begin(), v->end()); /* use s */ }

  // Time travel
  auto snap = repo.at(h).value();
  auto v2 = snap.get("hello"); // value at that commit
}
```

## Tests

Run the test suite:

```sh
./build/gitdb_tests
```

## Notes

- Repository layout uses content-addressed objects and simple refs:
  - objects/<prefix>/<hex>, refs/heads/<branch>, HEAD stores current branch
- Large values are stored as separate blobs, small values inline in leaf nodes
- Diff and merge engines operate on immutable B-tree roots; merges can use a conflict resolver

## Command Reference

| Area   | Command      | Usage                                  | Description                                                                                                          |
| ------ | ------------ | -------------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| KV     | put          | put <key> <value>                      | Insert or update a key in the working tree.                                                                          |
| KV     | get          | get <key> [iso8601]                    | Get a value at HEAD, or at a specific timestamp (UTC ISO-8601).                                                      |
| KV     | del          | del <key>                              | Delete a key from the working tree.                                                                                  |
| KV     | scan         | scan <begin> [end]                     | Range scan with inclusive end: [begin, end] by internally using end+0xFF. With only <begin>, performs a prefix scan. |
| KV     | match        | match <regex>                          | Regex match on keys. Use match .\* to display all keys. Traverses all nodes; prefer scan for prefix.                 |
| KV     | root         | root                                   | Print the current HEAD commit hash.                                                                                  |
| Commit | create       | commit create <message>                | Create a commit from the working tree and advance HEAD.                                                              |
| Commit | show         | commit show <hex>                      | Display commit metadata (root, parents, timestamp, message).                                                         |
| Commit | checkout     | commit checkout <hex>                  | Set the working tree to a commit’s root (detached snapshot).                                                         |
| Commit | list/log     | commit list; commit log                | List commit history on the current branch.                                                                           |
| Commit | head         | commit head                            | Show the HEAD commit summary.                                                                                        |
| Branch | create       | branch create <name> <hex>             | Create a branch pointing at the given commit.                                                                        |
| Branch | checkout     | branch checkout <name>                 | Switch to a branch and update the working tree.                                                                      |
| Branch | list         | branch list                            | List all branches; the current branch is marked with \*.                                                             |
| Branch | head         | branch head                            | Print current branch name and its head commit hash.                                                                  |
| Branch | cc           | branch cc <name> <hex>                 | Create and checkout a branch at the given commit.                                                                    |
| Repo   | init         | repo init <path>                       | Create a repository at path; seeds an initial commit if empty.                                                       |
| Repo   | open         | repo open <path>                       | Open an existing repository at path.                                                                                 |
| Repo   | delete       | repo delete <path>                     | Delete a repository directory (not the current one).                                                                 |
| Diff   | diff         | diff <from-commit-hex> <to-commit-hex> | Show changes between two commits.                                                                                    |
| Diff   | diff refs    | diff refs <from-ref> <to-ref>          | Diff using refs (branch/tag) and shorthand \~N (e.g., main\~1).                                                      |
| Merge  | merge        | merge <branch-name> <message>          | Merge branch into current HEAD; creates a merge commit.                                                              |
| Merge  | merge ours   | merge ours <branch-name> <message>     | Resolve conflicts preferring ours.                                                                                   |
| Merge  | merge theirs | merge theirs <branch-name> <message>   | Resolve conflicts preferring theirs.                                                                                 |

## License

MIT (see [LICENSE](./LICENSE))
