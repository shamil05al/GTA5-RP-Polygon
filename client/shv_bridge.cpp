// Мост к ScriptHookV.
//
// Особенность: ScriptHookV экспортирует функции с C++-манглированными именами
// (?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z), поэтому GetProcAddress
// по простому имени не находит их. Пробуем сначала манглированное, затем
// простое — так работает с разными сборками SHV.
//
#include <windows.h>

#include <string>

#include "main.h"
#include "shv_bridge.h"
#include "types.h"

namespace {

using FnRegister = void (*)(HMODULE, void (*)());
using FnRegisterAdditional = void (*)(HMODULE, void (*)());
using FnUnregister = void (*)(HMODULE);
using FnWait = void (*)(DWORD);
using FnNativeInit = void (*)(UINT64);
using FnNativePush64 = void (*)(UINT64);
using FnNativeCall = UINT64* (*)();

HMODULE g_module = nullptr;

template <typename T>
T Resolve(const char* mangled, const char* plain) {
    if (g_module == nullptr) {
        g_module = GetModuleHandleA("ScriptHookV.dll");
        if (g_module == nullptr) return nullptr;
    }

    FARPROC address = GetProcAddress(g_module, mangled);
    if (address == nullptr && plain != nullptr) address = GetProcAddress(g_module, plain);

    return reinterpret_cast<T>(address);
}

}  // namespace

void scriptRegister(HMODULE module, void (*function)()) {
    static FnRegister fn = Resolve<FnRegister>("?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z",
                                               "scriptRegister");
    if (fn != nullptr) fn(module, function);
}

void scriptRegisterAdditionalThread(HMODULE module, void (*function)()) {
    static FnRegisterAdditional fn =
        Resolve<FnRegisterAdditional>("?scriptRegisterAdditionalThread@@YAXPEAUHINSTANCE__@@P6AXXZ@Z",
                                      "scriptRegisterAdditionalThread");
    if (fn != nullptr) fn(module, function);
}

void scriptUnregister(HMODULE module) {
    static FnUnregister fn = Resolve<FnUnregister>("?scriptUnregister@@YAXPEAUHINSTANCE__@@@Z",
                                                   "scriptUnregister");
    // есть перегрузка без параметров; если нашли её — вызовем без аргумента
    if (fn != nullptr) fn(module);
}

void scriptWait(DWORD milliseconds) {
    static FnWait fn = Resolve<FnWait>("?scriptWait@@YAXK@Z", "scriptWait");
    if (fn != nullptr) fn(milliseconds);
}

void nativeInit(UINT64 hash) {
    static FnNativeInit fn = Resolve<FnNativeInit>("?nativeInit@@YAX_K@Z", "nativeInit");
    if (fn != nullptr) fn(hash);
}

void nativePush64(UINT64 value) {
    static FnNativePush64 fn = Resolve<FnNativePush64>("?nativePush64@@YAX_K@Z", "nativePush64");
    if (fn != nullptr) fn(value);
}

namespace polygon {

bool ShvBridgeReady() {
    if (g_module == nullptr) g_module = GetModuleHandleA("ScriptHookV.dll");
    if (g_module == nullptr) return false;

    return GetProcAddress(g_module, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z") != nullptr &&
           GetProcAddress(g_module, "?scriptWait@@YAXK@Z") != nullptr &&
           GetProcAddress(g_module, "?nativeInit@@YAX_K@Z") != nullptr;
}

}  // namespace polygon

UINT64* nativeCall() {
    static FnNativeCall fn = Resolve<FnNativeCall>("?nativeCall@@YAPEA_KXZ", "nativeCall");
    if (fn == nullptr) {
        static UINT64 zero[4] = {0, 0, 0, 0};
        return zero;
    }

    return fn();
}
