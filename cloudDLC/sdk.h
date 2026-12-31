#pragma once
#include <windows.h>
#include <cstdint>

// =====================  ŒÕ‘»√ =====================
struct CheatConfig {
    int   menuKey = VK_INSERT;
    bool  menuOpen = true;

    // COMBAT
    struct {
        bool  aimbot = false;
        int   aimKey = VK_XBUTTON2;
        float fov = 90.0f;
        float smooth = 8.0f;
        bool  rcs = false;
        float rcsStrength = 1.0f;
        bool  trigger = false;
        int   triggerDelay = 35;
    } combat;

    // MOVEMENT
    struct {
        bool  bhop = false;
        bool  autoStrafe = false;
        float strafeSpeed = 1.0f;
        bool  edgeJump = false;
        bool  jumpBug = false;
        bool  fastLadder = false;
        bool  kzMode = false;
    } movement;

    // MISC
    struct {
        bool  autoDefuse = false;
        bool  jumpStats = false;
        bool  fakeLag = false;
        int   fakeLagMs = 100;
        bool  watermark = true;
        bool  thirdPerson = false;
        int   tpKey = VK_F5;
    } misc;

    // VISUALS
    struct {
        bool  esp = true;
        bool  box = true;
        bool  name = true;
        bool  health = true;
        bool  distance = true;
        bool  snaplines = false;
        float espColor[4] = { 0.42f, 0.36f, 0.90f, 1.0f };
        bool  nightMode = false;
        float brightness = 0.5f;
        bool  noFlash = false;
        bool  chams = false;
    } visuals;

    // CONFIG / SETTINGS
    int  activeProfile = 0;
    int  themeIndex = 0;
    bool russian = true;
};

extern CheatConfig g_Cfg;
extern HMODULE g_hModule;
extern bool g_UnloadRequested;

void RenderCustomGUI();
void RequestUnload();
void RenderESP_OpenGL();
void TickMovement();