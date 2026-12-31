#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "sdk.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_opengl2.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// ---------- Хук wglSwapBuffers (32-bit JMP) ----------
using SwapFn = BOOL(WINAPI*)(HDC);
static SwapFn g_origSwap = nullptr;
static BYTE*  g_tramp = nullptr;
static bool   g_imguiReady = false;
static bool   g_inFrame = false;
static HWND   g_hwnd = nullptr;

// ---------- IAT-хуки курсора ----------
using SetCursorPosFn = BOOL(WINAPI*)(int, int);
using GetCursorPosFn = BOOL(WINAPI*)(LPPOINT);
using ClipCursorFn   = BOOL(WINAPI*)(const RECT*);

static SetCursorPosFn g_origSetCursorPos = nullptr;
static GetCursorPosFn g_origGetCursorPos = nullptr;
static ClipCursorFn   g_origClipCursor   = nullptr;

struct IatPatch { void** slot; void* orig; };
static IatPatch g_patches[16];
static int g_patchCount = 0;

static void AddPatch(void** slot, void* orig) {
    if (g_patchCount < 16) {
        g_patches[g_patchCount].slot = slot;
        g_patches[g_patchCount].orig = orig;
        ++g_patchCount;
    }
}

static void RestorePatches() {
    for (int i = 0; i < g_patchCount; ++i) {
        DWORD old;
        VirtualProtect(g_patches[i].slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
        *g_patches[i].slot = g_patches[i].orig;
        VirtualProtect(g_patches[i].slot, sizeof(void*), old, &old);
    }
    g_patchCount = 0;
}

static bool HookIAT(HMODULE mod, const char* name, void* hook, void** origOut) {
    if (!mod) return false;
    auto base = reinterpret_cast<uint8_t*>(mod);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;

    auto desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; desc->Name; ++desc) {
        auto thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(
            base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
        auto iat = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + desc->FirstThunk);
        for (; thunk->u1.AddressOfData; ++thunk, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL32(thunk->u1.Ordinal)) continue;
            auto byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunk->u1.AddressOfData);
            if (strcmp(reinterpret_cast<const char*>(byName->Name), name) == 0) {
                DWORD old;
                VirtualProtect(&iat->u1.Function, sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
                void* orig = reinterpret_cast<void*>(iat->u1.Function);
                if (origOut && !*origOut) *origOut = orig;
                AddPatch(reinterpret_cast<void**>(&iat->u1.Function), orig);
                iat->u1.Function = reinterpret_cast<DWORD>(hook);
                VirtualProtect(&iat->u1.Function, sizeof(void*), old, &old);
                return true;
            }
        }
    }
    return false;
}

static BOOL WINAPI Hooked_SetCursorPos(int X, int Y) {
    if (g_Cfg.menuOpen) return TRUE;
    return g_origSetCursorPos ? g_origSetCursorPos(X, Y) : FALSE;
}
static BOOL WINAPI Hooked_GetCursorPos(LPPOINT p) {
    if (g_Cfg.menuOpen) {
        if (p) { p->x = 0; p->y = 0; }
        return TRUE;
    }
    return g_origGetCursorPos ? g_origGetCursorPos(p) : FALSE;
}
static BOOL WINAPI Hooked_ClipCursor(const RECT* r) {
    if (g_Cfg.menuOpen) return TRUE;
    return g_origClipCursor ? g_origClipCursor(r) : FALSE;
}

// ---------- ESP / Movement заготовки ----------
void RenderESP_OpenGL() {
    if (!g_Cfg.visuals.esp || !g_Cfg.menuOpen) return;
    // Здесь позже: чтение сущностей и W2S + отрисовка через ImGui::GetBackgroundDrawList()
}

void TickMovement() {
    if (!g_Cfg.movement.bhop) return;
    // Здесь позже: хук CreateMove / HUD_PlayerMove
}

// ---------- Кадр ImGui ----------
static void RenderFrame() {
    if (g_inFrame) return;

    if (!g_imguiReady) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;

        ImGuiStyle& s = ImGui::GetStyle();
        s.WindowRounding = 0.0f;
        s.FrameRounding = 4.0f;
        s.WindowBorderSize = 0.0f;

        g_hwnd = FindWindowA("Valve001", nullptr);
        if (!g_hwnd) g_hwnd = GetForegroundWindow();

        ImGui_ImplWin32_Init(g_hwnd);
        ImGui_ImplOpenGL2_Init();
        g_imguiReady = true;
    }

    g_inFrame = true;

    ImGui_ImplOpenGL2_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    // Переключение меню
    static bool prevKey = false;
    bool nowKey = (GetAsyncKeyState(g_Cfg.menuKey) & 0x8000) != 0;
    if (nowKey && !prevKey) {
        g_Cfg.menuOpen = !g_Cfg.menuOpen;
        ShowCursor(g_Cfg.menuOpen ? TRUE : FALSE);
    }
    prevKey = nowKey;

    TickMovement();

    // Отрисовка ESP поверх игры
    if (!g_Cfg.menuOpen && g_Cfg.visuals.esp) {
        RenderESP_OpenGL();
    }

    RenderCustomGUI();

    ImGui::Render();

    // Сохраняем состояние GL
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    GLint bs, bd;
    glGetIntegerv(GL_BLEND_SRC, &bs);
    glGetIntegerv(GL_BLEND_DST, &bd);
    GLboolean be = glIsEnabled(GL_BLEND);
    GLboolean de = glIsEnabled(GL_DEPTH_TEST);

    glViewport(0, 0, (int)ImGui::GetIO().DisplaySize.x, (int)ImGui::GetIO().DisplaySize.y);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);

    ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());

    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glBlendFunc(bs, bd);
    if (!be) glDisable(GL_BLEND);
    if (de) glEnable(GL_DEPTH_TEST);

    g_inFrame = false;
}

static BOOL WINAPI Hooked_wglSwapBuffers(HDC hdc) {
    RenderFrame();
    return g_origSwap(hdc);
}

// ---------- Установка хука ----------
static bool InstallHook() {
    HMODULE hGL = GetModuleHandleA("opengl32.dll");
    if (!hGL) return false;

    auto target = (BYTE*)GetProcAddress(hGL, "wglSwapBuffers");
    if (!target) return false;

    g_tramp = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_tramp) return false;

    DWORD old;
    VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy(g_tramp, target, 5);

    uintptr_t backAddr = (uintptr_t)(target + 5);
    intptr_t relBack = (intptr_t)(backAddr - (uintptr_t)(g_tramp + 5 + 5));
    g_tramp[5] = 0xE9;
    *(int32_t*)(g_tramp + 6) = (int32_t)relBack;

    g_origSwap = (SwapFn)g_tramp;

    intptr_t relHook = (intptr_t)((BYTE*)&Hooked_wglSwapBuffers - (target + 5));
    target[0] = 0xE9;
    *(int32_t*)(target + 1) = (int32_t)relHook;
    VirtualProtect(target, 5, old, &old);

    // IAT-хуки курсора
    HMODULE hExe = GetModuleHandleA(nullptr);
    HookIAT(hExe, "SetCursorPos", (void*)Hooked_SetCursorPos, (void**)&g_origSetCursorPos);
    HookIAT(hExe, "GetCursorPos", (void*)Hooked_GetCursorPos, (void**)&g_origGetCursorPos);
    HookIAT(hExe, "ClipCursor",   (void*)Hooked_ClipCursor,   (void**)&g_origClipCursor);

    return true;
}

// ---------- Выгрузка ----------
static DWORD WINAPI UnloadThread(LPVOID) {
    Sleep(150);

    HMODULE hGL = GetModuleHandleA("opengl32.dll");
    if (hGL && g_origSwap && g_tramp) {
        auto target = (BYTE*)GetProcAddress(hGL, "wglSwapBuffers");
        if (target) {
            DWORD old;
            VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old);
            memcpy(target, g_tramp, 5);
            VirtualProtect(target, 5, old, &old);
        }
        VirtualFree(g_tramp, 0, MEM_RELEASE);
        g_tramp = nullptr;
    }

    RestorePatches();

    if (g_imguiReady) {
        ImGui_ImplOpenGL2_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        g_imguiReady = false;
    }

    FreeLibraryAndExitThread(g_hModule, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hModule = hMod;
        DisableThreadLibraryCalls(hMod);

        HANDLE th = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            Sleep(500);
            InstallHook();
            if (g_UnloadRequested) {
                CreateThread(nullptr, 0, UnloadThread, nullptr, 0, nullptr);
            }
            return 0;
        }, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    }
    return TRUE;
}