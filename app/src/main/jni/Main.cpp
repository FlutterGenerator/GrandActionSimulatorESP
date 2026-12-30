#include <list>
#include <vector>
#include <string.h>
#include <pthread.h>
#include <cstring>
#include <jni.h>
#include <unistd.h>
#include <fstream>
#include <iostream>
#include <dlfcn.h>
#include "Includes/Logger.h"
#include "Includes/obfuscate.h"
#include "Includes/Utils.h"
#include "Includes/Chams.h"
#include "Includes/MonoString.h"
#include "Includes/Strings.h"

#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl3.h>
#include <GLES3/gl31.h>
#include <GLES3/gl32.h>
#include "Unity/Vector2.h"
#include "Unity/Vector3.h"
#include "Unity/Rect.h"
#include "Unity/Color.h"
#include "Unity/Quaternion.h"

#include "KittyMemory/MemoryPatch.h"
#include "And64InlineHook/And64InlineHook.hpp"
#include "Menu.h"

#include "ESP/Drawing.h"

NepEsp es;

//Target lib here
#define targetLibName OBFUSCATE("libil2cpp.so")

#include "Includes/Macros.h"
#include "ESP/Tracker.h"

// 0 = тест без GL-хуков (chams). Когда найдёшь причину, верни 1
#define ENABLE_CHAMS 1


Color color = Color::White();

// fancy struct for patches for kittyMemory
struct My_Patches {
    // let's assume we have patches for these functions for whatever game
    // like show in miniMap boolean function
    MemoryPatch godMode;
    int setLinePosition = 0;
    // etc...
} hexPatches;

bool ESP, ESPLine, ESPBox;
bool chams, wireframe, glow, outline, rainbow = false;
float width = 1.0f;
int espR = 0, espG = 0, espB = 0; // all 0 = white

void DrawESP(NepEsp esp, int screenWidth, int screenHeight) {
    if (!ESP) return;

    // Unity functions are not called here: this is the Android UI thread
    Target copy[MAX_TARGETS];
    pthread_mutex_lock(&targetsLock);
    memcpy(copy, targets, sizeof(copy));
    pthread_mutex_unlock(&targetsLock);

    color = (espR || espG || espB) ? Color(espR, espG, espB) : Color::White();

    long long now = nowMs();
    for (int i = 0; i < MAX_TARGETS; i++) {
        Target &t = copy[i];
        // stale entry = enemy disabled or returned to a pool
        if (!t.object || !t.visible || now - t.time > 300) continue;
        if (t.screenW <= 0 || t.screenH <= 0) continue;

        float sx = screenWidth / t.screenW;
        float sy = screenHeight / t.screenH;
        float x = t.x * sx;
        float top = screenHeight - t.headY * sy;
        float bottom = screenHeight - t.feetY * sy;
        float h = fabsf(bottom - top);
        float w = h * 0.5f;

        if (ESPLine) {
            float fromY = hexPatches.setLinePosition == 0 ? 0.0f
                        : hexPatches.setLinePosition == 1 ? screenHeight / 2.0f
                        : (float) screenHeight;
            esp.DrawLine(color, width, Vector2(screenWidth / 2.0f, fromY), Vector2(x, bottom));
        }
        if (ESPBox) {
            esp.DrawBox(color, width, Rect(x - w / 2.0f, top, w, h));
        }
    }
}

extern "C"
JNIEXPORT void JNICALL
Java_uk_lgl_modmenu_FloatingModMenuService_DrawOn(JNIEnv *env, jclass type, jobject espView,
                                                  jobject canvas) {
    es = NepEsp(env, espView, canvas);
    if (es.isValid()) {
        DrawESP(es, es.getWidth(), es.getHeight());
    }

}

void (*old_Update)(void *enemy, void *method);

void new_Update(void *enemy, void *method) {
    old_Update(enemy, method);
    if (ESP && enemy) trackEnemy(enemy);
}

void (*old_OnDestroy)(void *enemy, void *method);

void new_OnDestroy(void *enemy, void *method) {
    removeEnemy(enemy);
    old_OnDestroy(enemy, method);
}

// we will run our hacks in a new thread so our while loop doesn't block process main thread
void *hack_thread(void *) {
    ProcMap il2cppMap;
    do {
        il2cppMap = KittyMemory::getLibraryMap(targetLibName);
        sleep(1);
    } while (!il2cppMap.isValid());
    setShader("_OFF");
#if ENABLE_CHAMS
    // раньше mlovinit() мог вообще не вызываться, и handle оставался NULL
    if (mlovinit()) {
        LogShaders();
        if (old_glGetUniformLocation) Wallhack();
    }
#endif

    LOGI(OBFUSCATE("pthread created"));

    //Check if target lib is loaded
    do {
        sleep(1);
    } while (!isLibraryLoaded(targetLibName));

    //Anti-lib rename
    /*
    do {
        sleep(1);
    } while (!isLibraryLoaded("libYOURNAME.so"));*/

    LOGI(OBFUSCATE("%s has been loaded"), (const char *) targetLibName);

    if (!Offset::Ready) {
        LOGI(OBFUSCATE("Offsets are empty for this ABI, ESP is not hooked"));
        return NULL;
    }

    void *update = (void *) getAbsoluteAddress("libil2cpp.so", Offset::EnemyUpdate);
    void *destroy = (void *) getAbsoluteAddress("libil2cpp.so", Offset::EnemyDestroy);

#if defined(__aarch64__)
    A64HookFunction(update, (void *) &new_Update, (void **) &old_Update);
    if (Offset::EnemyDestroy)
        A64HookFunction(destroy, (void *) &new_OnDestroy, (void **) &old_OnDestroy);
#else
    MSHookFunction(update, (void *) &new_Update, (void **) &old_Update);
    if (Offset::EnemyDestroy)
        MSHookFunction(destroy, (void *) &new_OnDestroy, (void **) &old_OnDestroy);
#endif
    LOGI(OBFUSCATE("Done"));

    return NULL;
}

//JNI calls
extern "C" {

// Do not change or translate the first text unless you know what you are doing
// Assigning feature numbers is optional. Without it, it will automatically count for you, starting from 0
// Assigned feature numbers can be like any numbers 1,3,200,10... instead in order 0,1,2,3,4,5...
// ButtonLink, Category, RichTextView and RichWebView is not counted. They can't have feature number assigned
// Toggle, ButtonOnOff and Checkbox can be switched on by default, if you add True_. Example: CheckBox_True_The Check Box
// To learn HTML, go to this page: https://www.w3schools.com/

JNIEXPORT jobjectArray
JNICALL
Java_uk_lgl_modmenu_FloatingModMenuService_getFeatureList(JNIEnv *env, jobject context) {
    jobjectArray ret;

    //Toasts added here so it's harder to remove it
    MakeToast(env, context, OBFUSCATE("Modded by tojik_proof_93"), Toast::LENGTH_LONG);

    const char *features[] = {
        OBFUSCATE("Collapse_Esp Menu"), //Not Counted
                OBFUSCATE("1_CollapseAdd_Toggle_Enable Esp"), //1 Case
                OBFUSCATE("2_CollapseAdd_Toggle_Esp Line"), //2 Case
                OBFUSCATE("3_CollapseAdd_Toggle_Esp Box"), //3 Case
                OBFUSCATE("4_CollapseAdd_RadioButton__Top,Center,Down"), //4 Case
                OBFUSCATE("Collapse_Chams Menu"), //Not Counted
                OBFUSCATE("5_CollapseAdd_CheckBox_Default Chams"), //5 Case
                OBFUSCATE("6_CollapseAdd_CheckBox_Wireframe Chams"), //6 Case
                OBFUSCATE("7_CollapseAdd_CheckBox_Glow Chams"), //7 Case
                OBFUSCATE("8_CollapseAdd_CheckBox_Outline Chams"), //8 Case
                OBFUSCATE("9_CollapseAdd_CheckBox_Rainbow Chams"), //9 Case
                OBFUSCATE("10_CollapseAdd_SeekBar_Line Width_0_10"), //10 Case
                OBFUSCATE("11_CollapseAdd_SeekBar_Color Red_0_255"), //11 Case
                OBFUSCATE("12_CollapseAdd_SeekBar_Color Green_0_255"), //12 Case
                OBFUSCATE("13_CollapseAdd_SeekBar_Color Blue_0_255"), //13 Case
                OBFUSCATE("14_CollapseAdd_Spinner_Select Chams Shader_None (Default),Shader 1,Shader 2,Shader 3,Shader 4,Shader 5,Shader 6,Shader 7,Shader 8,Shader 9,Shader 10,Shader 11,Shader 12,Shader 13,Shader 14,Shader 15, Shader 16, Shader 17, Shader 18, Shader 19"),
        };

    //Now you dont have to manually update the number everytime;
    int Total_Feature = (sizeof features / sizeof features[0]);
    ret = (jobjectArray)
            env->NewObjectArray(Total_Feature, env->FindClass(OBFUSCATE("java/lang/String")),
                                env->NewStringUTF(""));

    for (int i = 0; i < Total_Feature; i++)
        env->SetObjectArrayElement(ret, i, env->NewStringUTF(features[i]));

    pthread_t ptid;
    pthread_create(&ptid, NULL, antiLeech, NULL);

    return (ret);
}

JNIEXPORT void JNICALL
Java_uk_lgl_modmenu_Preferences_Changes(JNIEnv *env, jclass clazz, jobject obj,
                                        jint featNum, jstring featName, jint value,
                                        jboolean boolean, jstring str) {

    LOGD(OBFUSCATE("Feature name: %d - %s | Value: = %d | Bool: = %d | Text: = %s"), featNum,
         env->GetStringUTFChars(featName, 0), value,
         boolean, str != NULL ? env->GetStringUTFChars(str, 0) : "");

    //BE CAREFUL NOT TO ACCIDENTLY REMOVE break;

    switch (featNum) {
        case 1:
            ESP = boolean;
            break;

        case 2:
            ESPLine = boolean;
            break;

        case 3:
            ESPBox = boolean;
            break;

        case 4:
            hexPatches.setLinePosition = value;
            break;

        case 5:
            chams = boolean;
            SetWallhack(boolean);
            break;

        case 6:
            wireframe = boolean;
            SetWallhackW(boolean);
            break;

        case 7:
            glow = boolean;
            SetWallhackG(boolean);
            break;

        case 8:
            outline = boolean;
            SetWallhackO(boolean);
            break;

        case 9:
            rainbow = boolean;
            SetRainbow(boolean);
            SetRainbow1(boolean);
            break;

        case 10:
            SetW(value);
            width = value > 0 ? (float) value : 1.0f;
            break;

        case 11:
            SetR(value);
            espR = value;
            break;

        case 12:
            SetG(value);
            espG = value;
            break;

        case 13:
            SetB(value);
            espB = value;
            break;

        case 14:
            switch (value) {
                case 0:
                    setShader("Off");
                    break;
                case 1:
                    setShader("_MainTex");
                    break;
                case 2:
                    setShader("_MainTex_ST");
                    break;
                case 3:
                    setShader("hlslcc_mtx4x4unity_MatrixVP[0]");
                    break;
                case 4:
                    setShader("hlslcc_mtx4x4unity_WorldToObject[0]");
                    break;
                case 5:
                    setShader("hlslcc_mtx4x4unity_ObjectToWorld[0]");
                    break;
                case 6:
                    setShader("_Color");
                    break;
                case 7:
                    setShader("_MainTex_ST");
                    break;
                case 8:
                    setShader("hlslcc_mtx4x4unity_MatrixVP[0]");
                    break;
                case 9:
                    setShader("hlslcc_mtx4x4unity_WorldToObject[0]");
                    break;
                case 10:
                    setShader("_WorldSpaceCameraPos[0]");
                    break;
                case 11:
                    setShader("unity_FogParams");
                    break;
                case 12:
                    setShader("hlslcc_mtx4x4unity_MatrixV[0]");
                    break;
                case 13:
                    setShader("_EmisColor");
                    break;
                case 14:
                    setShader("_Cube");
                    break;
                case 15:
                    setShader("_BumpMap");
                    break;
                case 16:
                    setShader("unity_WorldTransformParams");
                    break;
                case 17:
                    setShader("_Shininess");
                    break;
                case 18:
                    setShader("unity_Lightmap");
                    break;
                case 19:
                    setShader("_MainTex2_ST");
                    break;
            }
            break;
    }
}
}

//No need to use JNI_OnLoad, since we don't use JNIEnv
//We do this to hide OnLoad from disassembler
__attribute__((constructor))
void lib_main() {
    // Create a new thread so it does not block the main thread, means the game would not freeze
    pthread_t ptid;
    pthread_create(&ptid, NULL, hack_thread, NULL);
}

/*
JNIEXPORT jint JNICALL
JNI_OnLoad(JavaVM *vm, void *reserved) {
    JNIEnv *globalEnv;
    vm->GetEnv((void **) &globalEnv, JNI_VERSION_1_6);
    return JNI_VERSION_1_6;
}
 */
