#pragma once
#include "VisibleText.hpp"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
struct ImGuiTest;
struct ImGuiTestEngine;
namespace ImGuiRemote {
// Drives a running ImGui program from another process, without the mouse, the keyboard or OCR: one long Test Engine test that reads requests from a
// named pipe, one JSON object per line. Copy this folder into any program that has ImGui, the Test Engine and nlohmann json. Protocol: README.md.
struct Command { // an action of the application by name; JSON because this is the process edge
    std::string name, description;
    nlohmann::json parameters = nlohmann::json::object(); // JSON schema of the arguments
    std::function<nlohmann::json(const nlohmann::json&)> run;
};
struct Options { // every function is called on the main thread before a frame begins, like the handler of a keyboard shortcut
    std::string name;                                                       // pipe \\.\pipe\imgui-remote-<name>
    std::filesystem::path output;                                           // screenshots and requests.jsonl (what was asked, how long it took, errors)
    std::function<std::vector<Command>()> commands;
    std::function<std::size_t()> runningJobs;                               // for "wait"
    std::function<bool(const std::string& chord)> pressChord;               // shortcuts the program reads outside ImGui; false = not one of them
    std::function<void(const std::vector<std::string>&)> answerFileDialog;  // the next native file dialog returns these paths; empty = forget the answer
    std::function<std::vector<std::string>()> warnings;                     // found by the program since the last call, e.g. widget ID conflicts
    CallbackDrawings drawnByCallback;                                       // text painted into a draw list of the program and shown by ImDrawList::AddCallback
    double quitWithoutClient_s = 1800;                                      // a forgotten hidden program ends by itself
};
// Queue the returned test alone; the program ends after "quit". Throws std::runtime_error when the pipe name is taken.
ImGuiTest* Register(ImGuiTestEngine* engine, Options options);
}
