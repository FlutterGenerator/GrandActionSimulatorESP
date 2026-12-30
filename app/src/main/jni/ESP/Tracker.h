#pragma once
#include <link.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

// com.hgamesart.crimedriver 1.8.1. Offsets are for this game build only.
namespace Offset {
#if defined(__aarch64__) // arm64-v8a
    const uintptr_t CameraMain    = 0x3B85ABC; // Camera.get_main
    const uintptr_t CameraCurrent = 0x3B85AE4; // Camera.get_current (optional)
    const uintptr_t WorldToScreen = 0x3B857D4; // Camera.WorldToScreenPoint
    const uintptr_t GetTransform  = 0x3BC443C; // Component.get_transform
    const uintptr_t GetPosition   = 0x3BD2BA4; // Transform.get_position
    const uintptr_t ScreenWidth   = 0x3B8FEF0; // Screen.get_width
    const uintptr_t ScreenHeight  = 0x3B8FF18; // Screen.get_height
    const uintptr_t EnemyUpdate   = 0x1F24A48; // App.Agents.EnemyAgent Update
    const uintptr_t EnemyDestroy  = 0x0;       // App.Agents.EnemyAgent OnDestroy
#elif defined(__arm__) // armeabi-v7a
    const uintptr_t CameraMain    = 0x3587EBC;
    const uintptr_t CameraCurrent = 0x3587EFC;
    const uintptr_t WorldToScreen = 0x35879F8;
    const uintptr_t GetTransform  = 0x35D4E6C;
    const uintptr_t GetPosition   = 0x35E71E0;
    const uintptr_t ScreenWidth   = 0x3594A34;
    const uintptr_t ScreenHeight  = 0x3594A74;
    const uintptr_t EnemyUpdate   = 0x13BBB14;
    const uintptr_t EnemyDestroy  = 0x0;
#else
#error "Unsupported ABI: only arm64-v8a and armeabi-v7a"
#endif

    // false until every required offset is filled (OnDestroy is optional)
    const bool Ready = CameraMain && WorldToScreen && GetTransform && GetPosition &&
                       ScreenWidth && ScreenHeight && EnemyUpdate;
}

// Real load base of libil2cpp.so, taken from the linker
static int findIl2cpp(struct dl_phdr_info *info, size_t, void *out) {
    if (info->dlpi_name && strstr(info->dlpi_name, "libil2cpp.so")) {
        *(uintptr_t *) out = (uintptr_t) info->dlpi_addr;
        return 1;
    }
    return 0;
}

// Returns 0 while the library is not loaded yet
uintptr_t il2cppBase() {
    uintptr_t base = 0;
    dl_iterate_phdr(findIl2cpp, &base);
    return base;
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
    if (!enemy || !Offset::Ready) return;

    // Called only from a hook inside libil2cpp, so the library is loaded
    static const uintptr_t base = il2cppBase();
    if (!base) return;

    auto getCamera = (void *(*)(void *)) (base + Offset::CameraMain);
    auto toScreen = (V3 (*)(void *, V3, void *)) (base + Offset::WorldToScreen);
    auto getTransform = (void *(*)(void *, void *)) (base + Offset::GetTransform);
    auto getPosition = (V3 (*)(void *, void *)) (base + Offset::GetPosition);
    auto getW = (int (*)(void *)) (base + Offset::ScreenWidth);
    auto getH = (int (*)(void *)) (base + Offset::ScreenHeight);

    static int step = 0; // логируем только первые 3 вызова
    bool log = step < 3;
    if (log) { step++; LOGI("ESP 1: base=%p, get camera", (void *) base); }
    void *camera = getCamera(nullptr);
    // Camera.get_main can be null (no MainCamera tag), so fall back to Camera.get_current
    if (!camera && Offset::CameraCurrent) {
        auto getCurrent = (void *(*)(void *)) (base + Offset::CameraCurrent);
        camera = getCurrent(nullptr);
    }
    if (!camera) return;

    if (log) LOGI("ESP 2: get_transform, camera=%p", camera);
    void *transform = getTransform(enemy, nullptr);
    if (!transform) return;

    if (log) LOGI("ESP 3: get_position, transform=%p", transform);
    V3 feet = getPosition(transform, nullptr);
    V3 head = feet;
    head.y += 1.8f;

    if (log) LOGI("ESP 4: WorldToScreenPoint");
    V3 a = toScreen(camera, feet, nullptr);
    V3 b = toScreen(camera, head, nullptr);
    Target t = {enemy, a.x, a.y, b.y, (float) getW(nullptr), (float) getH(nullptr),
                nowMs(), a.z > 0.5f && b.z > 0.5f};

    if (log) LOGI("ESP 5: ok");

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
