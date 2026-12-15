// Offset'ы отличаются между 32-bit (armeabi-v7a/x86) и 64-bit (arm64-v8a/x86_64) версиями
// libil2cpp.so. Нужный блок выбирается автоматически при сборке под каждую ABI.
// Если offset == 0 - он ещё не заполнен: хуки/ESP для этой архитектуры просто не включаются
// (игра не падает).
namespace Offset {
#if defined(__LP64__)
    // ===== 64-bit (arm64-v8a, x86_64) =====
    enum {
        _position = 0x3BCEC00, // Transform -- get_position_injected
        _transform = 0x3BC443C, // Component -- get_transform
        _main = 0x3B85ABC, // Camera -- get_main
        _worldtoscreenpoint = 0x3B85514, // Camera -- worldtoscreenpoint_injected
        _dead = 0x1DCE91C, // public bool Dead() { }
        _update = 0x202B5F8 // DestroyGameObject : MonoBehaviour -- private void Update() { }
    };
#else
    // ===== 32-bit (armeabi-v7a, x86) -- ЗАПОЛНИТЕ offset'ы из dump.cs 32-битной libil2cpp.so =====
    enum {
        _position = 0x35E725C, // Transform -- get_position_injected
        _transform = 0x35D4E6C, // Component -- get_transform
        _main = 0x3587EBC, // Camera -- get_main
        _worldtoscreenpoint = 0x35876A0, // Camera -- worldtoscreenpoint_injected
        _dead = 0x120D760, // public bool Dead() { }
        _update = 0x1512A00 // DestroyGameObject : MonoBehaviour -- private void Update() { }
    };
#endif
}

bool OffsetsReady() {
    return Offset::_position != 0 && Offset::_transform != 0 && Offset::_main != 0 &&
           Offset::_worldtoscreenpoint != 0 && Offset::_dead != 0 && Offset::_update != 0;
}

//Class.Component
//get_transform
void *getTransform(void *player) {
    if (!player) return NULL;
    static const auto get_transform_injected = reinterpret_cast<uint64_t(__fastcall *)(
            void *)>(getAbsoluteAddress("libil2cpp.so", Offset::_transform));
    return (void *) get_transform_injected(player);
}

//Class.Transform
//get_position_Injected
Vector3 get_position(void *transform) {
    if (!transform)return Vector3();
    Vector3 position;
    static const auto get_position_injected = reinterpret_cast<uint64_t(__fastcall *)(void *,
                                                                                      Vector3 &)>(getAbsoluteAddress(
            "libil2cpp.so", Offset::_position));
    get_position_injected(transform, position);
    return position;
}

//Class.Camera
//WorldToScreenPoint_Injected
Vector3 WorldToScreenPoint(void *transform, Vector3 test) {
    if (!transform)return Vector3();
    Vector3 position;
    static const auto WorldToScreenPoint_Injected = reinterpret_cast<uint64_t(__fastcall *)(void *,
                                                                                            Vector3,
                                                                                            int,
                                                                                            Vector3 &)>(getAbsoluteAddress(
            "libil2cpp.so", Offset::_worldtoscreenpoint));
    WorldToScreenPoint_Injected(transform, test, 4, position);
    return position;
}

//Class.Camera
//get_main
void *get_camera() {
    static const auto get_camera_injected = reinterpret_cast<uint64_t(__fastcall *)()>(getAbsoluteAddress(
            "libil2cpp.so", Offset::_main));
    return (void *) get_camera_injected();
}

Vector3 GetPlayerLocation(void *player) {
    return get_position(getTransform(player));
}

// health >> float or int depend on offset

/*
float currentHealth(void *player) {
    return *(float *) ((uintptr_t) player + 0x00); 
}
float macHealth(void *player) {
    return *(float *) ((uintptr_t) player + 0x00); 
}
*/

/*
int GetPlayerHealth(void *player) {
    if (!player) return NULL;
    static const auto get_Health = reinterpret_cast<uint64_t(__fastcall *)(void *)>(getAbsoluteAddress("libil2cpp.so", 0x000000));
    return (int) get_Health(player);
}
*/

bool GetPlayerDead(void *player) {
    if (!player) return false;
    // FIX: il2cpp-метод возвращает bool (только младший байт w0). Раньше тип возврата был
    // uint64_t, и мусор в старших битах регистра давал "true" всегда.
    static const auto get_Dead = reinterpret_cast<bool (*)(
            void *)>(getAbsoluteAddress("libil2cpp.so", Offset::_dead));
    return get_Dead(player);
}

// FIX: условие было инвертировано (Dead() == true считалось "жив").
bool PlayerAlive(void *player) {
    return player != NULL && !GetPlayerDead(player);
}

// FIX: было `player == NULL && ...` - функция была true только для NULL и никогда
// не фильтровала реально мёртвых.
bool IsPlayerDead(void *player) {
    return player != NULL && GetPlayerDead(player);
}

