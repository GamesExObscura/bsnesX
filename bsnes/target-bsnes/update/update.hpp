//bsnesX: version flag and GitHub update check (Windows).
//
//The check is one HTTPS request to GitHub's "latest release" API with no
//library to ship. It runs off the UI thread, and any failure (offline, a
//firewall, GitHub down) is just an empty answer.
#pragma once

#if defined(PLATFORM_WINDOWS)

#include <atomic>
#include <string>
#include <thread>
#include <array>
#include <algorithm>
#include <winhttp.h>

namespace Update {

//This fork's own version, shown by -v and compared with the newest release.
inline constexpr const char* Version = "1.0.1";

//Fixed here, not taken from GitHub's reply, so "Open the download page" can
//only ever open bsnesX's own release page.
inline constexpr const char* ReleasesPage = "https://github.com/GamesExObscura/bsnesX/releases/latest";

//"v1.2.3" or "1.2.3" as three numbers. Anything missing counts as 0.
inline auto parse(const std::string& text) -> std::array<int, 3> {
  std::array<int, 3> parts{};
  size_t at = 0;
  if(at < text.size() && (text[at] == 'v' || text[at] == 'V')) ++at;
  for(auto& part : parts) {
    size_t first = at;
    while(at < text.size() && text[at] >= '0' && text[at] <= '9' && at - first < 6) {
      part = part * 10 + (text[at] - '0');
      ++at;
    }
    if(at == first || at >= text.size() || text[at] != '.') break;
    ++at;
  }
  return parts;
}

//bsnesX.exe -v or --version. Front ends such as LaunchBox run it to find out
//which version is installed, so it prints one line and leaves without a
//window, an audio device or a single file touched.
inline auto isVersionFlag(const char* argument) -> bool {
  return _stricmp(argument, "-v") == 0 || _stricmp(argument, "--version") == 0;
}

//bsnesX is a windowed program, so normally there is nowhere to print. A caller
//that connects a pipe or a file (which is what a redirected front end is) is
//used first. Failing that, the line goes to the console it was started from.
inline auto printVersion() -> void {
  std::string line = std::string("bsnesX ") + Version + "\r\n";
  DWORD written = 0;
  HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if(out != nullptr && out != INVALID_HANDLE_VALUE) {
    DWORD type = GetFileType(out);
    if(type == FILE_TYPE_PIPE || type == FILE_TYPE_DISK) {
      WriteFile(out, line.data(), (DWORD)line.size(), &written, nullptr);
      return;
    }
  }
  if(AttachConsole(ATTACH_PARENT_PROCESS)) {
    HANDLE console = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, 0, nullptr);
    if(console != INVALID_HANDLE_VALUE) {
      WriteFile(console, line.data(), (DWORD)line.size(), &written, nullptr);
      CloseHandle(console);
    }
    FreeConsole();
  }
}

//The newest release's tag from GitHub, or empty on any failure. Drafts and
//pre-releases are never "latest", so they never prompt.
inline auto fetchLatestTag() -> std::string {
  std::string tag;
  HINTERNET session = WinHttpOpen(L"bsnesX/1.0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if(!session) return tag;
  WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
  HINTERNET connection = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
  HINTERNET request = !connection ? nullptr
    : WinHttpOpenRequest(connection, L"GET", L"/repos/GamesExObscura/bsnesX/releases/latest",
                         nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  DWORD status = 0;
  DWORD statusSize = sizeof(status);
  if(request
  && WinHttpSendRequest(request, L"Accept: application/vnd.github+json\r\n", (DWORD)-1,
                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
  && WinHttpReceiveResponse(request, nullptr)
  && WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                         WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)
  && status == 200) {
    //The reply is a few kilobytes. The cap only stops a broken proxy from
    //feeding this forever.
    constexpr size_t maxReply = 1 << 20;
    std::string body;
    DWORD available = 0;
    while(WinHttpQueryDataAvailable(request, &available) && available > 0 && body.size() + available <= maxReply) {
      size_t oldSize = body.size();
      body.resize(oldSize + available);
      DWORD read = 0;
      if(!WinHttpReadData(request, &body[oldSize], available, &read) || read == 0) {
        body.resize(oldSize);
        break;
      }
      body.resize(oldSize + read);
    }
    //tag_name comes before the release notes in the reply, so the first
    //match is the field and never text quoted in the notes.
    auto key = body.find("\"tag_name\"");
    auto open = key == std::string::npos ? key : body.find('"', key + 10);
    auto close = open == std::string::npos ? open : body.find('"', open + 1);
    if(close != std::string::npos && close - open - 1 <= 32) {
      auto value = body.substr(open + 1, close - open - 1);
      bool plain = std::all_of(value.begin(), value.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_';
      });
      if(plain) tag = value;
    }
  }
  if(request) WinHttpCloseHandle(request);
  if(connection) WinHttpCloseHandle(connection);
  WinHttpCloseHandle(session);
  return tag;
}

//The thread writes `latest`, then sets `done`; the UI thread reads `latest`
//only after seeing `done`, so nothing else needs locking.
inline std::atomic<bool> running{false};
inline std::atomic<bool> done{false};
inline std::string latest;

inline auto start() -> bool {
  if(running.exchange(true)) return false;
  done = false;
  std::thread([] {
    latest = fetchLatestTag();
    done = true;
  }).detach();
  return true;
}

}

#endif
