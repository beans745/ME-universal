#pragma once

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <initializer_list>
#include <type_traits>
#include <android/log.h>

// Lightweight, layout-independent IL2CPP reflection layer for the universal menu.
// It talks only to libil2cpp's exported C API and reads MethodInfo::methodPointer
// (the first field of MethodInfo in every Unity IL2CPP version). No Unity version
// specific Il2CppClass / Il2CppType / FieldInfo headers are required.

namespace UR {

#define UR_LOG_TAG "UniversalMenu"

void Log(const char* fmt, ...);

// ---------------------------------------------------------------------------
// Unity math / value types (plain old data layouts, ABI-compatible with Unity)
// ---------------------------------------------------------------------------
struct Vector2 {
    float x = 0.f, y = 0.f;
    Vector2() = default;
    Vector2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vector3 {
    float x = 0.f, y = 0.f, z = 0.f;
    Vector3() = default;
    Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
};

inline Vector3 operator+(Vector3 a, Vector3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vector3 operator-(Vector3 a, Vector3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vector3 operator-(Vector3 a) { return {-a.x, -a.y, -a.z}; }
inline Vector3 operator*(Vector3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vector3 operator*(float s, Vector3 a) { return {a.x * s, a.y * s, a.z * s}; }
inline Vector3 operator/(Vector3 a, float s) { float i = s != 0.f ? 1.f / s : 0.f; return {a.x * i, a.y * i, a.z * i}; }
inline Vector3& operator+=(Vector3& a, Vector3 b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline Vector3& operator-=(Vector3& a, Vector3 b) { a.x -= b.x; a.y -= b.y; a.z -= b.z; return a; }
inline Vector3& operator*=(Vector3& a, float s) { a.x *= s; a.y *= s; a.z *= s; return a; }
inline float Dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector3 Cross(Vector3 a, Vector3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Length(Vector3 v) { return std::sqrt(Dot(v, v)); }
inline float Distance(Vector3 a, Vector3 b) { return Length(a - b); }
inline Vector3 Normalized(Vector3 v) { float l = Length(v); return l > 1e-6f ? v / l : Vector3(0, 0, 0); }
inline Vector3 Lerp(Vector3 a, Vector3 b, float t) { return a + (b - a) * t; }

struct Quaternion {
    float x = 0.f, y = 0.f, z = 0.f, w = 1.f;
    Quaternion() = default;
    Quaternion(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
};

inline Quaternion Identity() { return {0.f, 0.f, 0.f, 1.f}; }
inline Quaternion Mul(Quaternion a, Quaternion b) {
    return {
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
    };
}
inline Quaternion Inv(Quaternion q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Vector3 Rotate(Quaternion q, Vector3 v) {
    float x = q.x * 2.f, y = q.y * 2.f, z = q.z * 2.f;
    float xx = x * q.x, yy = y * q.y, zz = z * q.z;
    float xy = x * q.y, xz = x * q.z, yz = y * q.z;
    float wx = q.w * x, wy = q.w * y, wz = q.w * z;
    return {
            (1.f - (yy + zz)) * v.x + (xy - wz) * v.y + (xz + wy) * v.z,
            (xy + wz) * v.x + (1.f - (xx + zz)) * v.y + (yz - wx) * v.z,
            (xz - wy) * v.x + (yz + wx) * v.y + (1.f - (xx + yy)) * v.z
    };
}
inline Quaternion Euler(float xDeg, float yDeg, float zDeg) {
    float hx = xDeg * 0.5f * 0.0174532924f, hy = yDeg * 0.5f * 0.0174532924f, hz = zDeg * 0.5f * 0.0174532924f;
    float sx = std::sin(hx), cx = std::cos(hx), sy = std::sin(hy), cy = std::cos(hy), sz = std::sin(hz), cz = std::cos(hz);
    // Unity applies Z, then X, then Y (same as Quaternion.Euler).
    return Mul(Mul({0, sy, 0, cy}, {sx, 0, 0, cx}), {0, 0, sz, cz});
}

// Builds a rotation whose +Z axis points along forward and +Y is as close to up as possible.
inline Quaternion LookRotation(Vector3 forward, Vector3 up) {
    forward = Normalized(forward);
    if (Length(forward) < 1e-5f) return Identity();
    Vector3 right = Cross(up, forward);
    if (Length(right) < 1e-5f) right = Cross(Vector3(0, 0, 1), forward);
    right = Normalized(right);
    Vector3 u = Cross(forward, right);
    float m00 = right.x, m01 = u.x, m02 = forward.x;
    float m10 = right.y, m11 = u.y, m12 = forward.y;
    float m20 = right.z, m21 = u.z, m22 = forward.z;
    float tr = m00 + m11 + m22;
    Quaternion q;
    if (tr > 0.f) {
        float s = std::sqrt(tr + 1.f) * 2.f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.f + m00 - m11 - m22) * 2.f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = std::sqrt(1.f + m11 - m00 - m22) * 2.f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        float s = std::sqrt(1.f + m22 - m00 - m11) * 2.f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    return q;
}

struct Color {
    float r = 1.f, g = 1.f, b = 1.f, a = 1.f;
    Color() = default;
    Color(float r_, float g_, float b_, float a_ = 1.f) : r(r_), g(g_), b(b_), a(a_) {}
};

inline Color HSVToRGB(float h, float s, float v) {
    h = h - std::floor(h);
    float i = std::floor(h * 6.f);
    float f = h * 6.f - i;
    float p = v * (1.f - s), q = v * (1.f - f * s), t = v * (1.f - (1.f - f) * s);
    switch (((int) i) % 6) {
        case 0: return {v, t, p, 1.f};
        case 1: return {q, v, p, 1.f};
        case 2: return {p, v, t, 1.f};
        case 3: return {p, q, v, 1.f};
        case 4: return {t, p, v, 1.f};
        default: return {v, p, q, 1.f};
    }
}

struct Bounds { Vector3 center, extents; };
struct Ray { Vector3 origin, direction; };

struct RaycastHit {
    Vector3 point;
    Vector3 normal;
    uint32_t faceID;
    float distance;
    Vector2 uv;
    int32_t colliderInstanceId;
    int32_t _pad;
};
static_assert(sizeof(RaycastHit) == 48, "RaycastHit layout");

// ---------------------------------------------------------------------------
// IL2CPP exported C API
// ---------------------------------------------------------------------------
using Fn_domain_get = void* (*)();
using Fn_domain_get_assemblies = const void* const* (*)(const void*, size_t*);
using Fn_assembly_get_image = const void* (*)(const void*);
using Fn_thread_attach = void* (*)(void*);
using Fn_thread_detach = void (*)(void*);
using Fn_thread_current = void* (*)(void*);
using Fn_image_get_name = const char* (*)(const void*);
using Fn_image_get_filename = const char* (*)(const void*);
using Fn_image_get_class_count = size_t (*)(const void*);
using Fn_image_get_class = const void* (*)(const void*, size_t);
using Fn_class_from_name = void* (*)(const void*, const char*, const char*);
using Fn_class_get_name = const char* (*)(const void*);
using Fn_class_get_namespace = const char* (*)(const void*);
using Fn_class_get_parent = void* (*)(const void*);
using Fn_class_get_image = const void* (*)(const void*);
using Fn_class_get_type = const void* (*)(const void*);
using Fn_class_get_methods = const void* (*)(const void*, void**);
using Fn_class_get_fields = const void* (*)(const void*, void**);
using Fn_class_get_flags = uint32_t (*)(const void*);
using Fn_class_value_size = int32_t (*)(const void*, uint32_t*);
using Fn_class_is_assignable_from = bool (*)(const void*, const void*);
using Fn_method_get_name = const char* (*)(const void*);
using Fn_method_get_param_count = uint32_t (*)(const void*);
using Fn_method_get_param = const void* (*)(const void*, uint32_t);
using Fn_method_get_param_name = const char* (*)(const void*, uint32_t);
using Fn_method_get_return_type = const void* (*)(const void*);
using Fn_method_get_flags = uint32_t (*)(const void*, uint32_t*);
using Fn_field_get_name = const char* (*)(const void*);
using Fn_field_get_offset = size_t (*)(const void*);
using Fn_field_get_type = const void* (*)(const void*);
using Fn_field_static_get = void (*)(const void*, void*);
using Fn_field_static_set = void (*)(const void*, const void*);
using Fn_field_get_value = void (*)(void*, const void*, void*);
using Fn_field_set_value = void (*)(void*, const void*, const void*);
using Fn_class_from_il2cpp_type = void* (*)(const void*);
using Fn_type_get_object = void* (*)(const void*);
using Fn_type_get_class_or_element_class = void* (*)(const void*);
using Fn_object_new = void* (*)(const void*);
using Fn_object_unbox = void* (*)(void*);
using Fn_value_box = void* (*)(const void*, void*);
using Fn_runtime_invoke = void* (*)(const void*, void*, void**, void**);
using Fn_runtime_class_init = void (*)(const void*);
using Fn_string_new = void* (*)(const char*);
using Fn_string_new_utf16 = void* (*)(const uint16_t*, int32_t);
using Fn_string_length = int32_t (*)(void*);
using Fn_string_chars = uint16_t* (*)(void*);
using Fn_array_new = void* (*)(const void*, size_t);
using Fn_array_length = uint32_t (*)(void*);
// GC handles are uint32 tokens on Unity <= 2022 (Kord/FG/TDiB) and pointer-sized
// tagged handles on Unity 6 (Animal Company). Keep the full machine word and pass
// it through untouched so both ABIs work.
using GcHandle = uintptr_t;
using Fn_gchandle_new = GcHandle (*)(void*, bool);
using Fn_gchandle_get_target = void* (*)(GcHandle);
using Fn_gchandle_free = void (*)(GcHandle);
using Fn_resolve_icall = void* (*)(const char*);
using Fn_class_init = void (*)(void*);
using Fn_custom_attrs_from_method = void* (*)(const void*);
using Fn_custom_attrs_has_attr = bool (*)(void*, const void*);
using Fn_custom_attrs_get_attr = void* (*)(void*, const void*);
using Fn_custom_attrs_free = void (*)(void*);

struct Api {
    Fn_domain_get domain_get = nullptr;
    Fn_domain_get_assemblies domain_get_assemblies = nullptr;
    Fn_assembly_get_image assembly_get_image = nullptr;
    Fn_thread_attach thread_attach = nullptr;
    Fn_thread_detach thread_detach = nullptr;
    Fn_thread_current thread_current = nullptr;
    Fn_image_get_name image_get_name = nullptr;
    Fn_image_get_filename image_get_filename = nullptr;
    Fn_image_get_class_count image_get_class_count = nullptr;
    Fn_image_get_class image_get_class = nullptr;
    Fn_class_from_name class_from_name = nullptr;
    Fn_class_get_name class_get_name = nullptr;
    Fn_class_get_namespace class_get_namespace = nullptr;
    Fn_class_get_parent class_get_parent = nullptr;
    Fn_class_get_image class_get_image = nullptr;
    Fn_class_get_type class_get_type = nullptr;
    Fn_class_get_methods class_get_methods = nullptr;
    Fn_class_get_fields class_get_fields = nullptr;
    Fn_class_get_flags class_get_flags = nullptr;
    Fn_class_value_size class_value_size = nullptr;
    Fn_class_is_assignable_from class_is_assignable_from = nullptr;
    Fn_method_get_name method_get_name = nullptr;
    Fn_method_get_param_count method_get_param_count = nullptr;
    Fn_method_get_param method_get_param = nullptr;
    Fn_method_get_param_name method_get_param_name = nullptr;
    Fn_method_get_return_type method_get_return_type = nullptr;
    Fn_method_get_flags method_get_flags = nullptr;
    Fn_field_get_name field_get_name = nullptr;
    Fn_field_get_offset field_get_offset = nullptr;
    Fn_field_get_type field_get_type = nullptr;
    Fn_field_static_get field_static_get = nullptr;
    Fn_field_static_set field_static_set = nullptr;
    Fn_field_get_value field_get_value = nullptr;
    Fn_field_set_value field_set_value = nullptr;
    Fn_class_from_il2cpp_type class_from_il2cpp_type = nullptr;
    Fn_type_get_object type_get_object = nullptr;
    Fn_type_get_class_or_element_class type_get_class_or_element_class = nullptr;
    Fn_object_new object_new = nullptr;
    Fn_object_unbox object_unbox = nullptr;
    Fn_value_box value_box = nullptr;
    Fn_runtime_invoke runtime_invoke = nullptr;
    Fn_runtime_class_init runtime_class_init = nullptr;
    Fn_string_new string_new = nullptr;
    Fn_string_new_utf16 string_new_utf16 = nullptr;
    Fn_string_length string_length = nullptr;
    Fn_string_chars string_chars = nullptr;
    Fn_array_new array_new = nullptr;
    Fn_array_length array_length = nullptr;
    Fn_gchandle_new gchandle_new = nullptr;
    Fn_gchandle_get_target gchandle_get_target = nullptr;
    Fn_gchandle_free gchandle_free = nullptr;
    Fn_resolve_icall resolve_icall = nullptr;
    Fn_class_init runtime_class_init_internal = nullptr;
    Fn_custom_attrs_from_method custom_attrs_from_method = nullptr;
    Fn_custom_attrs_has_attr custom_attrs_has_attr = nullptr;
    Fn_custom_attrs_get_attr custom_attrs_get_attr = nullptr;
    Fn_custom_attrs_free custom_attrs_free = nullptr;
};

extern Api api;

using SymbolLookup = void* (*)(const char* name, void* userData);

bool InitApi(SymbolLookup lookup, void* userData);
bool AttachThread();
bool InitImages();
void RefreshImages();

// Cross-version memory probing helpers backed by /proc/self/maps. Used to
// validate MethodInfo pointers / Il2CppType pointers before dereferencing them
// on Unity versions whose layouts differ.
bool IsReadableAddress(const void* addr, size_t size = 1);
bool IsExecutableAddress(const void* addr);
void* SafeResolveIcall(const char* name);
// Optional custom-attribute probe (returns false if the build lacks the
// il2cpp_custom_attrs_* exports or the method has no matching attribute).
bool MethodHasAttribute(const void* method, const void* attrClass);

struct ImageEntry { const void* image; const char* name; };
const std::vector<ImageEntry>& Images();
const void* FindImage(const char* name);
void* FindClass(const char* ns, const char* name);
void* FindClassInImage(const void* image, const char* ns, const char* name);
void ClearClassCache();

// ---------------------------------------------------------------------------
// Reflection helpers
// ---------------------------------------------------------------------------
struct TypeInfo {
    int kind = 0;
    bool byref = false;
    const void* klass = nullptr;
};

TypeInfo ParseType(const void* type);

enum class TK { Wild, Void, Bool, Int, Float, Double, String, Cls };
struct TS {
    TK k = TK::Wild;
    const void* klass = nullptr;
    int byref = -1; // -1 any, 0 value, 1 byref
    static TS Wildcard(int br = -1) { TS s; s.k = TK::Wild; s.byref = br; return s; }
    static TS Void() { TS s; s.k = TK::Void; return s; }
    static TS Bool() { TS s; s.k = TK::Bool; return s; }
    static TS Int() { TS s; s.k = TK::Int; return s; }
    static TS Float() { TS s; s.k = TK::Float; return s; }
    static TS Double() { TS s; s.k = TK::Double; return s; }
    static TS String() { TS s; s.k = TK::String; return s; }
    static TS Class(const void* cls, int br = 0) { TS s; s.k = TK::Cls; s.klass = cls; s.byref = br; return s; }
};

struct MethodRef {
    const void* info = nullptr;
    void* fn = nullptr;
    bool rawIcall = false;
    const char* name = nullptr;
    bool valid() const { return fn != nullptr; }
};

MethodRef FindMethod(const void* cls, const char* name, std::initializer_list<TS> params,
                     bool logMissing = true);
MethodRef ResolveIcallMethod(const void* cls, const char* name, std::initializer_list<TS> params,
                             bool logMissing = true);
void* FindField(const void* cls, const char* name);
bool GetStaticFieldRaw(const void* field, void* out, size_t size);
bool SetStaticFieldRaw(const void* field, const void* in, size_t size);
bool GetInstanceFieldRaw(void* obj, const void* field, void* out, size_t size);
bool SetInstanceFieldRaw(void* obj, const void* field, const void* in, size_t size);

void* NewStringRaw(const char* s);
std::string ReadStringRaw(void* monoString);

inline uint32_t ArrayLength(void* arr) {
    if (!arr) return 0;
    if (api.array_length) return api.array_length(arr);
    return *reinterpret_cast<uint32_t*>(reinterpret_cast<char*>(arr) + 0x18);
}
template<typename T>
inline T ArrayGet(void* arr, uint32_t i) {
    return *reinterpret_cast<T*>(reinterpret_cast<char*>(arr) + 0x20 + (size_t) i * sizeof(T));
}
inline void** ArrayData(void* arr) {
    return reinterpret_cast<void**>(reinterpret_cast<char*>(arr) + 0x20);
}

inline void* RuntimeInvoke(const MethodRef& m, void* self, void** params, void** excOut = nullptr) {
    if (!m.info || !api.runtime_invoke) return nullptr;
    void* exc = nullptr;
    void* ret = api.runtime_invoke(m.info, self, params, &exc);
    if (excOut) *excOut = exc;
    return exc ? nullptr : ret;
}

// ---------------------------------------------------------------------------
// Method calling (IL2CPP generated methods take MethodInfo* as the last arg)
// ---------------------------------------------------------------------------
template<class R, class... Args>
inline R CallI(const MethodRef& m, void* self, Args... args) {
    if (!m.fn) { if constexpr (std::is_void_v<R>) return; else return R{}; }
    if (m.rawIcall) return ((R (*)(void*, Args...)) m.fn)(self, args...);
    return ((R (*)(void*, Args..., const void*)) m.fn)(self, args..., m.info);
}
template<class R, class... Args>
inline R CallS(const MethodRef& m, Args... args) {
    if (!m.fn) { if constexpr (std::is_void_v<R>) return; else return R{}; }
    if (m.rawIcall) return ((R (*)(Args...)) m.fn)(args...);
    return ((R (*)(Args..., const void*)) m.fn)(args..., m.info);
}

} // namespace UR
