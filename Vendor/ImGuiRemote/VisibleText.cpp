#include "VisibleText.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
namespace ImGuiRemote {
namespace {
struct GlyphInfo { const ImFontGlyph* glyph; float space, height; };
using GlyphMap = std::unordered_map<ImU64, GlyphInfo>;
ImU64 Key(float u, float v) {
    ImU32 a, b;
    std::memcpy(&a, &u, sizeof a);
    std::memcpy(&b, &v, sizeof b);
    return ImU64(a) << 32 | b;
}
struct Glyphs { GlyphMap byTopLeft, byBottomRight; }; // two corners: a glyph cut by the clip rectangle keeps one of them
Glyphs BakedGlyphs(ImFontAtlas& atlas) {
    Glyphs result;
    if (!atlas.Builder) return result;
    for (int i = 0; i < atlas.Builder->BakedPool.Size; ++i) {
        ImFontBaked& baked = atlas.Builder->BakedPool[i];
        if (baked.WantDestroy) continue;
        const float space = std::size_t(' ') < std::size_t(baked.IndexAdvanceX.Size) && baked.IndexAdvanceX[' '] > 0 ? baked.IndexAdvanceX[' '] : baked.Size * 0.25f;
        for (const ImFontGlyph& glyph : baked.Glyphs) {
            if (!glyph.Visible) continue;
            const GlyphInfo info{&glyph, space, baked.Size};
            result.byTopLeft.emplace(Key(glyph.U0, glyph.V0), info);
            result.byBottomRight.emplace(Key(glyph.U1, glyph.V1), info);
        }
    }
    return result;
}
bool PrivateUse(unsigned int c) { return (c >= 0xE000 && c <= 0xF8FF) || c >= 0xF0000; } // icon fonts
void Append(std::string& text, unsigned int c) {
    char utf8[5];
    text.append(utf8, std::size_t(ImTextCharToUtf8(utf8, c)));
}
struct Pen { float along = 0, across = 0; bool open = false, rotated = false; };
struct Reader {
    const ImFontAtlas& atlas;
    const Glyphs glyphs;
    const CallbackDrawings& drawnByCallback;
    std::vector<TextRun> runs;
    int group = 0;
    bool complete = true;
    void Read(const ImDrawList& list, ImVec2 origin, const ImRect& visible);
};
void Reader::Read(const ImDrawList& list, ImVec2 origin, const ImRect& visible) {
    Pen pen;
    for (const ImDrawCmd& command : list.CmdBuffer) {
        ImRect clip(command.ClipRect);
        clip.Translate(origin);
        clip.ClipWith(visible);
        if (command.UserCallback) {
            if (const CallbackDrawing shown = drawnByCallback ? drawnByCallback(command) : CallbackDrawing(); shown.list) Read(*shown.list, ImVec2(shown.x, shown.y), clip);
            continue;
        }
        if (command.ElemCount == 0) continue;
        const ImTextureData* texture = command.TexRef._TexData;
        if (texture && texture->WantDestroyNextFrame) complete = false; // drawn before the atlas moved to a new texture
        if (!(command.TexRef == atlas.TexRef)) continue;
        const ImDrawVert* vertices = list.VtxBuffer.Data + command.VtxOffset;
        const ImDrawIdx* index = list.IdxBuffer.Data + command.IdxOffset;
        for (unsigned int i = 0; i + 6 <= command.ElemCount;) {
            const ImDrawIdx* q = index + i;
            const bool quad = q[1] == q[0] + 1 && q[2] == q[0] + 2 && q[3] == q[0] && q[4] == q[2] && q[5] == q[0] + 3;
            ImDrawVert a = vertices[q[0]], b = vertices[q[1]], c = vertices[q[2]];
            for (ImDrawVert* corner : {&a, &b, &c}) corner->pos = ImVec2(corner->pos.x + origin.x, corner->pos.y + origin.y);
            if (!quad || a.uv.x == c.uv.x || a.uv.y == c.uv.y) { i += 3; continue; } // plain shapes use one white pixel
            i += 6;
            const auto first = glyphs.byTopLeft.find(Key(a.uv.x, a.uv.y));
            const auto last = first == glyphs.byTopLeft.end() ? glyphs.byBottomRight.find(Key(c.uv.x, c.uv.y)) : glyphs.byBottomRight.end();
            const bool fromStart = first != glyphs.byTopLeft.end();
            if (!fromStart && last == glyphs.byBottomRight.end()) continue; // cut on both sides, or an anti-aliased line
            const GlyphInfo& info = fromStart ? first->second : last->second;
            const ImFontGlyph& glyph = *info.glyph;
            if (PrivateUse(glyph.Codepoint)) { pen.open = false; continue; }
            const ImVec2 low(std::min(a.pos.x, c.pos.x), std::min(a.pos.y, c.pos.y)), high(std::max(a.pos.x, c.pos.x), std::max(a.pos.y, c.pos.y));
            const ImVec2 centre((low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f);
            if (!clip.Contains(centre)) { pen.open = false; continue; }
            const bool rotated = std::fabs(b.pos.x - a.pos.x) < std::fabs(b.pos.y - a.pos.y); // axis titles of plots, read upwards
            const auto along = [&](const ImVec2& p) { return rotated ? -p.y : p.x; };
            const auto across = [&](const ImVec2& p) { return rotated ? p.x : p.y; };
            const float scale = (along(c.pos) - along(a.pos)) / (c.uv.x - a.uv.x) * (glyph.U1 - glyph.U0) / (glyph.X1 - glyph.X0);
            const float start = fromStart ? along(a.pos) - glyph.X0 * scale : along(c.pos) - glyph.X1 * scale;
            const float line = fromStart ? across(a.pos) - glyph.Y0 * scale : across(c.pos) - glyph.Y1 * scale;
            // Spaces draw nothing: a gap of a whole number of them continues the run. Text placed glyph by glyph (kerning, plots) is less regular.
            const float gap = start - pen.along, spaces = std::round(gap / (info.space * scale));
            const bool continues = pen.open && pen.rotated == rotated && std::fabs(line - pen.across) < 0.5f && spaces >= 0 && spaces <= 3 &&
                                   std::fabs(gap - spaces * info.space * scale) < (spaces <= 1 ? std::max(0.3f, 0.1f * info.height * scale) : 0.3f);
            const float end = line + info.height * scale;
            if (!continues) runs.push_back({rotated ? line : low.x, rotated ? low.y : line, rotated ? end : high.x, rotated ? high.y : end, {}, group});
            else runs.back().text.append(std::size_t(spaces), ' ');
            TextRun& run = runs.back();
            Append(run.text, glyph.Codepoint);
            if (rotated) run.top = std::min(run.top, low.y);
            else run.right = std::max(run.right, high.x);
            pen = {start + glyph.AdvanceX * scale, line, true, rotated};
        }
    }
}
bool SameRow(const TextRun& a, const TextRun& b) {
    return a.group == b.group && std::fabs(a.top + a.bottom - b.top - b.bottom) < std::min(a.bottom - a.top, b.bottom - b.top);
}
}
const ImGuiWindow* OwnerWindow(const ImGuiWindow* part) {
    while ((part->Flags & ImGuiWindowFlags_ChildWindow) && !(part->Flags & ImGuiWindowFlags_ChildMenu) && !part->DockIsActive && part->ParentWindow) part = part->ParentWindow;
    return part;
}
std::vector<TextRun> VisibleText(const ImGuiWindow& window, const CallbackDrawings& drawnByCallback, bool* complete) {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    Reader reader{*g.IO.Fonts, BakedGlyphs(*g.IO.Fonts), drawnByCallback};
    std::vector<TextRun>& runs = reader.runs;
    for (const ImGuiWindow* part : g.Windows) {
        if (!part->Active || part->Hidden || OwnerWindow(part) != &window) continue;
        const auto begin = std::ptrdiff_t(runs.size());
        reader.Read(*part->DrawList, ImVec2(0, 0), ImRect(-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX));
        ++reader.group;
        std::stable_sort(runs.begin() + begin, runs.end(), [](const TextRun& a, const TextRun& b) { return a.top < b.top; });
        for (auto row = runs.begin() + begin; row != runs.end();) {
            const auto end = std::find_if(row, runs.end(), [&](const TextRun& run) { return !SameRow(*row, run); });
            std::stable_sort(row, end, [](const TextRun& a, const TextRun& b) { return a.left < b.left; });
            row = end;
        }
    }
    if (complete) *complete = reader.complete;
    return runs;
}
std::vector<std::string> TextLines(const std::vector<TextRun>& runs, float originX, float originY) {
    std::vector<std::string> lines;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        if (i && SameRow(runs[i - 1], runs[i]) && runs[i].left >= runs[i - 1].left) lines.back() += "  " + runs[i].text;
        else lines.push_back(std::to_string(int(runs[i].left - originX)) + "," + std::to_string(int(runs[i].top - originY)) + " " + runs[i].text);
    }
    return lines;
}
}
