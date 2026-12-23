#include "PipeServer.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>
#include <algorithm>
#include <stdexcept>
#include <vector>
#pragma comment(lib, "advapi32.lib")
namespace ImGuiRemote {
namespace {
constexpr DWORD bufferBytes = 1 << 16;
constexpr std::size_t maxLineBytes = 1 << 20;
constexpr ULONGLONG writeTimeout_ms = 10000;
std::runtime_error WindowsError(const std::string& what) { return std::runtime_error(what + ", Windows error " + std::to_string(GetLastError())); }
std::string CurrentUserSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) throw WindowsError("OpenProcessToken");
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    char* text = nullptr;
    const bool ok = GetTokenInformation(token, TokenUser, buffer.data(), size, &size) &&
                    ConvertSidToStringSidA(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &text);
    CloseHandle(token);
    if (!ok) throw WindowsError("Current user");
    std::string sid = text;
    LocalFree(text);
    return sid;
}
}
struct PipeServer::State {
    HANDLE pipe = INVALID_HANDLE_VALUE, event = nullptr;
    OVERLAPPED io{}; // one operation at a time: accept, or send
    bool connecting = false, connected = false, sending = false;
    std::string received, outgoing;
    ULONGLONG sendStart = 0;
    void Disconnect() {
        DisconnectNamedPipe(pipe); // also ends a pending send
        connected = false;
        received.clear();
    }
    void Begin() {
        io = {};
        io.hEvent = event;
    }
    void Accept() {
        DWORD ignored;
        if (!connecting) {
            Begin();
            if (ConnectNamedPipe(pipe, &io)) connected = true;
            else if (const DWORD error = GetLastError(); error == ERROR_IO_PENDING) connecting = true;
            else if (error == ERROR_PIPE_CONNECTED) connected = true;
            else Disconnect(); // the client came and left before we looked
        } else if (GetOverlappedResult(pipe, &io, &ignored, FALSE)) {
            connecting = false;
            connected = true;
        } else if (GetLastError() != ERROR_IO_INCOMPLETE) {
            connecting = false;
            Disconnect();
        }
    }
};
PipeServer::PipeServer(const std::string& name) : state(std::make_unique<State>()) {
    const std::string access = "D:P(A;;GA;;;" + CurrentUserSid() + ")"; // the default list lets everyone read
    SECURITY_ATTRIBUTES security{sizeof security, nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorA(access.c_str(), SDDL_REVISION_1, &security.lpSecurityDescriptor, nullptr)) throw WindowsError("Pipe access list");
    const std::string path = R"(\\.\pipe\imgui-remote-)" + name;
    state->pipe = CreateNamedPipeA(path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                   PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, bufferBytes, bufferBytes, 0, &security);
    const DWORD error = GetLastError();
    LocalFree(security.lpSecurityDescriptor);
    SetLastError(error);
    if (state->pipe == INVALID_HANDLE_VALUE) throw WindowsError("Cannot create " + path + " (is another program using this name?)");
    state->event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
}
PipeServer::~PipeServer() {
    // Closing now would drop an answer the client has not read yet; FlushFileBuffers could wait for ever.
    for (int i = 0; i < 100 && state->connected && PeekNamedPipe(state->pipe, nullptr, 0, nullptr, nullptr, nullptr); ++i) Sleep(10);
    if (state->connecting || state->sending) {
        DWORD ignored;
        CancelIoEx(state->pipe, &state->io);
        GetOverlappedResult(state->pipe, &state->io, &ignored, TRUE);
    }
    if (state->pipe != INVALID_HANDLE_VALUE) CloseHandle(state->pipe);
    if (state->event) CloseHandle(state->event);
}
bool PipeServer::Connected() const { return state->connected; }
std::optional<std::string> PipeServer::ReadLine() {
    if (!state->connected) state->Accept();
    if (!state->connected) return std::nullopt;
    DWORD available = 0;
    if (!PeekNamedPipe(state->pipe, nullptr, 0, nullptr, &available, nullptr)) {
        state->Disconnect();
        return std::nullopt;
    }
    if (available) {
        const std::size_t before = state->received.size();
        available = DWORD(std::min<std::size_t>(available, maxLineBytes + 1 - before));
        state->received.resize(before + available);
        OVERLAPPED io{};
        io.hEvent = state->event;
        DWORD read = 0;
        const bool started = ReadFile(state->pipe, state->received.data() + before, available, nullptr, &io) || GetLastError() == ERROR_IO_PENDING;
        const bool ok = started && GetOverlappedResult(state->pipe, &io, &read, TRUE); // the bytes are already there: this does not wait
        state->received.resize(before + read);
        if (!ok || (state->received.size() > maxLineBytes && state->received.find('\n') == std::string::npos)) {
            state->Disconnect();
            return std::nullopt;
        }
    }
    const std::size_t end = state->received.find('\n');
    if (end == std::string::npos) return std::nullopt;
    std::string line = state->received.substr(0, end);
    state->received.erase(0, end + 1);
    return line;
}
void PipeServer::WriteLine(std::string line) {
    if (!state->connected) return;
    state->outgoing = std::move(line) + '\n';
    state->sendStart = GetTickCount64();
    state->Begin();
    state->sending = WriteFile(state->pipe, state->outgoing.data(), DWORD(state->outgoing.size()), nullptr, &state->io) || GetLastError() == ERROR_IO_PENDING;
    if (!state->sending) state->Disconnect();
}
bool PipeServer::Sent() {
    if (!state->sending) return true;
    DWORD written = 0;
    if (GetOverlappedResult(state->pipe, &state->io, &written, FALSE)) {
        state->sending = false;
        return true;
    }
    if (GetLastError() == ERROR_IO_INCOMPLETE) {
        if (state->connected && GetTickCount64() - state->sendStart > writeTimeout_ms) state->Disconnect(); // the client does not read
        return false;
    }
    state->sending = false; // the client left
    state->Disconnect();
    return true;
}
}
