#pragma once
#include <memory>
#include <optional>
#include <string>
namespace ImGuiRemote {
// Named pipe for one local client of the same Windows user. Every call returns at once, no thread: a slow or lost client never stops the program.
class PipeServer {
public:
    explicit PipeServer(const std::string& name);
    ~PipeServer();
    std::optional<std::string> ReadLine(); // nullopt = nothing yet
    void WriteLine(std::string line);      // starts sending; call Sent() every frame until it is true, before the next line
    bool Sent();
    bool Connected() const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}
