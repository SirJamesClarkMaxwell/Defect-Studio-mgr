#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS // ImVec2 + ImVec2
#endif
#include "RemoteSession.hpp"
#include "PipeServer.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_te_engine.h>
#include <imgui_te_context.h>
#include <imgui_te_coroutine.h>
#include <imgui_te_internal.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <map>
#include <numeric>
#include <set>
#include <thread>
#include <process.h>
namespace ImGuiRemote {
namespace {
using json = nlohmann::json;
using Clock = std::chrono::steady_clock;
struct RequestError : std::runtime_error {
    RequestError(std::string code, const std::string& message) : std::runtime_error(message), code(std::move(code)) {}
    std::string code; // "not_found", "bad_request", "failed", "timeout"
};
std::string Lower(std::string text) {
    for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
// What a person sees of a label: without "##id", icon glyphs and outer spaces.
std::string Visible(std::string_view label) {
    label = label.substr(0, label.find("##"));
    std::string text;
    for (const char* p = label.data(); p < label.data() + label.size();) {
        unsigned int c = 0;
        const int bytes = std::max(1, ImTextCharFromUtf8(&c, p, label.data() + label.size()));
        if (!((c >= 0xE000 && c <= 0xF8FF) || c >= 0xF0000)) text.append(p, std::size_t(bytes));
        p += bytes;
    }
    const auto first = text.find_first_not_of(' ');
    return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(' ') - first + 1);
}
std::string IdText(ImGuiID id) {
    char text[16];
    std::snprintf(text, sizeof text, "#%08X", id);
    return text;
}
std::string Title(const ImGuiWindow& window) { // for a message: what a person sees, and the id to use
    const std::string shown = Visible(window.Name);
    return (shown.empty() ? window.Name : shown) + " (" + IdText(window.ID) + ")";
}
std::string Saved(const std::string& title) { return title.substr(0, title.find_last_not_of("* ") + 1); } // programs mark unsaved changes with " *"
std::size_t Edits(const std::string& a, const std::string& b) { // Levenshtein distance
    std::vector<std::size_t> row(b.size() + 1);
    std::iota(row.begin(), row.end(), std::size_t(0));
    for (const char c : a) {
        std::size_t diagonal = row[0]++;
        for (std::size_t j = 0; j < b.size(); ++j) diagonal = std::exchange(row[j + 1], std::min({diagonal + (c != b[j]), row[j] + 1, row[j + 1] + 1}));
    }
    return row.back();
}
std::string Escaped(std::string_view name) { // a '/' inside a name is not a path separator
    std::string text;
    for (const char c : name) {
        if (c == '/' || c == '\\') text += '\\';
        text += c;
    }
    return text;
}
std::vector<std::string> Names(std::string_view path) { // "a/b\\/c" gives "a" and "b/c"
    std::vector<std::string> names(1);
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '/') names.emplace_back();
        else names.back() += path[path[i] == '\\' && i + 1 < path.size() ? ++i : i];
    }
    return names;
}
// The watchdog of the Test Engine only marks a test as failed, and a loop inside the engine may go on for ever. Every loop has to yield, so a request
// that takes too long is left from there; the session goes on.
void (*yieldFrame)() = nullptr;             // the function of the engine
const ImGuiTestContext* inRequest = nullptr; // nullptr between requests
void YieldOrTimeout() {
    yieldFrame();
    if (!inRequest || !inRequest->IsError() || inRequest->RunningTime < inRequest->EngineIO->ConfigWatchdogKillTest) return;
    throw RequestError("timeout", "Stopped after " + std::to_string(int(inRequest->RunningTime)) + " s. Whether the request was done is unknown: look at the state before you repeat it");
}
ImGuiKeyChord ParseChord(const std::string& text) {
    ImGuiKeyChord chord = 0;
    std::string rest = text;
    for (std::size_t plus; (plus = rest.find('+')) != std::string::npos && plus + 1 < rest.size(); rest.erase(0, plus + 1)) {
        const std::string modifier = Lower(rest.substr(0, plus));
        if (modifier == "ctrl") chord |= ImGuiMod_Ctrl;
        else if (modifier == "shift") chord |= ImGuiMod_Shift;
        else if (modifier == "alt") chord |= ImGuiMod_Alt;
        else if (modifier == "super") chord |= ImGuiMod_Super;
        else throw RequestError("bad_request", "Unknown modifier in " + text);
    }
    const std::string name = Lower(rest);
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key)
        if (Lower(ImGui::GetKeyName(ImGuiKey(key))) == name) return chord | key;
    throw RequestError("bad_request", "Unknown key in " + text + "; use ImGui names such as Ctrl+S, Enter, Escape, LeftArrow, F5");
}
struct Item {
    ImGuiTestItemInfo info;
    std::string label, text, caption;
};
struct WindowState { std::string name; std::vector<std::string> lines; ImRect rect; };
struct Snapshot { std::map<ImGuiID, WindowState> windows; std::string focus; };

class Session {
public:
    ImGuiTestCoroutineInterface coroutines{}; // the engine keeps a pointer to it
    explicit Session(Options value) : options(std::move(value)), pipe(options.name), log(options.output / "requests.jsonl", std::ios::app) {}
    void BeforeFrame() { // main thread, outside the frame: the place of a keyboard shortcut, safe also for a font reload or a new layout
        if (auto task = std::exchange(mainTask, nullptr)) task();
    }
    void Loop(ImGuiTestContext* context) {
        ctx = context;
        auto lastClient = Clock::now();
        while (!quit && !ctx->Abort) {
            ctx->RunningTime = 0; // the Test Engine watchdog is per request
            if (pipe.Connected()) lastClient = Clock::now();
            if (std::chrono::duration<double>(Clock::now() - lastClient).count() > options.quitWithoutClient_s) break;
            if (const auto line = pipe.ReadLine()) {
                pipe.WriteLine(Answer(*line).dump(-1, ' ', false, json::error_handler_t::replace));
                while (!pipe.Sent()) Pause();
                ctx->Yield();
            } else Pause();
        }
    }
private:
    Options options;
    PipeServer pipe;
    std::ofstream log;
    ImGuiTestContext* ctx = nullptr;
    std::function<void()> mainTask;
    bool quit = false;

    void Pause() { // nothing to do: do not burn a core
        ctx->RunningTime = 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        ctx->Yield();
    }
    // ---- one request
    json Answer(const std::string& line) {
        const auto start = Clock::now();
        json request, answer = json::object(), error;
        std::optional<Snapshot> before;
        const auto guarded = [&](const std::function<void()>& work) {
            const auto failed = [&](const char* code, const char* message) { if (error.is_null()) error = {{"code", code}, {"message", message}}; };
            inRequest = ctx;
            try { work(); }
            catch (const RequestError& e) { failed(e.code.c_str(), e.what()); }
            catch (const json::exception& e) { failed("bad_request", e.what()); }
            catch (const std::exception& e) { failed("failed", e.what()); }
            inRequest = nullptr;
            if (const std::string errors = Log(ImGuiTestVerboseLevel_Error); ctx->IsError() && error.is_null())
                error = {{"code", errors.find("Unable to locate item") != std::string::npos ? "not_found" : "failed"}, {"message", errors}};
            if (std::string warnings = Log(ImGuiTestVerboseLevel_Warning); !warnings.empty()) answer["warnings"].push_back(std::move(warnings));
            Release();
        };
        if (const std::string errors = Log(ImGuiTestVerboseLevel_Error); !errors.empty()) answer["warnings"].push_back("Before this request: " + errors);
        Release();
        guarded([&] {
            request = json::parse(line);
            const auto handler = Handlers().find(request.at("op").get<std::string>());
            if (handler == Handlers().end()) throw RequestError("bad_request", "Unknown op " + request["op"].dump());
            if (handler->second.acts) {
                before = Take();
                if (request.contains("file_dialog")) AnswerFileDialog(request["file_dialog"]);
            }
            answer["result"] = (this->*handler->second.run)(request);
        });
        if (before) guarded([&] {
            ctx->Yield(3);
            if (json changed = Changes(*before, Take()); !changed.empty()) answer["changed"] = std::move(changed);
            if (request.contains("file_dialog")) AnswerFileDialog(json::array()); // not for a later, different dialog
        });
        if (options.warnings)
            for (std::string& warning : options.warnings()) answer["warnings"].push_back(std::move(warning));
        if (request.contains("id")) answer["id"] = request["id"];
        answer["ok"] = error.is_null();
        const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
        log << json{{"request", request}, {"ms", took}, {"error", error}}.dump(-1, ' ', false, json::error_handler_t::replace) << std::endl;
        if (!error.is_null()) {
            answer.erase("result");
            answer["error"] = std::move(error);
        }
        return answer;
    }
    std::string Log(ImGuiTestVerboseLevel level) {
        ImGuiTextBuffer lines;
        ctx->TestOutput->Log.ExtractLinesForVerboseLevels(level, level, &lines);
        return lines.c_str();
    }
    // A failed action returns early: forget its error and give back what it may still hold, so that the next request starts clean.
    void Release() {
        ctx->TestOutput->Status = ImGuiTestStatus_Running;
        ctx->TestOutput->Log.Clear();
        ctx->ErrorCounter = 0;
        ctx->RunningTime = 0;
        ctx->OpFlags = ImGuiTestOpFlags_None;
        ctx->ForeignWindowsToHide.clear();
        ctx->Engine->GatherTask.Clear();
        ctx->Engine->FindByLabelTask = {};
        ImGuiContext& g = *ctx->UiContext;
        g.ItemUnclipByLog = g.LogEnabled;
        for (int button = 0; button < ImGuiMouseButton_COUNT; ++button)
            if (ctx->Inputs->MouseButtonsValue & (1 << button)) ctx->MouseUp(button);
        if (g.IO.KeyMods) ctx->KeyUp(g.IO.KeyMods);
    }
    void OnMain(const std::function<void()>& work) { // application code never runs on the test's own thread
        std::exception_ptr error;
        bool done = false;
        mainTask = [&] {
            try { work(); } catch (...) { error = std::current_exception(); }
            done = true;
        };
        while (!done && !ctx->Abort) ctx->Yield();
        mainTask = nullptr;
        if (error) std::rethrow_exception(error);
    }
    void AnswerFileDialog(const json& paths) {
        if (!options.answerFileDialog) throw RequestError("failed", "This program does not replace its file dialogs");
        OnMain([&, list = paths.get<std::vector<std::string>>()] { options.answerFileDialog(list); });
    }

    // ---- what is on the screen
    ImVec2 Origin() const { return ImGui::GetMainViewport()->Pos; }
    json Rect(const ImRect& r) const { return {int(r.Min.x - Origin().x), int(r.Min.y - Origin().y), int(r.GetWidth()), int(r.GetHeight())}; }
    std::vector<ImGuiWindow*> Windows() const { // front first
        std::vector<ImGuiWindow*> result;
        for (int i = ctx->UiContext->Windows.Size; i-- > 0;) {
            ImGuiWindow* window = ctx->UiContext->Windows[i];
            const bool unused = window->IsFallbackWindow && !window->WriteAccessed; // "Debug##Default" without any widget
            if (window->Active && !unused && OwnerWindow(window) == window) result.push_back(window);
        }
        return result;
    }
    static ImGuiWindow* Root(ImGuiWindow* window) { return window ? const_cast<ImGuiWindow*>(OwnerWindow(window)) : nullptr; }
    std::vector<TextRun> Text(const ImGuiWindow& window) {
        bool complete = true;
        auto runs = VisibleText(window, options.drawnByCallback, &complete);
        if (!complete) {
            ctx->Yield();
            runs = VisibleText(window, options.drawnByCallback);
        }
        return runs;
    }
    Snapshot Take() {
        Snapshot result;
        for (ImGuiWindow* window : Windows())
            if (!window->Hidden) result.windows[window->ID] = {window->Name, TextLines(Text(*window), Origin().x, Origin().y), window->Rect()};
        if (const ImGuiWindow* focus = Root(ctx->UiContext->NavWindow)) result.focus = focus->Name;
        return result;
    }
    static json Changes(const Snapshot& before, const Snapshot& after) {
        json changed = json::object();
        for (const auto& [id, window] : before.windows)
            if (!after.windows.contains(id)) changed["closed"].push_back(window.name);
        for (const auto& [id, window] : after.windows) {
            const auto old = before.windows.find(id);
            if (old == before.windows.end()) changed["opened"].push_back(window.name);
            else if (old->second.rect.Min.x != window.rect.Min.x || old->second.rect.Min.y != window.rect.Min.y || old->second.rect.Max.x != window.rect.Max.x ||
                     old->second.rect.Max.y != window.rect.Max.y) changed["moved"].push_back(window.name);
            const std::vector<std::string> none;
            const auto& lines = old == before.windows.end() ? none : old->second.lines;
            const auto without = [](const std::vector<std::string>& all, const std::vector<std::string>& others) {
                std::vector<std::string> rest;
                std::ranges::copy_if(all, std::back_inserter(rest), [&](const std::string& line) { return std::ranges::find(others, line) == others.end(); });
                return rest;
            };
            auto removed = without(lines, window.lines), added = without(window.lines, lines);
            const std::size_t moved = std::erase_if(removed, [&](const std::string& line) { // the same text at another place, e.g. below a new line
                const auto same = std::ranges::find(added, line.substr(line.find(' ')), [](const std::string& other) { return other.substr(other.find(' ')); });
                if (same == added.end()) return false;
                added.erase(same);
                return true;
            });
            json text = json::array();
            for (const std::string& line : removed) text.push_back("- " + line);
            for (std::string& line : added) text.push_back(std::move(line));
            if (moved) text.push_back("~ " + std::to_string(moved) + " lines moved");
            if (!text.empty()) changed["text"][window.name] = std::move(text);
        }
        if (before.focus != after.focus) changed["focus"] = after.focus;
        return changed;
    }

    // ---- finding windows and items
    ImGuiWindow& FindWindow(const std::string& name) {
        const auto windows = Windows();
        if (ImGuiWindow* focus = Root(ctx->UiContext->NavWindow); focus && name == "$FOCUSED") return *focus;
        if (!name.empty() && name[0] == '#' && name.size() == 9)
            for (ImGuiWindow* window : windows)
                if (IdText(window->ID) == name) return *window;
        for (ImGuiWindow* window : windows)
            if (window->ID == ImHashStr(name.c_str())) return *window; // the full name, or only its "###id"
        const std::string wanted = Lower(Visible(name));
        for (ImGuiWindow* window : windows)
            if (!wanted.empty() && Lower(Visible(window->Name)) == wanted) return *window;
        for (ImGuiWindow* window : windows)
            if (!Saved(wanted).empty() && Saved(Lower(Visible(window->Name))) == Saved(wanted)) return *window;
        std::string known;
        for (const ImGuiWindow* window : windows) known += (known.empty() ? "" : ", ") + Title(*window);
        throw RequestError("not_found", "No window '" + name + "'. Open: " + known);
    }
    // "//Window/item" with the window's real name, so that the visible title is enough. Other references stay as they are.
    std::string FullPath(const std::string& ref) {
        if (!ref.starts_with("//") || ref.starts_with("//$")) return ref;
        std::string name;
        std::size_t i = 2;
        for (; i < ref.size() && ref[i] != '/'; ++i) {
            if (ref[i] == '\\' && i + 1 < ref.size()) ++i;
            name += ref[i];
        }
        ImGuiWindow& window = FindWindow(name);
        if (window.Hidden && window.DockIsActive) ctx->WindowFocus(window.ID); // a person would click its tab first
        return "//" + Escaped(window.Name) + ref.substr(i);
    }
    struct Ref { // keeps the path alive: ImGuiTestRef only points to it
        std::string path;
        ImGuiID id = 0;
        operator ImGuiTestRef() const { return id ? ImGuiTestRef(id) : ImGuiTestRef(path.c_str()); }
    };
    Ref ReadRef(const json& request, const char* key = "ref") {
        const std::string text = request.at(key);
        if (text.size() == 9 && text[0] == '#') return {{}, ImGuiID(std::stoul(text.substr(1), nullptr, 16))};
        if (!text.starts_with("//")) throw RequestError("bad_request", "ref is //Window/path or #1234ABCD from items: " + text);
        return {FullPath(text)};
    }
    ImGuiTestItemInfo Info(ImGuiID id) {
        const ImGuiTestItemInfo info = ctx->ItemInfo(id, ImGuiTestOpFlags_NoError);
        if (!info.ID) throw RequestError("not_found", "The item is gone: " + IdText(id));
        return info;
    }
    // Finds an item; a closed tree row or menu named in the path is opened on the way.
    ImGuiTestItemInfo Require(const Ref& ref) {
        if (ref.id) return Info(ref.id);
        if (const std::size_t any = ref.path.find("**/"); any != std::string::npos) return Search(ref.path, any);
        const auto look = [&](const std::string& path) { return ctx->ItemInfo(path.c_str(), ImGuiTestOpFlags_NoError); };
        ImGuiTestItemInfo info = look(ref.path);
        for (std::size_t i = 2; !info.ID && i < ref.path.size(); ++i) {
            if (ref.path[i] == '\\') ++i;
            else if (ref.path[i] == '/')
                if (const ImGuiTestItemInfo parent = look(ref.path.substr(0, i)); parent.ID && (parent.StatusFlags & ImGuiItemStatusFlags_Openable) && !(parent.StatusFlags & ImGuiItemStatusFlags_Opened)) {
                    SetOpen(parent.ID, true);
                    info = look(ref.path);
                }
        }
        if (!info.ID) throw RequestError("not_found", "No item " + ref.path);
        return info;
    }
    // "//Window/a/**/b/c": the b below a at any depth, then the c below b. Not the "**/" of the Test Engine: that one compares ID names, so it does not
    // know what a row "Sample 1###row" shows, it takes the first of several, and it may pan the window for ever when there is none.
    ImGuiTestItemInfo Search(const std::string& path, std::size_t any) {
        if (path[any - 1] != '/') throw RequestError("bad_request", "** stands alone between two slashes; an item with ** in its name has an id: " + path);
        const auto before = Names(path.substr(2, any - 3));
        ImGuiWindow& window = FindWindow(before[0]);
        NeedShown(window);
        ImGuiTestItemInfo found;
        if (before.size() > 1) found = Require({path.substr(0, any - 1)});
        for (const std::string& name : Names(path.substr(any + 3))) {
            if (name == "**") continue;
            if ((found.StatusFlags & ImGuiItemStatusFlags_Openable) && !(found.StatusFlags & ImGuiItemStatusFlags_Opened)) SetOpen(found.ID, true);
            found = Info(FindBelow(window, found.ID ? found.ID : window.ID, name));
        }
        return found;
    }
    ImGuiID FindBelow(ImGuiWindow& window, ImGuiID parent, const std::string& name) {
        if (name.empty()) throw RequestError("bad_request", "A name is missing in the path");
        std::map<ImGuiID, std::pair<std::size_t, std::string>> seen; // how far from the name, what it is called
        std::vector<const Item*> hits;
        std::vector<Item> items;
        const auto look = [&] {
            items = Gather(window, parent, 99);
            for (const Item& item : items) {
                const bool whole = !Cut(item) || item.text.size() > item.label.size();
                const std::string shown = Cut(item) && whole ? item.text : Visible(item.label);
                if (shown.empty()) continue;
                const std::string wanted = Lower(whole ? name : name.substr(0, shown.size())), known = Lower(shown);
                seen[item.info.ID] = {known.find(wanted) != std::string::npos ? 0 : Edits(known, wanted), shown + (whole ? "" : "...")};
            }
            for (const bool anyCase : {false, true})
                if (hits.empty())
                    for (const Item& item : items)
                        if (Named(item, name, anyCase)) hits.push_back(&item);
            return !hits.empty();
        };
        constexpr int most = 200;
        int pages = most;
        if (!look()) EveryPage(window, look, pages);
        if (hits.size() == 1) return hits[0]->info.ID;
        std::string known;
        if (!hits.empty()) {
            for (const Item* item : hits) known += (known.empty() ? "" : ", ") + IdText(item->info.ID) + " at " + Rect(item->info.RectFull).dump();
            throw RequestError("failed", std::to_string(hits.size()) + " items are named '" + name + "', use an id: " + known);
        }
        std::vector<std::pair<std::size_t, std::string>> closest;
        for (const auto& [id, item] : seen) closest.push_back({item.first, "'" + item.second + "' " + IdText(id)});
        std::ranges::sort(closest);
        for (std::size_t i = 0; i < std::min<std::size_t>(5, closest.size()); ++i) known += (i ? ", " : "") + closest[i].second;
        throw RequestError("not_found", "No item '" + name + "' in " + Title(window) + (pages > 0 ? "" : ", looked at the first " + std::to_string(most) + " pages only") + ". Closed tree rows are not searched. Closest: " + (known.empty() ? "none" : known));
    }
    // The Test Engine keeps 31 bytes of a label. The rest of a longer one is known only while the screen shows it.
    static bool Cut(const Item& item) { return item.label.size() + 1 >= sizeof item.info.DebugLabel && item.label.find("##") == std::string::npos; }
    static bool Named(const Item& item, std::string name, bool anyCase) {
        std::string label = item.label, text = "  " + item.text + "  "; // two spaces separate the texts of one row
        if (anyCase) label = Lower(label), text = Lower(text), name = Lower(name);
        return Cut(item) ? text.find("  " + name + "  ") != std::string::npos : label == name || Visible(label) == name;
    }
    // Looks page by page until it is found: a long list submits only the rows in view, a panel out of view submits nothing. Vertical only.
    bool EveryPage(ImGuiWindow& part, const std::function<bool()>& look, int& pages) {
        const float start = part.Scroll.y, page = std::max(part.InnerRect.GetHeight() * 0.8f, 1.0f);
        for (float y = 0; pages > 0; y += page) {
            --pages;
            ctx->RunningTime = 0; // a bounded number of steps, not a hang
            ImGui::SetScrollY(&part, y);
            ctx->Yield(2);
            if (look()) return true;
            const std::vector<ImGuiWindow*> children(part.DC.ChildWindows.begin(), part.DC.ChildWindows.end());
            for (ImGuiWindow* child : children)
                if (child->Active && !child->Hidden && OwnerWindow(child) == OwnerWindow(&part) && EveryPage(*child, look, pages)) return true;
            if (y >= part.ScrollMax.y) break;
        }
        ImGui::SetScrollY(&part, start);
        ctx->Yield(2);
        return false;
    }
    // ---- the simulated mouse
    // Goes to an item as a person would: scrolls to it and brings its window to the front. The functions of the Test Engine may also move or resize
    // windows and close a dialog to reach it, which would hide exactly the faults a person has with the program.
    void Aim(ImGuiID id) {
        ImGuiTestItemInfo info = Info(id);
        if (info.ItemFlags & ImGuiItemFlags_Disabled) throw RequestError("failed", "The item is disabled");
        if (info.NavLayer == ImGuiNavLayer_Main)
            for (ImGuiWindow* window = info.Window; window; window = window == OwnerWindow(window) ? nullptr : window->ParentWindow)
                for (const ImGuiAxis axis : {ImGuiAxis_X, ImGuiAxis_Y}) {
                    const float at = info.RectFull.GetCenter()[axis];
                    const ImRect& view = window->InnerClipRect;
                    if (at >= view.Min[axis] && at <= view.Max[axis]) continue;
                    ctx->ScrollTo(window->ID, axis, window->Scroll[axis] + at - view.GetCenter()[axis], ImGuiTestOpFlags_NoFocusWindow);
                    info = Info(id);
                }
        const auto visible = [&] { return info.RectClipped.GetWidth() > 0 && info.RectClipped.GetHeight() > 0; };
        if (!visible()) { // a tab outside its bar
            ctx->ScrollToItem(id, ImGuiAxis_X, ImGuiTestOpFlags_NoFocusWindow);
            info = Info(id);
        }
        if (!visible()) throw RequestError("failed", "The item cannot be scrolled into view");
        if (const ImGuiWindow* modal = ImGui::FindBlockingModal(info.Window)) throw RequestError("failed", "Blocked by the open dialog " + Title(*modal));
        // Another window lies over it, or a menu is open: a click beside a menu closes the menu.
        if (ctx->FindHoveredWindowAtPos(info.RectClipped.GetCenter()) != info.Window || !ImGui::IsWindowContentHoverable(info.Window)) {
            ctx->WindowBringToFront(info.Window->ID);
            info = Info(id);
        }
        ctx->MouseMoveToPos(info.RectClipped.GetCenter());
        const ImGuiContext& g = *ctx->UiContext;
        for (int i = 0; i < 3 && g.HoveredIdPreviousFrame != id; ++i) ctx->Yield();
        if (g.HoveredIdPreviousFrame != id)
            throw RequestError("failed", std::string("The item is covered by ") + (g.HoveredIdPreviousFrame ? "item " + IdText(g.HoveredIdPreviousFrame) + " in " : "") + (g.HoveredWindow ? Title(*g.HoveredWindow) : "nothing that takes the mouse"));
        if (g.HoveredIdPreviousFrameItemCount > 1) throw RequestError("failed", "Several widgets share the ID " + IdText(id) + ": an error of the program, the click could reach any of them");
    }
    void ClickItem(ImGuiID id, int button = 0) {
        Aim(id);
        ctx->MouseClick(button);
    }
    void SetOpen(ImGuiID id, bool open) {
        const auto done = [&] { return ((Info(id).StatusFlags & ImGuiItemStatusFlags_Opened) != 0) == open; };
        if (done()) return;
        ClickItem(id);
        ctx->Yield();
        if (done()) return;
        ctx->MouseDoubleClick(); // rows that select on a click
        ctx->Yield();
        if (!done()) throw RequestError("failed", open ? "The item does not open" : "The item does not close");
    }
    std::vector<Item> Gather(ImGuiWindow& window, ImGuiID parent, int depth) {
        ImGuiTestItemList list;
        ImGuiTestGatherTask& task = ctx->Engine->GatherTask;
        task.InParentID = parent;
        task.InMaxDepth = depth;
        task.InLayerMask = (1 << ImGuiNavLayer_Main) | (1 << ImGuiNavLayer_Menu);
        task.OutList = &list;
        ctx->UiContext->ItemUnclipByLog = true; // items scrolled out of view give their label too
        for (int size = -1, frame = 0; size != list.GetSize() && frame < 10; ++frame) {
            size = list.GetSize();
            ctx->Yield();
        }
        ctx->UiContext->ItemUnclipByLog = ctx->UiContext->LogEnabled;
        task.Clear();
        std::set<ImGuiID> frames; // parts of every window: child panels, borders, corners, title bar, scrollbars
        for (ImGuiWindow* part : ctx->UiContext->Windows) {
            if (part->IDStack.empty()) continue; // unused for a minute: ImGui freed its memory (ConfigMemoryCompactTimer)
            frames.insert({part->ID, part->ChildId, part->MoveId, ImGui::GetWindowScrollbarID(part, ImGuiAxis_X), ImGui::GetWindowScrollbarID(part, ImGuiAxis_Y)});
            for (int i = 0; i < 4; ++i) frames.insert({ImGui::GetWindowResizeCornerID(part, i), ImGui::GetWindowResizeBorderID(part, ImGuiDir(i))});
        }
        const auto runs = Text(window);
        std::vector<Item> items;
        std::vector<bool> used(runs.size());
        for (const ImGuiTestItemInfo& info : list) {
            if (frames.contains(info.ID)) continue;
            Item item{info, info.DebugLabel};
            for (std::size_t i = 0; i < runs.size(); ++i) {
                const ImVec2 centre((runs[i].left + runs[i].right) / 2, (runs[i].top + runs[i].bottom) / 2);
                if (!info.RectClipped.Contains(centre)) continue;
                item.text += (item.text.empty() ? "" : "  ") + runs[i].text;
                used[i] = true;
            }
            items.push_back(std::move(item));
        }
        for (Item& item : items) { // labels on the left, widgets named "##id"
            if (!Visible(item.label).empty()) continue;
            const ImRect& r = item.info.RectClipped;
            float best = r.Min.x - 400;
            for (std::size_t i = 0; i < runs.size(); ++i) {
                const float y = (runs[i].top + runs[i].bottom) / 2;
                if (used[i] || y < r.Min.y || y > r.Max.y || runs[i].right > r.Min.x + 1 || runs[i].right < best) continue;
                best = runs[i].right;
                item.caption = runs[i].text;
            }
        }
        const auto top = [](const Item& item) { return item.info.RectFull.Min.y; };
        std::ranges::stable_sort(items, {}, top);
        for (auto row = items.begin(); row != items.end();) { // reading order; widgets of one row differ by a few pixels
            const auto end = std::find_if(row, items.end(), [&](const Item& item) { return top(item) > top(*row) + 4; });
            std::stable_sort(row, end, [](const Item& a, const Item& b) { return a.info.RectFull.Min.x < b.info.RectFull.Min.x; });
            row = end;
        }
        return items;
    }
    const Item* FindByText(const std::vector<Item>& items, const std::string& text) const {
        for (const Item& item : items)
            if (text == item.label) return &item;
        for (const Item& item : items)
            if (Lower(Visible(item.label)) == Lower(text) || Lower(item.text) == Lower(text)) return &item;
        return nullptr;
    }
    static std::string Known(const std::vector<Item>& items) {
        std::string known;
        for (const Item& item : items)
            if (const std::string name = Visible(item.label).empty() ? item.text : Visible(item.label); !name.empty()) known += (known.empty() ? "" : ", ") + name;
        return known;
    }
    json Describe(const Item& item, const std::string& parentPath, ImGuiID parentId) const {
        const auto flags = item.info.StatusFlags;
        json out{{"id", IdText(item.info.ID)}, {"rect", Rect(item.info.RectFull)}};
        if (!item.label.empty()) out["label"] = item.label;
        if (!item.text.empty() && item.text != Visible(item.label)) out["text"] = item.text;
        if (!item.caption.empty()) out["caption"] = item.caption;
        out["kind"] = flags & ImGuiItemStatusFlags_Inputable ? "input" : flags & ImGuiItemStatusFlags_Checkable ? "check" : flags & ImGuiItemStatusFlags_Openable ? "open" : "item";
        if (flags & ImGuiItemStatusFlags_Checkable) out["checked"] = (flags & ImGuiItemStatusFlags_Checked) != 0;
        if (flags & ImGuiItemStatusFlags_Openable) out["opened"] = (flags & ImGuiItemStatusFlags_Opened) != 0;
        if (item.info.ItemFlags & ImGuiItemFlags_Disabled) out["enabled"] = false;
        if (item.info.RectClipped.GetWidth() <= 0 || item.info.RectClipped.GetHeight() <= 0) out["visible"] = false;
        if (item.info.ParentID == parentId && !item.label.empty())
            if (const std::string path = parentPath + "/" + Escaped(item.label); ctx->GetID(path.c_str()) == item.info.ID) out["path"] = path;
        return out;
    }

    // ---- requests
    struct Handler { json (Session::*run)(const json&); bool acts; }; // acts = report what changed
    static const std::map<std::string, Handler>& Handlers() {
        static const std::map<std::string, Handler> handlers{
            {"windows", {&Session::ListWindows, false}}, {"items", {&Session::Items, false}},     {"text", {&Session::ReadText, false}},
            {"click", {&Session::Click, true}},          {"set", {&Session::Set, true}},          {"hover", {&Session::Hover, true}},
            {"type", {&Session::Type, true}},            {"key", {&Session::Key, true}},          {"menu", {&Session::Menu, true}},
            {"drag", {&Session::Drag, true}},            {"scroll", {&Session::Scroll, true}},    {"focus", {&Session::Focus, true}},
            {"close", {&Session::Close, true}},          {"wait", {&Session::Wait, true}},        {"screenshot", {&Session::Screenshot, false}},
            {"commands", {&Session::Commands, false}},   {"run", {&Session::RunCommand, true}},   {"hello", {&Session::Hello, false}},
            {"quit", {&Session::Quit, false}}};
        return handlers;
    }
    json ListWindows(const json&) {
        json out = json::array();
        const ImGuiWindow* focus = Root(ctx->UiContext->NavWindow);
        for (const ImGuiWindow* window : Windows()) {
            json one{{"name", window->Name}, {"id", IdText(window->ID)}, {"rect", Rect(window->Rect())}};
            if (window == focus) one["focused"] = true;
            if (window->Hidden) one["hidden"] = true; // e.g. a dock tab that is not in front
            if (window->Flags & ImGuiWindowFlags_Modal) one["modal"] = true;
            else if (window->Flags & ImGuiWindowFlags_Popup) one["popup"] = true;
            out.push_back(std::move(one));
        }
        return out;
    }
    static void NeedShown(const ImGuiWindow& window) {
        if (window.Hidden) throw RequestError("failed", "The window is hidden (a tab in the background?), use focus first: " + Title(window));
    }
    json Items(const json& request) {
        const std::string ref = request.at("ref");
        const std::size_t slash = ref.starts_with("//") ? ref.find('/', 2) : std::string::npos;
        const int depth = request.value("depth", 99);
        ImGuiWindow* window = nullptr;
        ImGuiID parent = 0;
        std::string path;
        if (ref.starts_with("//") && slash == std::string::npos) {
            window = &FindWindow(ref.substr(2));
            parent = window->ID;
            path = "//" + Escaped(window->Name);
        } else {
            const Ref item = ReadRef(request);
            const ImGuiTestItemInfo info = Require(item);
            window = Root(info.Window);
            parent = info.ID;
            path = item.path;
        }
        NeedShown(*window);
        json out = json::array();
        for (const Item& item : Gather(*window, parent, depth)) out.push_back(Describe(item, path, parent));
        return out;
    }
    json ReadText(const json& request) {
        const auto lines = [&](const ImGuiWindow& window) { return TextLines(Text(window), Origin().x, Origin().y); };
        if (request.contains("window")) {
            const ImGuiWindow& window = FindWindow(request["window"]);
            NeedShown(window);
            return lines(window);
        }
        json out = json::object();
        for (const ImGuiWindow* window : Windows())
            if (!window->Hidden)
                if (auto text = lines(*window); !text.empty()) out[window->Name] = std::move(text);
        return out;
    }
    ImVec2 Position(const json& at) const { return ImVec2(Origin().x + at.at("x").get<float>(), Origin().y + at.at("y").get<float>()); }
    void MoveMouse(const json& at) {
        if (at.contains("ref")) {
            Aim(Require(ReadRef(at)).ID);
        } else ctx->MouseMoveToPos(Position(at));
    }
    static int Button(const json& request) {
        const std::string name = request.value("button", "left");
        return name == "left" ? 0 : name == "right" ? 1 : name == "middle" ? 2 : throw RequestError("bad_request", "button is left, right or middle");
    }
    json Click(const json& request) {
        const int button = Button(request);
        MoveMouse(request);
        if (request.value("double", false)) ctx->MouseDoubleClick(button);
        else ctx->MouseClick(button);
        return nullptr;
    }
    json Hover(const json& request) { // tooltips: what an icon means, the value of a point
        MoveMouse(request);
        const ImGuiStyle& style = ctx->UiContext->Style;
        const float wait_s = style.HoverStationaryDelay + style.HoverDelayNormal, frame_s = std::max(ctx->UiContext->IO.DeltaTime, 0.001f);
        ctx->Yield(2 + int(wait_s / frame_s));
        return nullptr;
    }
    json Set(const json& request) {
        const ImGuiTestItemInfo info = Require(ReadRef(request));
        const json& value = request.at("value");
        if (info.StatusFlags & ImGuiItemStatusFlags_Checkable) {
            const bool on = value.get<bool>();
            if (((info.StatusFlags & ImGuiItemStatusFlags_Checked) != 0) != on) ClickItem(info.ID);
        } else if (value.is_boolean() && (info.StatusFlags & ImGuiItemStatusFlags_Openable)) {
            SetOpen(info.ID, value.get<bool>());
        } else if (info.StatusFlags & ImGuiItemStatusFlags_Inputable) {
            Aim(info.ID);
            ctx->KeyDown(ImGuiMod_Ctrl); // Ctrl+click edits a slider as text and activates every other field
            ctx->MouseClick();
            ctx->KeyUp(ImGuiMod_Ctrl);
            ctx->KeyCharsReplace((value.is_string() ? value.get<std::string>() : value.dump()).c_str());
            if (request.value("enter", true)) ctx->KeyPress(ImGuiKey_Enter);
        } else Choose(info.ID, value.get<std::string>());
        ctx->Yield(2);
        ImGuiWindow* window = Root(info.Window);
        if (ctx->IsError() || !window->Active) return nullptr;
        for (const Item& item : Gather(*window, window->ID, 99))
            if (item.info.ID == info.ID) return Describe(item, {}, 0); // the program may round, limit or refuse the value
        return nullptr;
    }
    void Choose(ImGuiID list, const std::string& option) {
        const int popups = ctx->UiContext->OpenPopupStack.Size;
        ClickItem(list);
        ctx->Yield(2);
        if (ctx->UiContext->OpenPopupStack.Size <= popups) throw RequestError("failed", "Not a check box, a value field or a list");
        ImGuiWindow* popup = ctx->UiContext->OpenPopupStack.back().Window;
        const auto items = popup ? Gather(*popup, popup->ID, 99) : std::vector<Item>();
        if (const Item* item = FindByText(items, option)) ClickItem(item->info.ID);
        else {
            ClosePopups(popups);
            throw RequestError("not_found", "No option '" + option + "'. Options: " + Known(items));
        }
    }
    json Type(const json& request) {
        ctx->KeyChars(request.at("text").get<std::string>().c_str());
        return nullptr;
    }
    json Key(const json& request) {
        const std::string chord = request.at("chord");
        const ImGuiKeyChord keys = ParseChord(chord);
        bool handled = false;
        if (options.pressChord) OnMain([&] { handled = options.pressChord(chord); });
        if (!handled) ctx->KeyPress(keys, std::clamp(request.value("count", 1), 1, 100));
        return {{"shortcut", handled}};
    }
    void ClosePopups(int level) {
        if (ctx->UiContext->OpenPopupStack.Size > level) ImGui::ClosePopupToLevel(level, true);
        ctx->Yield(2);
    }
    json Menu(const json& request) {
        const int popups = ctx->UiContext->OpenPopupStack.Size;
        try { ChooseMenu(request); }
        catch (const RequestError&) {
            ClosePopups(popups);
            throw;
        }
        return nullptr;
    }
    void ChooseMenu(const json& request) { // by visible names, so icons and ##ids do not matter
        ImGuiWindow* window = &FindWindow(request.value("window", "##MainMenuBar"));
        const std::vector<std::string> path = request.at("path");
        for (std::size_t depth = 0; depth < path.size(); ++depth) {
            const auto items = Gather(*window, window->ID, 99);
            const Item* item = FindByText(items, path[depth]);
            if (!item) throw RequestError("not_found", "No menu item '" + path[depth] + "'. There are: " + Known(items));
            const bool opened = item->info.StatusFlags & ImGuiItemStatusFlags_Opened;
            if (!opened) ClickItem(item->info.ID);
            if (ctx->IsError() || depth + 1 == path.size()) break;
            ctx->Yield(2);
            const auto& popups = ctx->UiContext->OpenPopupStack;
            if (popups.empty() || !popups.back().Window || popups.back().Window == window) throw RequestError("failed", "Not a menu: " + path[depth]);
            window = popups.back().Window;
        }
    }
    json Drag(const json& request) {
        const int button = Button(request);
        MoveMouse(request.at("from"));
        const ImVec2 start = ctx->Inputs->MousePosValue;
        ctx->MouseDown(button);
        ctx->MouseLiftDragThreshold(button);
        const json& to = request.at("to");
        ImVec2 end;
        if (to.contains("ref")) end = Require(ReadRef(to)).RectClipped.GetCenter();
        else if (to.contains("dx")) end = start + ImVec2(to.at("dx").get<float>(), to.at("dy").get<float>());
        else end = Position(to);
        for (int step = 1; step <= 8; ++step) ctx->MouseMoveToPos(start + (end - start) * (float(step) / 8)); // live previews get their updates
        ctx->MouseUp(button);
        return nullptr;
    }
    json Scroll(const json& request) {
        MoveMouse(request);
        ctx->MouseWheel(ImVec2(request.value("x_amount", 0.0f), request.value("amount", 0.0f)));
        return nullptr;
    }
    json Focus(const json& request) {
        ctx->WindowFocus(FindWindow(request.at("window")).ID);
        return nullptr;
    }
    json Close(const json& request) {
        const ImGuiWindow& window = FindWindow(request.at("window"));
        const bool closes = window.DockIsActive || ctx->ItemInfo(ImHashStr("#CLOSE", 0, window.ID), ImGuiTestOpFlags_NoError).ID;
        if (!closes) throw RequestError("failed", "The window has no close button of ImGui; click its own button, or focus it and run a command such as window.close");
        ctx->WindowClose(window.ID);
        return nullptr;
    }
    json Wait(const json& request) {
        const auto deadline = Clock::now() + std::chrono::duration<double>(std::clamp(request.value("timeout_s", 30.0), 0.0, 600.0));
        const auto quiet = std::chrono::milliseconds(300); // delayed recalculation starts within this time
        const auto patience = std::chrono::seconds(3);     // no jobs, but some text (a clock, a frame rate) never stands still
        const std::string wanted = request.value("text", ""), gone = request.value("gone", "");
        auto lastJob = Clock::now(), lastChange = lastJob;
        Snapshot last;
        for (std::size_t jobs = 0;;) {
            ctx->RunningTime = 0;
            if (options.runningJobs) OnMain([&] { jobs = options.runningJobs(); });
            else ctx->Yield();
            Snapshot now = Take();
            const auto shown = [&](const std::string& text) {
                return std::ranges::any_of(now.windows, [&](const auto& window) { return std::ranges::any_of(window.second.lines, [&](const std::string& line) { return line.find(text) != std::string::npos; }); });
            };
            if (!wanted.empty() || !gone.empty()) {
                if ((wanted.empty() || shown(wanted)) && (gone.empty() || !shown(gone))) return {{"jobs", jobs}};
            } else {
                const auto same = [](const auto& a, const auto& b) { return a.first == b.first && a.second.lines == b.second.lines; };
                if (jobs) lastJob = Clock::now();
                if (!std::ranges::equal(now.windows, last.windows, same)) lastChange = Clock::now();
                if (Clock::now() - std::max(lastJob, lastChange) >= quiet) return {{"jobs", 0}};
                if (Clock::now() - lastJob >= patience) return {{"jobs", 0}, {"text_still_changes", true}};
            }
            if (Clock::now() > deadline) throw RequestError("timeout", "Still waiting, running jobs: " + std::to_string(jobs));
            last = std::move(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    json Screenshot(const json& request) {
        const std::filesystem::path file = options.output / std::filesystem::path(request.at("file").get<std::string>()).filename().replace_extension(".png");
        const std::string name = file.string();
        ctx->CaptureReset();
        ImGuiCaptureArgs& args = *ctx->CaptureArgs;
        if (name.size() >= sizeof args.InOutputFile) throw RequestError("bad_request", "File name too long: " + name);
        ImStrncpy(args.InOutputFile, name.c_str(), sizeof args.InOutputFile);
        const ImGuiViewport& frame = *ImGui::GetMainViewport();
        args.InCaptureRect = ImRect(frame.Pos, frame.Pos + frame.Size);
        if (request.contains("window")) args.InCaptureRect.ClipWith(FindWindow(request["window"]).Rect());
        args.InPadding = 0;
        if (!ctx->CaptureScreenshot(ImGuiCaptureFlags_Instant | ImGuiCaptureFlags_HideMouseCursor) || !std::filesystem::exists(file)) throw RequestError("failed", "Nothing was written to " + name);
        return {{"file", name}};
    }
    std::vector<Command> ApplicationCommands() {
        std::vector<Command> commands;
        if (options.commands) OnMain([&] { commands = options.commands(); });
        return commands;
    }
    json Commands(const json&) {
        json out = json::array();
        for (const Command& command : ApplicationCommands()) {
            json one{{"name", command.name}, {"description", command.description}};
            if (!command.parameters.empty()) one["parameters"] = command.parameters;
            out.push_back(std::move(one));
        }
        return out;
    }
    json RunCommand(const json& request) {
        const std::string name = request.at("name");
        for (const Command& command : ApplicationCommands()) {
            if (command.name != name) continue;
            json result;
            OnMain([&] { result = command.run(request.value("arguments", json::object())); });
            return result;
        }
        throw RequestError("not_found", "No command " + name);
    }
    json Hello(const json&) { return {{"protocol", 1}, {"pid", _getpid()}, {"frame", ctx->UiContext->FrameCount}}; }
    json Quit(const json&) {
        quit = true;
        return nullptr;
    }
};
}
ImGuiTest* Register(ImGuiTestEngine* engine, Options options) {
    const auto session = std::make_shared<Session>(std::move(options));
    ImGuiTest* test = IM_REGISTER_TEST(engine, "Remote", "Session");
    ImGuiContextHook hook;
    hook.Type = ImGuiContextHookType_NewFramePre;
    hook.UserData = session.get();
    hook.Callback = [](ImGuiContext*, ImGuiContextHook* self) { static_cast<Session*>(self->UserData)->BeforeFrame(); };
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &hook); // the test keeps the session alive as long as the engine lives
    ImGuiTestEngineIO& io = ImGuiTestEngine_GetIO(engine);
    session->coroutines = *io.CoroutineFuncs;
    yieldFrame = std::exchange(session->coroutines.YieldFunc, YieldOrTimeout);
    io.CoroutineFuncs = &session->coroutines;
    test->TestFunc = [session](ImGuiTestContext* ctx) { session->Loop(ctx); };
    return test;
}
}
