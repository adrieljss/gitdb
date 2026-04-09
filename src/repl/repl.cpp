#include "gitdb/gitdb.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/branch.hpp"
#include "util.hpp"
#include "kv.hpp"
#include "commit.hpp"
#include "branch.hpp"
#include "diff.hpp"
#include "merge.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <optional>
#include <vector>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <regex>
#ifdef _WIN32
#include <windows.h>
#endif
using namespace gitdb;
static volatile sig_atomic_t g_sigint = 0;
static void on_sigint(int) { g_sigint = 1; }
#ifdef _WIN32
static BOOL WINAPI console_ctrl_handler(DWORD type) {
  if (type == CTRL_C_EVENT) { g_sigint = 1; return TRUE; }
  return FALSE;
}
static HANDLE g_hIn = nullptr;
static DWORD g_orig_mode = 0;
static HANDLE g_hOut = nullptr;
static std::string g_last_line;
static std::vector<std::string> g_history;
static int g_hist_pos = -1;
static void restore_console() {
  if (g_hIn) SetConsoleMode(g_hIn, g_orig_mode);
}
static std::optional<std::string> read_line_win() {
  std::string buf; size_t pos = 0; size_t last_len = 0;
  INPUT_RECORD rec; DWORD read = 0;
  CONSOLE_SCREEN_BUFFER_INFO csbi; GetConsoleScreenBufferInfo(g_hOut, &csbi);
  COORD base = csbi.dwCursorPosition;
  auto set_cursor = [&](size_t x) {
    COORD c = base; c.X = base.X + static_cast<SHORT>(x); SetConsoleCursorPosition(g_hOut, c);
  };
  auto redraw_all = [&]() {
    set_cursor(0);
    std::cout << buf;
    if (last_len > buf.size()) {
      size_t pad = last_len - buf.size();
      for (size_t i = 0; i < pad; ++i) std::cout << " ";
    }
    last_len = buf.size();
    set_cursor(pos);
    std::cout.flush();
  };
  while (true) {
    if (!ReadConsoleInput(g_hIn, &rec, 1, &read)) return std::nullopt;
    if (rec.EventType != KEY_EVENT) continue;
    const KEY_EVENT_RECORD& k = rec.Event.KeyEvent;
    if (!k.bKeyDown) continue;
    WORD vk = k.wVirtualKeyCode;
    bool ctrl = (k.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
    char ch = k.uChar.AsciiChar;
    if (vk == VK_RETURN) { std::cout << "\n"; return buf; }
    if (vk == VK_BACK) { if (pos > 0) { pos--; buf.erase(buf.begin() + pos); redraw_all(); } continue; }
    if (vk == VK_DELETE) { if (pos < buf.size()) { buf.erase(buf.begin() + pos); redraw_all(); } continue; }
    if (vk == VK_LEFT) { if (pos > 0) { pos--; set_cursor(pos); std::cout.flush(); } continue; }
    if (vk == VK_RIGHT) { if (pos < buf.size()) { pos++; set_cursor(pos); std::cout.flush(); } continue; }
    if (vk == VK_HOME) { pos = 0; set_cursor(pos); std::cout.flush(); continue; }
    if (vk == VK_END) { pos = buf.size(); set_cursor(pos); std::cout.flush(); continue; }
    if (vk == VK_UP) {
      if (!g_history.empty()) {
        if (g_hist_pos == -1) g_hist_pos = static_cast<int>(g_history.size()) - 1;
        else if (g_hist_pos > 0) g_hist_pos--;
        buf = g_history[g_hist_pos]; pos = buf.size(); redraw_all();
      }
      continue;
    }
    if (vk == VK_DOWN) {
      if (g_hist_pos != -1) {
        g_hist_pos++;
        if (g_hist_pos >= static_cast<int>(g_history.size())) { g_hist_pos = -1; buf.clear(); pos = 0; }
        else { buf = g_history[g_hist_pos]; pos = buf.size(); }
        redraw_all();
      }
      continue;
    }
    if (ctrl && (vk == 'C' || ch == 3)) { std::cout << "\n"; return std::string(); }
    if (ch >= 32) { buf.insert(buf.begin() + pos, ch); pos++; redraw_all(); }
  }
}
#endif
static std::string repo_label(const std::string& path) {
  std::filesystem::path p(path);
  auto name = p.filename().string();
  if (!name.empty()) return name;
  return "?";
}
static std::optional<Hash> validate_repo(const std::string& path) {
  std::filesystem::path root(path);
  if (!std::filesystem::exists(root) || !std::filesystem::is_directory(root)) return std::nullopt;
  auto headp = root / "HEAD";
  if (!std::filesystem::exists(headp)) return std::nullopt;
  std::ifstream hfs(headp, std::ios::binary);
  std::string branch; std::getline(hfs, branch);
  if (branch.empty()) return std::nullopt;
  auto refp = root / "refs" / "heads" / branch;
  if (!std::filesystem::exists(refp)) return std::nullopt;
  std::ifstream rfs(refp, std::ios::binary);
  std::string hex; std::getline(rfs, hex);
  auto parsed = from_hex(hex);
  if (!parsed.has_value()) return std::nullopt;
  if (hex.size() < 2) return std::nullopt;
  auto objp = root / "objects" / hex.substr(0,2) / hex;
  if (!std::filesystem::exists(objp)) return std::nullopt;
  return *parsed;
}
static bool reserved_repo_name(const std::string& path) {
  std::filesystem::path p(path);
  auto name = p.filename().string();
  std::string lower; lower.reserve(name.size());
  for (char c : name) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  return lower == "objects" || lower == "refs" || lower == "head";
}
int main() {
  std::string repo_path = (std::filesystem::current_path() / ".gitdb").string();
  Repository repo(repo_path);
  std::cout << "gitdb repl\n";
  std::cout << "commands: put/get/del/match/scan/root, commit <subcmd>, branch <subcmd>, repo <subcmd>, help, exit\n";
  std::string line;
  while (true) {
    std::cout << repo_label(repo_path) << "> ";
    if (!std::getline(std::cin, line)) break;
    std::istringstream iss(line); std::string cmd; if (!(iss >> cmd)) continue;
    if (cmd == "exit" || cmd == "quit") break;
    if (cmd == "help") { gitdb_repl::print_help(); continue; }
    if (cmd == "repo") {
      std::string sub; if (!gitdb_repl::read_string(iss, sub)) { std::cout << "usage: repo <init|open|delete|gc> <path?>\n"; continue; }
      if (sub == "init") {
        std::string path; if (!gitdb_repl::read_string(iss, path)) { std::cout << "usage: repo init <path>\n"; continue; }
        if (reserved_repo_name(path)) { std::cout << "invalid repository name\n"; continue; }
        repo = Repository(path);
        if (repo.log().empty()) { (void)repo.commit("initial"); }
        repo_path = path;
        std::cout << "ok\n";
        continue;
      }
      if (sub == "open") {
        std::string path; if (!gitdb_repl::read_string(iss, path)) { std::cout << "usage: repo open <path>\n"; continue; }
        if (reserved_repo_name(path)) { std::cout << "invalid repository name\n"; continue; }
        repo = Repository(path);
        repo_path = path;
        std::cout << "ok\n";
        continue;
      }
      if (sub == "delete") {
        std::string path; if (!gitdb_repl::read_string(iss, path)) { std::cout << "usage: repo delete <path>\n"; continue; }
        if (reserved_repo_name(path)) { std::cout << "invalid repository name\n"; continue; }
        std::filesystem::path p(path);
        if (!std::filesystem::exists(p) || !std::filesystem::is_directory(p)) { std::cout << "invalid repository\n"; continue; }
        if (std::filesystem::equivalent(p, std::filesystem::path(repo_path))) { std::cout << "cannot delete current repository\n"; continue; }
        std::error_code ec;
        std::filesystem::remove_all(p, ec);
        if (ec) { std::cout << "error\n"; continue; }
        std::cout << "ok\n";
        continue;
      }
      if (sub == "gc") {
        auto res = repo.gc();
        std::cout << "ok " << res.first << " " << res.second << "\n";
        continue;
      }
      std::cout << "unknown repo subcommand\n"; continue;
    }
    if (gitdb_repl::handle_kv(repo, cmd, iss)) continue;
    if (cmd == "commit") { gitdb_repl::handle_commit(repo, iss); continue; }
    if (cmd == "branch") { gitdb_repl::handle_branch(repo, iss); continue; }
    if (cmd == "diff") { gitdb_repl::handle_diff(repo, iss); continue; }
    if (cmd == "merge") { gitdb_repl::handle_merge(repo, iss); continue; }
    std::cout << "unknown command\n";
  }
  return 0;
}
