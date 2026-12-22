// nacho-recomp launcher: runs nacho_setup.py (see runner.h).

#include "runner.h"

#include <cstdlib>
#include <initializer_list>
#include <string_view>

#include <SDL3/SDL.h>

namespace nacho {

namespace fs = std::filesystem;

std::string Utf8(const fs::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

fs::path PathFromUtf8(const std::string& text) {
  return fs::path(std::u8string(text.begin(), text.end()));
}

namespace {

#ifdef _WIN32
constexpr char kPathSeparator = ';';
#else
constexpr char kPathSeparator = ':';
#endif

bool IsFile(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(path, ec);
}

// A program on the PATH. On Windows, the "python.exe" in WindowsApps only
// opens the Microsoft Store, so it doesn't count.
fs::path OnPath(std::initializer_list<const char*> names) {
  const char* path = std::getenv("PATH");
  if (!path) {
    return {};
  }
  std::string_view rest(path);
  while (!rest.empty()) {
    const size_t end = rest.find(kPathSeparator);
    const std::string dir(rest.substr(0, end));
    rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
    if (dir.empty() || dir.find("WindowsApps") != std::string::npos) {
      continue;
    }
    for (const char* name : names) {
      const fs::path candidate = PathFromUtf8(dir) / name;
      if (IsFile(candidate)) {
        return candidate;
      }
    }
  }
  return {};
}

// An event made here, as the script would have sent it.
Json MakeEvent(const char* type, const std::string& text) {
  std::string escaped;
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      escaped.push_back('\\');
    }
    if (static_cast<unsigned char>(c) >= 0x20) {
      escaped.push_back(c);
    }
  }
  Json event;
  Json::Parse(std::string("{\"event\": \"") + type + "\", \"text\": \"" + escaped + "\"}", &event);
  return event;
}

std::string Language() {
  int count = 0;
  SDL_Locale** locales = SDL_GetPreferredLocales(&count);
  std::string lang = "en";
  if (locales && count > 0 && locales[0]->language &&
      std::string_view(locales[0]->language) == "pt") {
    lang = "pt";
  }
  SDL_free(locales);
  return lang;
}

}  // namespace

bool FindSetup(Setup* out, std::string* error) {
  *out = Setup();
  // The port's folder: where the launcher is, or a folder above it (a build
  // of the launcher sits in launcher/out/...).
  if (const char* root = std::getenv("NACHO_ROOT")) {
    out->root = PathFromUtf8(root);
  } else if (const char* base = SDL_GetBasePath()) {
    fs::path dir = PathFromUtf8(base);
    for (int up = 0; up < 6 && !dir.empty(); ++up) {
      if (IsFile(dir / "launcher" / "py" / "nacho_setup.py")) {
        out->root = dir;
        break;
      }
      const fs::path parent = dir.parent_path();
      if (parent == dir) {
        break;
      }
      dir = parent;
    }
  }
  if (out->root.empty()) {
    *error = "launcher/py/nacho_setup.py was not found next to the launcher or above it";
    return false;
  }
  out->script = out->root / "launcher" / "py" / "nacho_setup.py";

  // The Python: the launcher's own first. pythonw has no console window.
#ifdef _WIN32
  for (const char* name : {"pythonw.exe", "python.exe"}) {
    if (IsFile(out->root / "launcher" / "python" / name)) {
      out->python = out->root / "launcher" / "python" / name;
      break;
    }
  }
#endif
  if (out->python.empty()) {
    if (const char* python = std::getenv("NACHO_PYTHON")) {
      out->python = PathFromUtf8(python);
    }
  }
  if (out->python.empty()) {
#ifdef _WIN32
    out->python = OnPath({"pythonw.exe", "python.exe"});
#else
    out->python = OnPath({"python3", "python"});
#endif
  }
  if (out->python.empty()) {
    *error = "no Python was found (launcher/python/, NACHO_PYTHON or the PATH)";
    return false;
  }
  out->lang = Language();
  return true;
}

Run::Run(const Setup& setup, const std::vector<std::string>& args) {
  // The launcher's version: update compares it with the newest release, and build keeps it.
  std::vector<std::string> command = {Utf8(setup.python), "-X",     "utf8",      "-u",
                                      Utf8(setup.script), "--root", Utf8(setup.root),
                                      "--lang",           setup.lang, "--launcher-version",
                                      NACHO_VERSION};
  command.insert(command.end(), args.begin(), args.end());
  std::vector<const char*> argv;
  for (const std::string& arg : command) {
    argv.push_back(arg.c_str());
  }
  argv.push_back(nullptr);

  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  const std::string cwd = Utf8(setup.root);
  SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
  process_ = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  if (!process_) {
    start_error_ = SDL_GetError();
    events_.push_back(MakeEvent("error", "Python could not start: " + start_error_));
    finished_ = true;
    return;
  }
  pid_ = SDL_GetNumberProperty(SDL_GetProcessProperties(process_), SDL_PROP_PROCESS_PID_NUMBER, 0);
  reader_ = std::thread([this] { Read(); });
}

Run::~Run() {
  if (!finished_) {
    Cancel();
  }
  if (reader_.joinable()) {
    reader_.join();
  }
  if (process_) {
    SDL_DestroyProcess(process_);
  }
}

void Run::Read() {
  SDL_IOStream* output = SDL_GetProcessOutput(process_);
  std::string pending;
  char buffer[4096];
  while (output) {
    const size_t got = SDL_ReadIO(output, buffer, sizeof(buffer));
    if (got == 0) {
      if (SDL_GetIOStatus(output) == SDL_IO_STATUS_NOT_READY) {
        SDL_Delay(10);
        continue;
      }
      break;  // the end, or an error
    }
    pending.append(buffer, got);
    size_t end;
    while ((end = pending.find('\n')) != std::string::npos) {
      Add(pending.substr(0, end));
      pending.erase(0, end + 1);
    }
  }
  if (!pending.empty()) {
    Add(pending);
  }
  int code = -1;
  SDL_WaitProcess(process_, true, &code);
  if (code != 0 && ok_) {
    ok_ = false;  // said "done" but then failed anyway
  }
  if (cancelled_) {
    ok_ = false;
  }
  finished_ = true;
}

void Run::Add(const std::string& raw) {
  std::string line = raw;
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
    line.pop_back();
  }
  if (line.empty()) {
    return;
  }
  Json event;
  if (!Json::Parse(line, &event) || event["event"].text().empty()) {
    event = MakeEvent("log", line);  // not one of the script's events: as it is
  }
  if (event["event"].text() == "done") {
    ok_ = event["ok"].boolean();
  }
  std::lock_guard lock(mutex_);
  events_.push_back(std::move(event));
}

std::vector<Json> Run::Take() {
  std::lock_guard lock(mutex_);
  std::vector<Json> taken;
  taken.swap(events_);
  return taken;
}

void Run::Cancel() {
  if (finished_ || !process_) {
    return;
  }
  cancelled_ = true;
#ifdef _WIN32
  // Python, and what it started under it.
  if (pid_ > 0) {
    const std::string pid = std::to_string(pid_);
    const char* argv[] = {"taskkill", "/T", "/F", "/PID", pid.c_str(), nullptr};
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);  // no console
    SDL_Process* kill = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (kill) {
      SDL_DestroyProcess(kill);  // a background process runs on by itself
      return;
    }
  }
#endif
  SDL_KillProcess(process_, true);
}

}  // namespace nacho
