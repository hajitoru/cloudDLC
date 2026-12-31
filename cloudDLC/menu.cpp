#include "sdk.h"
#include "imgui.h"
#include <cstdio>
#include <cmath>

CheatConfig g_Cfg;
HMODULE     g_hModule = nullptr;
bool        g_UnloadRequested = false;

namespace theme {
    const ImU32 bgWin     = IM_COL32(14, 16, 22, 245);
    const ImU32 bgSide    = IM_COL32(20, 23, 31, 255);
    const ImU32 bgCont    = IM_COL32(24, 28, 38, 255);
    const ImU32 bgGroup   = IM_COL32(30, 35, 47, 255);
    const ImU32 accent    = IM_COL32(108, 92, 231, 255);
    const ImU32 accentHov = IM_COL32(128, 112, 251, 255);
    const ImU32 red       = IM_COL32(231, 76, 60, 255);
    const ImU32 redHov    = IM_COL32(245, 96, 80, 255);
    const ImU32 text      = IM_COL32(235, 238, 245, 255);
    const ImU32 textDim   = IM_COL32(140, 148, 165, 255);
}

static bool Toggle(const char* label, bool* v) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    if (w->SkipItems) return false;
    ImGuiContext& g = *GImGui;
    const ImGuiID id = w->GetID(label);
    const ImVec2 ls = ImGui::CalcTextSize(label, nullptr, true);

    const float h = 20.0f, sw = 38.0f, sp = 10.0f;
    ImVec2 pos = w->DC.CursorPos;
    ImRect bb(pos, pos + ImVec2(sw + sp + ls.x, h));
    ImGui::ItemSize(bb, 4.0f);
    if (!ImGui::ItemAdd(bb, id)) return false;

    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
    if (pressed) *v = !(*v);

    ImDrawList* dl = w->DrawList;
    dl->AddRectFilled(pos, pos + ImVec2(sw, h), *v ? theme::accent : IM_COL32(45, 50, 65, 255), h * 0.5f);
    float cx = *v ? (pos.x + sw - h * 0.5f) : (pos.x + h * 0.5f);
    dl->AddCircleFilled(ImVec2(cx, pos.y + h * 0.5f), h * 0.38f,
                        *v ? IM_COL32(255, 255, 255, 255) : IM_COL32(160, 170, 190, 255));
    dl->AddText(ImVec2(pos.x + sw + sp, pos.y + (h - ls.y) * 0.5f), theme::text, label);
    return pressed;
}

static bool SliderF(const char* label, float* v, float mn, float mx, const char* fmt = "%.1f") {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.13f, 0.15f, 0.20f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.42f, 0.36f, 0.90f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.50f, 0.44f, 0.98f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    bool ch = ImGui::SliderFloat(label, v, mn, mx, fmt);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    return ch;
}

static bool SliderI(const char* label, int* v, int mn, int mx) {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.13f, 0.15f, 0.20f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.42f, 0.36f, 0.90f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    bool ch = ImGui::SliderInt(label, v, mn, mx);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    return ch;
}

static void BeginBox(const char* title) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.118f, 0.137f, 0.184f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginChild(title, ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysUseWindowPadding);
    ImGui::TextColored(ImVec4(0.42f, 0.36f, 0.90f, 1.0f), "%s", title);
    ImGui::Separator();
    ImGui::Spacing();
}

static void EndBox() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

static bool KeyButton(const char* label, int* key) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%s: [ %s ]", label, ImGui::GetKeyName(*key));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.19f, 0.26f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.26f, 0.35f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.42f, 0.36f, 0.90f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    bool res = ImGui::Button(buf, ImVec2(ImGui::GetContentRegionAvail().x, 24));
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    return res;
}

enum Tab { TAB_COMBAT, TAB_MOVEMENT, TAB_MISC, TAB_VISUALS, TAB_CONFIG, TAB_SETTINGS };
static int g_Tab = TAB_COMBAT;

static void TabBtn(const char* label, int idx, ImDrawList* dl, ImVec2 pos, ImVec2 size) {
    bool active = (g_Tab == idx);
    ImGui::SetCursorScreenPos(pos);
    bool pressed = ImGui::InvisibleButton(label, size);
    if (pressed) g_Tab = idx;
    bool hovered = ImGui::IsItemHovered();

    if (active) {
        dl->AddRectFilled(pos, pos + size, theme::bgCont, 6.0f);
        dl->AddRectFilled(pos, pos + ImVec2(3, size.y), theme::accent, 2.0f);
    } else if (hovered) {
        dl->AddRectFilled(pos, pos + size, IM_COL32(28, 32, 44, 180), 6.0f);
    }

    ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(pos.x + 16, pos.y + (size.y - ts.y) * 0.5f),
                active ? theme::text : theme::textDim, label);
}

void RequestUnload() {
    g_UnloadRequested = true;
}

void RenderCustomGUI() {
    if (!g_Cfg.menuOpen) return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    const float winW = 680.0f, winH = 460.0f, sideW = 160.0f;
    static ImVec2 winPos(-1, -1);
    if (winPos.x < 0) {
        winPos = ImVec2(vp->WorkPos.x + (vp->WorkSize.x - winW) * 0.5f,
                        vp->WorkPos.y + (vp->WorkSize.y - winH) * 0.5f);
    }

    static bool dragging = false;
    static ImVec2 dragOff;
    ImGuiIO& io = ImGui::GetIO();

    if (ImGui::IsMouseClicked(0) &&
        io.MousePos.x >= winPos.x && io.MousePos.x <= winPos.x + winW &&
        io.MousePos.y >= winPos.y && io.MousePos.y <= winPos.y + 42) {
        dragging = true;
        dragOff = ImVec2(io.MousePos.x - winPos.x, io.MousePos.y - winPos.y);
    }
    if (!ImGui::IsMouseDown(0)) dragging = false;
    if (dragging) winPos = ImVec2(io.MousePos.x - dragOff.x, io.MousePos.y - dragOff.y);

    // Тень и фон
    dl->AddRectFilled(ImVec2(winPos.x + 4, winPos.y + 4),
                      ImVec2(winPos.x + winW + 4, winPos.y + winH + 4), IM_COL32(0, 0, 0, 130), 10.0f);
    dl->AddRectFilled(winPos, ImVec2(winPos.x + winW, winPos.y + winH), theme::bgWin, 10.0f);
    dl->AddRect(winPos, ImVec2(winPos.x + winW, winPos.y + winH), IM_COL32(45, 50, 70, 255), 10.0f);

    // Сайдбар
    ImVec2 sbMin = winPos;
    ImVec2 sbMax = ImVec2(winPos.x + sideW, winPos.y + winH);
    dl->AddRectFilled(sbMin, sbMax, theme::bgSide, 10.0f);
    dl->AddRectFilled(sbMin, ImVec2(sbMax.x - 10, sbMax.y), theme::bgSide);
    dl->AddRectFilled(sbMin, ImVec2(sbMax.x, sbMax.y - 10), theme::bgSide);
    dl->AddLine(ImVec2(sbMax.x, sbMin.y), ImVec2(sbMax.x, sbMax.y), IM_COL32(35, 40, 55, 255));

    dl->AddText(ImVec2(sbMin.x + 18, sbMin.y + 14), theme::accent, "CS 1.6");
    dl->AddText(ImVec2(sbMin.x + 18, sbMin.y + 30), theme::textDim, "INTERNAL");

    const char* tabs[] = { "COMBAT", "MOVEMENT", "MISC", "VISUALS", "CONFIG", "SETTINGS" };
    float ty = sbMin.y + 65.0f;
    for (int i = 0; i < 6; ++i) {
        TabBtn(tabs[i], i, dl, ImVec2(sbMin.x + 10, ty), ImVec2(sideW - 20, 30));
        ty += 34.0f;
    }

    // Кнопка UNLOAD DLL внизу
    ImVec2 unloadPos = ImVec2(sbMin.x + 10, sbMax.y - 46);
    ImVec2 unloadSize = ImVec2(sideW - 20, 34);
    ImGui::SetCursorScreenPos(unloadPos);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90f, 0.30f, 0.24f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.96f, 0.38f, 0.31f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.80f, 0.22f, 0.18f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    if (ImGui::Button("UNLOAD DLL", unloadSize)) RequestUnload();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    // Контент
    ImVec2 contPos = ImVec2(winPos.x + sideW + 14, winPos.y + 54);
    ImVec2 contSize = ImVec2(winW - sideW - 28, winH - 68);

    ImGui::SetCursorScreenPos(ImVec2(winPos.x + sideW + 16, winPos.y + 14));
    ImGui::TextColored(ImVec4(0.92f, 0.93f, 0.96f, 1.0f), "%s", tabs[g_Tab]);

    ImGui::SetCursorScreenPos(contPos);
    ImGui::BeginChild("##content", contSize, false, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 8));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.93f, 0.96f, 1.0f));

    switch (g_Tab) {
    case TAB_COMBAT:
        ImGui::BeginChild("##c1", ImVec2(contSize.x * 0.5f - 6, 0), false);
        BeginBox("Aimbot");
        Toggle("Enable Aimbot", &g_Cfg.combat.aimbot);
        KeyButton("Aim Key", &g_Cfg.combat.aimKey);
        SliderF("FOV", &g_Cfg.combat.fov, 1.0f, 180.0f, "%.0f deg");
        SliderF("Smooth", &g_Cfg.combat.smooth, 1.0f, 30.0f, "%.1f");
        EndBox();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##c2", ImVec2(0, 0), false);
        BeginBox("Trigger & RCS");
        Toggle("Triggerbot", &g_Cfg.combat.trigger);
        SliderI("Trigger Delay", &g_Cfg.combat.triggerDelay, 0, 200);
        Toggle("RCS", &g_Cfg.combat.rcs);
        SliderF("RCS Strength", &g_Cfg.combat.rcsStrength, 0.0f, 2.0f, "%.2f");
        EndBox();
        ImGui::EndChild();
        break;

    case TAB_MOVEMENT:
        ImGui::BeginChild("##m1", ImVec2(contSize.x * 0.5f - 6, 0), false);
        BeginBox("Bunnyhop");
        Toggle("Bunnyhop", &g_Cfg.movement.bhop);
        Toggle("Auto Strafe", &g_Cfg.movement.autoStrafe);
        SliderF("Strafe Speed", &g_Cfg.movement.strafeSpeed, 0.1f, 2.0f, "%.1f");
        EndBox();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##m2", ImVec2(0, 0), false);
        BeginBox("Extra");
        Toggle("Edge Jump", &g_Cfg.movement.edgeJump);
        Toggle("Jump Bug", &g_Cfg.movement.jumpBug);
        Toggle("Fast Ladder", &g_Cfg.movement.fastLadder);
        Toggle("KZ Mode", &g_Cfg.movement.kzMode);
        EndBox();
        ImGui::EndChild();
        break;

    case TAB_MISC:
        ImGui::BeginChild("##x1", ImVec2(contSize.x * 0.5f - 6, 0), false);
        BeginBox("Gameplay");
        Toggle("Auto Defuse", &g_Cfg.misc.autoDefuse);
        Toggle("Jump Stats", &g_Cfg.misc.jumpStats);
        Toggle("Fake Lag", &g_Cfg.misc.fakeLag);
        SliderI("Fake Lag ms", &g_Cfg.misc.fakeLagMs, 0, 200);
        EndBox();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##x2", ImVec2(0, 0), false);
        BeginBox("Interface");
        Toggle("Watermark", &g_Cfg.misc.watermark);
        Toggle("Third Person", &g_Cfg.misc.thirdPerson);
        KeyButton("TP Key", &g_Cfg.misc.tpKey);
        EndBox();
        ImGui::EndChild();
        break;

    case TAB_VISUALS:
        ImGui::BeginChild("##v1", ImVec2(contSize.x * 0.5f - 6, 0), false);
        BeginBox("ESP");
        Toggle("Enable ESP", &g_Cfg.visuals.esp);
        Toggle("Box", &g_Cfg.visuals.box);
        Toggle("Name", &g_Cfg.visuals.name);
        Toggle("Health", &g_Cfg.visuals.health);
        Toggle("Distance", &g_Cfg.visuals.distance);
        Toggle("Snaplines", &g_Cfg.visuals.snaplines);
        ImGui::ColorEdit4("Color", g_Cfg.visuals.espColor);
        EndBox();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##v2", ImVec2(0, 0), false);
        BeginBox("World");
        Toggle("Night Mode", &g_Cfg.visuals.nightMode);
        SliderF("Brightness", &g_Cfg.visuals.brightness, 0.0f, 1.0f, "%.2f");
        Toggle("No Flash", &g_Cfg.visuals.noFlash);
        Toggle("Chams", &g_Cfg.visuals.chams);
        EndBox();
        ImGui::EndChild();
        break;

    case TAB_CONFIG:
        BeginBox("Configs");
        const char* profiles[] = { "Legit", "KZ", "HvH", "Custom" };
        ImGui::Combo("Profile", &g_Cfg.activeProfile, profiles, 4);
        if (ImGui::Button("Save", ImVec2(120, 28))) {}
        ImGui::SameLine();
        if (ImGui::Button("Load", ImVec2(120, 28))) {}
        EndBox();
        break;

    case TAB_SETTINGS:
        BeginBox("Settings");
        KeyButton("Menu Key", &g_Cfg.menuKey);
        Toggle("Russian Language", &g_Cfg.russian);
        const char* themes[] = { "Purple", "Cyan", "Red", "Green" };
        ImGui::Combo("Theme", &g_Cfg.themeIndex, themes, 4);
        EndBox();
        break;
    }

    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::EndChild();
}