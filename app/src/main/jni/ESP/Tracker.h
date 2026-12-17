#pragma once
#include <pthread.h>
#include <time.h>
#include <stdint.h>

// com.hgamesart.crimedriver. Offsets are for this game build only.
namespace Offset {
#if defined(__aarch64__) // 64 bit
    const uintptr_t CameraMain    = 0x3B85ABC; // Camera.get_main
    const uintptr_t CameraCurrent = 0x3B85AE4; // Camera.get_current (fallback, optional)
    const uintptr_t WorldToScreen = 0x3B857D4;
    const uintptr_t GetTransform  = 0x3BC443C;
    const uintptr_t GetPosition   = 0x3BD2BA4;
    const uintptr_t ScreenWidth   = 0x3B8FEF0;
    const uintptr_t ScreenHeight  = 0x3B8FF18;
    const uintptr_t EnemyUpdate   = 0x1F24A48; // App.Agents.EnemyAgent Update
    const uintptr_t EnemyDestroy  = 0x0; // App.Agents.EnemyAgent OnDestroy
#else // 32 bit: put the armeabi-v7a RVAs here
    const uintptr_t CameraMain    = 0x0;
    const uintptr_t CameraCurrent = 0x0;
    const uintptr_t WorldToScreen = 0x0;
    const uintptr_t GetTransform  = 0x0;
    const uintptr_t GetPosition   = 0x0;
    const uintptr_t ScreenWidth   = 0x0;
    const uintptr_t ScreenHeight  = 0x0;
    const uintptr_t EnemyUpdate   = 0x0; // App.Agents.EnemyAgent Update
    const uintptr_t EnemyDestroy  = 0x0; // App.Agents.EnemyAgent OnDestroy
#endif

    // false until every required offset is filled (OnDestroy is optional)
    const bool Ready = CameraMain && WorldToScreen && GetTransform && GetPosition &&
                       ScreenWidth && ScreenHeight && EnemyUpdate;
}

// Plain struct, so it is passed and returned the same way il2cpp does it
struct V3 { float x, y, z; };

struct Target {
    void *object;
    float x, feetY, headY; // Unity screen pixels, Y from bottom
    float screenW, screenH;
    long long time;
    bool visible;
};

const int MAX_TARGETS = 64;
Target targets[MAX_TARGETS];
pthread_mutex_t targetsLock = PTHREAD_MUTEX_INITIALIZER;

long long nowMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

// Call only from Unity's thread (inside the Update hook)
void trackEnemy(void *enemy) {
    static const uintptr_t base = getAbsoluteAddress("libil2cpp.so", 0);
    auto getCamera = (void *(*)(void *)) (base + Offset::CameraMain);
    auto toScreen = (V3 (*)(void *, V3, void *)) (base + Offset::WorldToScreen);
    auto getTransform = (void *(*)(void *, void *)) (base + Offset::GetTransform);
    auto getPosition = (V3 (*)(void *, void *)) (base + Offset::GetPosition);
    auto getW = (int (*)(void *)) (base + Offset::ScreenWidth);
    auto getH = (int (*)(void *)) (base + Offset::ScreenHeight);

    void *camera = getCamera(nullptr);
    // Camera.get_main can be null (no MainCamera tag), so fall back to Camera.get_current
    if (!camera && Offset::CameraCurrent) {
        auto getCurrent = (void *(*)(void *)) (base + Offset::CameraCurrent);
        camera = getCurrent(nullptr);
    }
    void *transform = getTransform(enemy, nullptr);
    if (!camera || !transform) return;

    V3 feet = getPosition(transform, nullptr);
    V3 head = feet;
    head.y += 1.8f;

    V3 a = toScreen(camera, feet, nullptr);
    V3 b = toScreen(camera, head, nullptr);
    Target t = {enemy, a.x, a.y, b.y, (float) getW(nullptr), (float) getH(nullptr),
                nowMs(), a.z > 0.5f && b.z > 0.5f};

    pthread_mutex_lock(&targetsLock);
    int slot = -1;
    for (int i = 0; i < MAX_TARGETS; i++) {
        if (targets[i].object == enemy) { slot = i; break; }
        if (slot < 0 && (!targets[i].object || t.time - targets[i].time > 1000)) slot = i;
    }
    if (slot >= 0) targets[slot] = t;
    pthread_mutex_unlock(&targetsLock);
}

void removeEnemy(void *enemy) {
    pthread_mutex_lock(&targetsLock);
    for (int i = 0; i < MAX_TARGETS; i++)
        if (targets[i].object == enemy) targets[i].object = nullptr;
    pthread_mutex_unlock(&targetsLock);
}
