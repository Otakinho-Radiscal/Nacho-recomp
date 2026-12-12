// nacho-recomp launcher: runs nacho_setup.py and collects what it reports.
//
// The script prints one JSON event per line (see its docstring). A Run starts
// it, reads its output on a thread of its own and keeps the events for the
// screens, which take them once a frame. Anything it prints that isn't JSON (a
// tool's own message, say) arrives as a "log" event.

#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "json.h"

struct SDL_Process;

namespace nacho {

// Where the launcher finds its things.
struct Setup {
  std::filesystem::path root;    // the port's folder
  std::filesystem::path python;  // the Python that runs the script
  std::filesystem::path script;  // launcher/py/nacho_setup.py
  std::string lang;              // "pt" or "en"
};

// Finds the port's folder (the launcher's own, or one above it, with
// launcher/py/nacho_setup.py in it) and a Python: the one that comes with the
// launcher (launcher/python/), $NACHO_PYTHON, or one on the PATH. False, with
// what is missing in |error|, when there isn't one.
bool FindSetup(Setup* out, std::string* error);

// UTF-8 for SDL and ImGui, from a path, and back.
std::string Utf8(const std::filesystem::path& path);
std::filesystem::path PathFromUtf8(const std::string& text);

class Run {
 public:
  // Starts "python nacho_setup.py --root <root> --lang <lang> <args...>".
  Run(const Setup& setup, const std::vector<std::string>& args);
  ~Run();
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;

  // The events that arrived since the last call.
  std::vector<Json> Take();

  bool running() const { return !finished_; }
  // Finished, and its last event said it worked.
  bool ok() const { return finished_ && ok_; }
  // Why it couldn't even start (empty when it did).
  const std::string& start_error() const { return start_error_; }

  // Stops it, with whatever it started (a build's compiler, say).
  void Cancel();

 private:
  void Read();
  void Add(const std::string& line);

  SDL_Process* process_ = nullptr;
  long long pid_ = 0;
  std::thread reader_;
  std::mutex mutex_;
  std::vector<Json> events_;
  std::atomic<bool> finished_{false};
  std::atomic<bool> ok_{false};
  std::atomic<bool> cancelled_{false};
  std::string start_error_;
};

}  // namespace nacho
