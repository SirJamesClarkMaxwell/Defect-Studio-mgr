#pragma once
#include <functional>
#include <string>
#include <vector>
struct ImDrawCmd;
struct ImDrawList;
struct ImGuiWindow;
namespace ImGuiRemote {
// The window a person would name: a child panel belongs to it, but a docked window and a sub-menu are windows of their own.
const ImGuiWindow* OwnerWindow(const ImGuiWindow* part);
struct CallbackDrawing { const ImDrawList* list = nullptr; float x = 0, y = 0; }; // a draw list shown by a draw callback, its origin on the screen
using CallbackDrawings = std::function<CallbackDrawing(const ImDrawCmd&)>;
struct TextRun { float left, top, right, bottom; std::string text; int group; }; // screen coordinates; group = draw list (window or child window)
// Text the window and its child windows really draw, in reading order: read from the glyph quads of their draw lists, so plots, tables and
// input fields are included and nothing is clicked. Call at the end of a frame (a Test Engine TestFunc is). Vertical axis titles too.
// `complete` turns false when the font texture was repacked during this frame; read again after the next one.
std::vector<TextRun> VisibleText(const ImGuiWindow& window, const CallbackDrawings& drawnByCallback, bool* complete = nullptr);
// The runs of one row joined, "x,y text", relative to the given origin.
std::vector<std::string> TextLines(const std::vector<TextRun>& runs, float originX, float originY);
}
