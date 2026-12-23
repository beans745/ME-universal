#pragma once

#include "UnityRuntime.hpp"

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>
#include <chrono>
#include <unistd.h>
#include <sys/mman.h>

// Bindings to UnityEngine / UnityEngine.UI classes discovered dynamically through
// IL2CPP metadata. Everything here works on any Unity IL2CPP game version that
// still carries the standard managed method names (2018-2023+).
namespace U {

using namespace UR;

// ---------------------------------------------------------------------------
// Classes
// ---------------------------------------------------------------------------
inline void* cObject = nullptr, *cGameObject = nullptr, *cComponent = nullptr, *cTransform = nullptr;
inline void* cBehaviour = nullptr, *cRenderer = nullptr, *cMaterial = nullptr, *cShader = nullptr;
inline void* cCamera = nullptr, *cRigidbody = nullptr, *cPhysics = nullptr, *cTime = nullptr;
inline void* cApplication = nullptr, *cResources = nullptr, *cFont = nullptr, *cTextMesh = nullptr;
inline void* cLineRenderer = nullptr, *cLight = nullptr, *cAudioListener = nullptr;
inline void* cCollider = nullptr, *cCharacterController = nullptr, *cSkinnedMeshRenderer = nullptr, *cMeshCollider = nullptr;
inline void* cMeshRenderer = nullptr;
inline void* cUIText = nullptr, *cCanvas = nullptr, *cCanvasScaler = nullptr, *cRectTransform = nullptr;
inline void* cCanvasRenderer = nullptr, *cGraphicRaycaster = nullptr, *cFontUpdateTracker = nullptr;
inline void* cXRInputDevices = nullptr, *cXRInputTracking = nullptr, *cInput = nullptr;
inline void* cControllerInputPoller = nullptr, *cOVRInput = nullptr;
inline void* cVector2 = nullptr, *cVector3 = nullptr, *cQuaternion = nullptr, *cColor = nullptr;
inline void* cBounds = nullptr, *cRay = nullptr, *cRaycastHit = nullptr;
inline void* cSystemType = nullptr, *cSystemString = nullptr, *cRenderSettings = nullptr;
inline void* cImage = nullptr, *cQualitySettings = nullptr, *cSprite = nullptr, *cTexture2D = nullptr;
inline void* cGraphicsSettings = nullptr, *cURPAsset = nullptr, *cURPCamData = nullptr;
inline void* cAudioSource = nullptr, *cAudioClip = nullptr, *cSkybox = nullptr, *cScreen = nullptr, *cCanvasGroup = nullptr;

// ---------------------------------------------------------------------------
// Methods
// ---------------------------------------------------------------------------
inline MethodRef Obj_Destroy, Obj_FindObjectsOfType, Obj_FindObjectsOfType2, Obj_FindObjectsByType,
        Obj_FindObjectsByType3, Obj_get_name, Obj_op_Equality,
        Obj_set_name, Obj_DontDestroyOnLoad;
inline MethodRef RS_get_fog, RS_set_fog, QS_get_vSyncCount, QS_set_vSyncCount;
inline MethodRef Mat_ctor_shader;
inline MethodRef GO_CreatePrimitive, GO_GetComponent, GO_GetComponentsInChildren, GO_AddComponent, GO_SetActive,
        GO_get_activeSelf, GO_get_transform, GO_set_layer, GO_Find, GO_ctor, GO_Ctor0, GO_tryGetComponent;
inline MethodRef Comp_get_transform, Comp_get_gameObject, Comp_GetComponent, Comp_GetComponents, Comp_GetComponentsInChildren;
inline MethodRef Tr_get_position, Tr_set_position, Tr_get_localPosition, Tr_set_localPosition;
inline MethodRef Tr_get_rotation, Tr_set_rotation, Tr_get_localRotation, Tr_set_localRotation;
inline MethodRef Tr_get_forward, Tr_get_right, Tr_get_up, Tr_get_localScale, Tr_set_localScale;
inline MethodRef Tr_get_parent, Tr_SetParent, Tr_GetChild, Tr_get_childCount, Tr_InverseTransformPoint,
        Tr_TransformPoint, Tr_get_root;
inline MethodRef Beh_get_enabled, Beh_set_enabled, Beh_get_isActiveAndEnabled;
inline MethodRef Rend_get_enabled, Rend_set_enabled, Rend_get_material, Rend_get_sharedMaterial,
        Rend_set_sharedMaterial, Rend_get_bounds, Rend_get_sharedMaterials, Rend_set_sharedMaterials;
inline MethodRef Mat_SetColor_Str, Mat_SetColor_Int, Mat_HasProperty, Mat_set_color, Mat_get_color, Mat_set_shader,
        Mat_get_shader, Mat_EnableKeyword, Mat_DisableKeyword, Mat_set_renderQueue, Mat_get_renderQueue;
inline MethodRef Img_set_sprite, Img_get_sprite, Img_set_type, Img_set_preserveAspect,
        Img_set_pixelsPerUnitMultiplier;
inline MethodRef Shader_Find;
inline MethodRef Tex_ctor4, Tex_ctor2, Tex_SetPixels, Tex_Apply0, Tex_Apply1, Tex_Apply2,
        Tex_set_filterMode, Tex_set_wrapMode,
        Sprite_Create, Sprite_get_border;
inline MethodRef Cam_get_main, Cam_ScreenPointToRay, Cam_get_fieldOfView, Cam_set_fieldOfView,
        Cam_get_farClipPlane, Cam_set_farClipPlane, Cam_get_nearClipPlane, Cam_set_nearClipPlane,
        Cam_get_depth, Cam_Render;
inline MethodRef Col_get_enabled, Col_set_enabled, Col_get_attachedRigidbody;
inline MethodRef CC_Move, CC_SimpleMove, CC_get_velocity, CC_get_isGrounded;
inline MethodRef CC_get_detectCollisions, CC_set_detectCollisions, CC_get_enableOverlapRecovery,
        CC_set_enableOverlapRecovery;
inline MethodRef RB_get_detectCollisions, RB_set_detectCollisions;
inline MethodRef RB_get_velocity, RB_set_velocity, RB_get_angularVelocity, RB_set_angularVelocity;
inline MethodRef RB_get_position, RB_set_position, RB_get_rotation, RB_set_rotation;
inline MethodRef RB_get_useGravity, RB_set_useGravity, RB_get_isKinematic, RB_set_isKinematic;
inline MethodRef RB_get_mass, RB_set_mass, RB_get_drag, RB_set_drag, RB_get_linearDamping, RB_set_linearDamping;
inline MethodRef RB_get_angularDrag, RB_set_angularDrag, RB_get_freezeRotation, RB_set_freezeRotation;
inline MethodRef RB_AddForce, RB_Sleep, RB_WakeUp, RB_MovePosition, RB_MoveRotation;
inline MethodRef Phys_get_gravity, Phys_set_gravity, Phys_Raycast4, Phys_Raycast6, Phys_OverlapSphere;
inline MethodRef Time_get_time, Time_get_deltaTime, Time_get_unscaledDeltaTime, Time_get_unscaledTime,
        Time_get_realtimeSinceStartup, Time_get_frameCount, Time_get_timeScale, Time_set_timeScale,
        Time_get_fixedDeltaTime, Time_set_fixedDeltaTime;
inline MethodRef App_get_unityVersion, App_get_productName, App_get_version, App_get_companyName,
        App_get_targetFrameRate, App_set_targetFrameRate;
inline MethodRef Res_GetBuiltinResource, Res_FindObjectsOfTypeAll, Font_CreateDynamic;
inline MethodRef Canvas_set_renderMode, Canvas_set_worldCamera, Canvas_ForceUpdateCanvases, CS_set_dynamicPixelsPerUnit;
inline MethodRef Graphic_SetAllDirty, Graphic_SetVerticesDirty, Graphic_SetMaterialDirty, FontUpdate_RebuildForFont;
inline MethodRef RT_set_sizeDelta, RT_set_anchoredPosition, RT_set_anchorMin, RT_set_anchorMax, RT_set_pivot;
inline MethodRef Text_get_color, Text_get_fontSize, Text_get_font;
inline MethodRef Text_set_text, Text_get_text, Text_set_font, Text_set_fontSize, Text_set_color,
        Text_set_alignment, Text_set_supportRichText, Text_set_resizeTextForBestFit, Text_set_resizeTextMinSize,
        Text_set_resizeTextMaxSize, Text_set_fontStyle, Text_set_horizontalOverflow, Text_set_verticalOverflow,
        Text_set_raycastTarget;
inline MethodRef TM_set_text, TM_set_font, TM_set_fontSize, TM_set_characterSize, TM_set_anchor, TM_set_alignment,
        TM_set_color;
inline MethodRef LR_set_positionCount, LR_SetPosition, LR_set_useWorldSpace, LR_set_startWidth, LR_set_endWidth,
        LR_set_startColor, LR_set_endColor, LR_set_material;
inline MethodRef AL_get_volume, AL_set_volume;
inline MethodRef XR_GetDeviceAtXRNode, XR_GetLocalPosition, XR_GetLocalRotation;
// Unity 6 / OpenXR games (e.g. Gorilla Tag) dropped the legacy XR feature icalls; their
// game-side ControllerInputPoller is a pure static wrapper over the live controller state.
inline MethodRef CIP_TriggerFloat, CIP_GripFloat, CIP_Primary2DAxis, CIP_SecondaryButtonPress,
        CIP_PrimaryButtonPress, CIP_GetGrab, CIP_GetIndexPressed, CIP_DevicePosition, CIP_DeviceRotation;
inline MethodRef OVRInput_SetControllerVibration;
inline MethodRef Input_get_mousePosition, Input_GetMouseButton, Input_GetMouseButtonDown, Input_GetMouseButtonUp,
        Input_GetKey, Input_GetKeyDown, Input_get_touchCount;

// --- extended bindings (audio / light / render settings / quality / canvas group)
inline MethodRef Obj_Instantiate, Obj_InstantiateAt;
inline MethodRef Tr_get_eulerAngles, Tr_set_eulerAngles, Tr_get_localEulerAngles, Tr_set_localEulerAngles;
inline MethodRef Col_get_isTrigger, Col_set_isTrigger;
inline MethodRef Cam_get_backgroundColor, Cam_set_backgroundColor, Cam_get_clearFlags, Cam_set_clearFlags,
        Cam_get_cullingMask, Cam_set_cullingMask;
inline MethodRef AS_get_volume, AS_set_volume, AS_get_pitch, AS_set_pitch, AS_get_mute, AS_set_mute,
        AS_get_loop, AS_set_loop, AS_get_spatialBlend, AS_set_spatialBlend, AS_get_dopplerLevel,
        AS_set_dopplerLevel, AS_get_priority, AS_set_priority, AS_Play, AS_Stop, AS_Pause, AS_UnPause,
        AS_get_isPlaying, AS_PlayOneShot, AS_set_playOnAwake, AS_set_clip;
inline MethodRef AC_Create, AC_SetData;
inline MethodRef Light_get_intensity, Light_set_intensity, Light_get_range, Light_set_range,
        Light_get_color, Light_set_color, Light_get_shadows, Light_set_shadows, Light_get_type,
        Light_set_type;
inline MethodRef RS_get_ambientLight, RS_set_ambientLight, RS_get_ambientIntensity, RS_set_ambientIntensity,
        RS_get_fogColor, RS_set_fogColor, RS_get_fogDensity, RS_set_fogDensity, RS_get_fogStartDistance,
        RS_set_fogStartDistance, RS_get_fogEndDistance, RS_set_fogEndDistance, RS_get_skybox,
        RS_set_skybox, RS_get_reflectionIntensity, RS_set_reflectionIntensity;
inline MethodRef QS_get_shadows, QS_set_shadows, QS_get_antiAliasing, QS_set_antiAliasing,
        QS_get_pixelLightCount, QS_set_pixelLightCount, QS_get_shadowDistance, QS_set_shadowDistance,
        QS_get_masterTextureLimit, QS_set_masterTextureLimit, QS_get_anisotropicFiltering,
        QS_set_anisotropicFiltering, QS_get_skinWeights, QS_set_skinWeights;
// --- URP (Universal Render Pipeline): FG ignores legacy QualitySettings, retarget to URP asset
inline MethodRef GS_get_currentRenderPipeline, QS_get_renderPipeline;
inline MethodRef URP_get_msaaSampleCount, URP_set_msaaSampleCount,
        URP_get_shadowDistance, URP_set_shadowDistance,
        URP_get_maxAdditionalLightsCount, URP_set_maxAdditionalLightsCount,
        URP_get_supportsMainLightShadows, URP_set_supportsMainLightShadows,
        URP_get_supportsAdditionalLightShadows, URP_set_supportsAdditionalLightShadows,
        URP_get_supportsSoftShadows, URP_set_supportsSoftShadows,
        URP_get_mainLightRenderingMode, URP_set_mainLightRenderingMode,
        URP_get_additionalLightsRenderingMode, URP_set_additionalLightsRenderingMode,
        URP_get_shadowCascadeCount, URP_set_shadowCascadeCount,
        URP_get_renderScale, URP_set_renderScale,
        URP_get_supportsHDR, URP_set_supportsHDR;
inline MethodRef Mat_SetFloat_Str, Mat_GetFloat_Str, Mat_SetInt_Str, Mat_GetInt_Str;
inline MethodRef Shader_SetGlobalFloat, Shader_SetGlobalColor;
inline MethodRef CG_get_alpha, CG_set_alpha, CG_set_interactable, CG_set_blocksRaycasts;
inline MethodRef Screen_get_width, Screen_get_height, Screen_set_sleepTimeout;

inline void* fFog = nullptr;
inline bool hasUGUI = false;
inline bool hasXR = false;
inline bool hasLegacyInput = false;
inline bool xrPollerOk = false;
inline bool xrUsePoller = false;

using FnTryBool = bool (*)(uint64_t, void*, bool*);
using FnTryFloat = bool (*)(uint64_t, void*, float*);
using FnTryVec2 = bool (*)(uint64_t, void*, Vector2*);
using FnHaptic = bool (*)(uint64_t, uint32_t, float, float);
inline FnTryBool xrTryBool = nullptr;
inline FnTryFloat xrTryFloat = nullptr;
inline FnTryVec2 xrTryVec2 = nullptr;
inline FnHaptic xrHaptic = nullptr;
// Unity 6.x exposes TryGetFeatureValue_* as managed static methods taking
// (UInt64 deviceId, String usage, out value) instead of native icalls.
inline MethodRef XR_TryBoolManaged, XR_TryFloatManaged, XR_TryVec2Managed;

struct XRDevice { uint64_t deviceId; uint64_t pad; };

// ---------------------------------------------------------------------------
// Cached managed objects / helpers
// ---------------------------------------------------------------------------
inline std::unordered_map<const void*, void*> g_typeObjCache;
inline std::vector<GcHandle> g_typeObjHandles;
inline std::unordered_map<std::string, void*> g_pinnedStrings;

inline void* TypeObj(const void* cls) {
    if (!cls) return nullptr;
    auto it = g_typeObjCache.find(cls);
    if (it != g_typeObjCache.end()) return it->second;
    const void* type = api.class_get_type(cls);
    void* obj = type ? api.type_get_object(type) : nullptr;
    g_typeObjCache[cls] = obj;
    if (obj && api.gchandle_new) g_typeObjHandles.push_back(api.gchandle_new(obj, true));
    return obj;
}

inline void* PinnedString(const char* s) {
    if (!s) return nullptr;
    auto it = g_pinnedStrings.find(s);
    if (it != g_pinnedStrings.end()) return it->second;
    void* str = NewStringRaw(s);
    if (str && api.gchandle_new) api.gchandle_new(str, true);
    g_pinnedStrings[s] = str;
    return str;
}

// Allocates a managed System.Single[] and copies the values in. Returns nullptr if
// il2cpp_array_new or System.Single is unavailable.
inline void* NewFloatArray(const std::vector<float>& vals) {
    static void* cSingle = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        cSingle = FindClass("System", "Single");
    }
    if (!cSingle || !api.array_new || vals.empty()) return nullptr;
    void* arr = api.array_new(cSingle, vals.size());
    if (!arr) return nullptr;
    memcpy(reinterpret_cast<char*>(arr) + 0x20, vals.data(), vals.size() * sizeof(float));
    return arr;
}

inline void* Unbox(void* boxed) {
    if (!boxed) return nullptr;
    if (api.object_unbox) return api.object_unbox(boxed);
    return reinterpret_cast<char*>(boxed) + 0x10;
}

inline bool IsPlausibleObject(void* obj);

inline std::string NameOf(void* obj) {
    if (!obj || !IsPlausibleObject(obj) || !Obj_get_name.valid()) return "";
    void* s = CallI<void*>(Obj_get_name, obj);
    return ReadStringRaw(s);
}

inline bool IsAlive(void* obj) {
    if (!obj) return false;
    // v5.0 crash hardening: validate the managed object header BEFORE calling
    // Object.op_Equality. A stale/reused/freed wrapper pointer (seen after scene
    // changes, respawns and in noclip's component cache) otherwise crashes inside
    // libil2cpp or libunity when the runtime dereferences obj->klass.
    if (!IsPlausibleObject(obj)) return false;
    if (Obj_op_Equality.valid()) return !CallS<bool>(Obj_op_Equality, obj, nullptr);
    return true;
}

// v5.1.2: liveness check for objects whose managed wrapper is kept alive by a
// pinned GC handle (ESP pools/targets, noclip component caches, UI objects).
// The wrapper memory cannot be collected/reused, so we can skip the expensive
// /proc/self/maps header validation and only ask Unity whether the native
// object behind it is still alive (destroyed objects compare equal to null).
inline bool IsAlivePinned(void* obj) {
    if (!obj) return false;
    if (Obj_op_Equality.valid()) return !CallS<bool>(Obj_op_Equality, obj, nullptr);
    return true;
}

inline void Destroy(void* obj) {
    if (!obj || !IsPlausibleObject(obj)) return;
    if (Obj_Destroy.valid()) CallS<void>(Obj_Destroy, obj);
}

// Moves a root GameObject into Unity's DontDestroyOnLoad scene so it survives
// map/scene transitions (used by the injected UI root and overlay pools).
inline void DontDestroyOnLoad(void* obj) {
    if (!obj || !IsPlausibleObject(obj) || !Obj_DontDestroyOnLoad.valid()) return;
    CallS<void>(Obj_DontDestroyOnLoad, obj);
}

// Cheap native sanity check for managed-object pointers before passing them to
// Unity icalls. A stale/corrupt Transform pointer (seen in the wild as a value
// pointing into libil2cpp .bss) otherwise reaches libunity and crashes inside
// Transform.get_position/set_position. Every real IL2CPP object starts with a
// readable Il2CppClass* whose name pointer is a printable identifier.
// Ask the game's own IL2CPP runtime for the class name instead of reading a
// raw offset inside Il2CppClass: Unity 6 changed that layout, and a hardcoded
// name offset made every Transform check fail (menu stuck at scale 1, huge).
inline bool IsPlausibleObject(void* obj) {
    if (!obj || !IsReadableAddress(obj, 0x10)) return false;
    void* klass = nullptr;
    memcpy(&klass, obj, sizeof(klass));
    if (!klass || !IsReadableAddress(klass, 0x60)) return false;
    const char* name = api.class_get_name ? api.class_get_name(klass) : nullptr;
    if (!name || !IsReadableAddress(name, 2)) return false;
    unsigned char c0 = *reinterpret_cast<const unsigned char*>(name);
    return (c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z') || c0 == '_';
}

inline Vector3 GetPosition(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(0, 0, 0);
    return CallI<Vector3>(Tr_get_position, tr);
}
// Raw variants: callers guarantee tr/component is alive and pinned. Avoids the
// repeated IsPlausibleObject (/proc/self/maps + mutex) cost on hot render paths.
inline Vector3 GetPositionUnchecked(void* tr) { return CallI<Vector3>(Tr_get_position, tr); }
inline void SetPositionUnchecked(void* tr, Vector3 v) { CallI<void>(Tr_set_position, tr, v); }
inline void SetRotationUnchecked(void* tr, Quaternion q) { CallI<void>(Tr_set_rotation, tr, q); }
inline void SetLocalScaleUnchecked(void* tr, Vector3 v) { CallI<void>(Tr_set_localScale, tr, v); }
inline void SetPosition(void* tr, Vector3 v) {
    if (IsPlausibleObject(tr)) CallI<void>(Tr_set_position, tr, v);
}
inline Vector3 GetLocalPosition(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(0, 0, 0);
    return CallI<Vector3>(Tr_get_localPosition, tr);
}
inline void SetLocalPosition(void* tr, Vector3 v) {
    if (IsPlausibleObject(tr)) CallI<void>(Tr_set_localPosition, tr, v);
}
inline Quaternion GetRotation(void* tr) {
    if (!IsPlausibleObject(tr)) return Quaternion(0, 0, 0, 1);
    return CallI<Quaternion>(Tr_get_rotation, tr);
}
inline Quaternion GetRotationUnchecked(void* tr) { return CallI<Quaternion>(Tr_get_rotation, tr); }
inline void SetRotation(void* tr, Quaternion q) {
    if (IsPlausibleObject(tr)) CallI<void>(Tr_set_rotation, tr, q);
}
inline Quaternion GetLocalRotation(void* tr) {
    if (!IsPlausibleObject(tr)) return Quaternion(0, 0, 0, 1);
    return CallI<Quaternion>(Tr_get_localRotation, tr);
}
inline void SetLocalRotation(void* tr, Quaternion q) {
    if (IsPlausibleObject(tr)) CallI<void>(Tr_set_localRotation, tr, q);
}
inline Vector3 GetForward(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(0, 0, 1);
    return CallI<Vector3>(Tr_get_forward, tr);
}
inline Vector3 GetForwardUnchecked(void* tr) { return CallI<Vector3>(Tr_get_forward, tr); }
inline Vector3 GetRightUnchecked(void* tr) { return CallI<Vector3>(Tr_get_right, tr); }
inline Vector3 GetUpUnchecked(void* tr) { return CallI<Vector3>(Tr_get_up, tr); }
inline Vector3 GetRight(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(1, 0, 0);
    return CallI<Vector3>(Tr_get_right, tr);
}
inline Vector3 GetUp(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(0, 1, 0);
    return CallI<Vector3>(Tr_get_up, tr);
}
inline Vector3 GetLocalScale(void* tr) {
    if (!IsPlausibleObject(tr)) return Vector3(1, 1, 1);
    return CallI<Vector3>(Tr_get_localScale, tr);
}
inline void SetLocalScale(void* tr, Vector3 v) {
    if (IsPlausibleObject(tr)) CallI<void>(Tr_set_localScale, tr, v);
}
inline void* GetParent(void* tr) {
    if (!IsPlausibleObject(tr)) return nullptr;
    return Tr_get_parent.valid() ? CallI<void*>(Tr_get_parent, tr) : nullptr;
}
inline void SetParent(void* tr, void* parent) {
    if (IsPlausibleObject(tr) && IsPlausibleObject(parent) && Tr_SetParent.valid())
        CallI<void>(Tr_SetParent, tr, parent);
}
inline int ChildCount(void* tr) {
    if (!IsPlausibleObject(tr)) return 0;
    return CallI<int>(Tr_get_childCount, tr);
}
inline void* GetChild(void* tr, int i) {
    if (!IsPlausibleObject(tr)) return nullptr;
    return CallI<void*>(Tr_GetChild, tr, i);
}
inline Vector3 TransformPoint(void* tr, Vector3 p) {
    if (!IsPlausibleObject(tr)) return p;
    return CallI<Vector3>(Tr_TransformPoint, tr, p);
}
inline Vector3 InverseTransformPoint(void* tr, Vector3 p) {
    if (!IsPlausibleObject(tr)) return p;
    return CallI<Vector3>(Tr_InverseTransformPoint, tr, p);
}

inline void* CompTransform(void* comp) {
    if (!IsPlausibleObject(comp) || !Comp_get_transform.valid()) return nullptr;
    void* r = CallI<void*>(Comp_get_transform, comp);
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* CompGameObject(void* comp) {
    if (!IsPlausibleObject(comp) || !Comp_get_gameObject.valid()) return nullptr;
    void* r = CallI<void*>(Comp_get_gameObject, comp);
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* GOTransform(void* go) {
    if (!IsPlausibleObject(go) || !GO_get_transform.valid()) return nullptr;
    void* r = CallI<void*>(GO_get_transform, go);
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* GOGetComponent(void* go, const void* cls) {
    if (!IsPlausibleObject(go) || !cls || !GO_GetComponent.valid()) return nullptr;
    void* r = CallI<void*>(GO_GetComponent, go, TypeObj(cls));
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* CompGetComponent(void* comp, const void* cls) {
    if (!IsPlausibleObject(comp) || !cls || !Comp_GetComponent.valid()) return nullptr;
    void* r = CallI<void*>(Comp_GetComponent, comp, TypeObj(cls));
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* AddComponent(void* go, const void* cls) {
    if (!IsPlausibleObject(go) || !cls || !GO_AddComponent.valid()) return nullptr;
    void* r = CallI<void*>(GO_AddComponent, go, TypeObj(cls));
    return IsPlausibleObject(r) ? r : nullptr;
}
inline void* CreatePrimitive(int primitiveType) {
    if (!GO_CreatePrimitive.valid()) return nullptr;
    return CallS<void*>(GO_CreatePrimitive, primitiveType);
}
// Creates a plain empty GameObject (used for Long Arms hand proxies).
inline void* CreateEmptyGameObject(const char* name = nullptr) {
    if (!api.object_new || !cGameObject || !GO_Ctor0.valid()) return nullptr;
    void* go = api.object_new(cGameObject);
    if (!go) return nullptr;
    CallI<void>(GO_Ctor0, go);
    if (name && Obj_set_name.valid()) CallI<void>(Obj_set_name, go, NewStringRaw(name));
    return go;
}
inline void SetActive(void* go, bool active) {
    if (IsPlausibleObject(go) && GO_SetActive.valid()) CallI<void>(GO_SetActive, go, active);
}
inline void SetActiveUnchecked(void* go, bool active) {
    if (go && GO_SetActive.valid()) CallI<void>(GO_SetActive, go, active);
}
inline bool ActiveSelfUnchecked(void* go) {
    return (go && GO_get_activeSelf.valid()) ? CallI<bool>(GO_get_activeSelf, go) : false;
}
inline bool ActiveSelf(void* go) {
    return (IsPlausibleObject(go) && GO_get_activeSelf.valid()) ? CallI<bool>(GO_get_activeSelf, go) : false;
}

inline std::vector<void*> ArrayToVector(void* arr) {
    std::vector<void*> out;
    if (!arr) return out;
    uint32_t n = ArrayLength(arr);
    void** data = ArrayData(arr);
    if (!data) return out;
    if (n > 1048576) n = 1048576;
    out.reserve(n);
    for (uint32_t i = 0; i < n; i++) if (data[i]) out.push_back(data[i]);
    return out;
}

inline std::vector<void*> FilterPlausibleObjects(std::vector<void*> v) {
    std::vector<void*> out;
    out.reserve(v.size());
    for (void* o : v)
        if (o && IsPlausibleObject(o) && IsAlive(o)) out.push_back(o);
    return out;
}

// Scene-only FindObjectsOfType without the per-element /proc/self/maps filter.
// Used by the generic ESP fallback, which can see thousands of renderers; the
// scene arrays returned by Unity only contain live objects, and callers still
// validate anything they keep across frames. Never use this for Resources.
inline std::vector<void*> FindObjectsOfTypeUnfiltered(const void* cls) {
    if (!cls) return {};
    void* typeObj = TypeObj(cls);
    if (!typeObj) return {};
    if (Obj_FindObjectsOfType.valid()) return ArrayToVector(CallS<void*>(Obj_FindObjectsOfType, typeObj));
    if (Obj_FindObjectsByType3.valid()) return ArrayToVector(CallS<void*>(Obj_FindObjectsByType3, typeObj, 0, 0));
    if (Obj_FindObjectsByType.valid()) return ArrayToVector(CallS<void*>(Obj_FindObjectsByType, typeObj, 0));
    if (Obj_FindObjectsOfType2.valid()) return ArrayToVector(CallS<void*>(Obj_FindObjectsOfType2, typeObj, false));
    return {};
}

inline std::vector<void*> FindObjectsOfType(const void* cls) {
    if (!cls) return {};
    void* typeObj = TypeObj(cls);
    if (!typeObj) return {};
    if (Obj_FindObjectsOfType.valid()) return FilterPlausibleObjects(ArrayToVector(CallS<void*>(Obj_FindObjectsOfType, typeObj)));
    // Unity 6.2 (The Day It Began): only FindObjectsByType(Type, FindObjectsInactive, FindObjectsSortMode)
    // has a callable method pointer; the old 1-arg FindObjectsOfType(Type) is gone.
    if (Obj_FindObjectsByType3.valid()) return FilterPlausibleObjects(ArrayToVector(CallS<void*>(Obj_FindObjectsByType3, typeObj, 0, 0)));
    if (Obj_FindObjectsByType.valid()) return FilterPlausibleObjects(ArrayToVector(CallS<void*>(Obj_FindObjectsByType, typeObj, 0)));
    if (Obj_FindObjectsOfType2.valid()) return FilterPlausibleObjects(ArrayToVector(CallS<void*>(Obj_FindObjectsOfType2, typeObj, false)));
    // Last-resort cross-version fallback for builds where Object.FindObjectsOfType
    // is stripped or renamed: Resources.FindObjectsOfTypeAll(Type) still exists
    // in every Unity version. Includes assets/prefabs, so callers must treat the
    // results defensively (IsAlive checks are already used everywhere).
    if (Res_FindObjectsOfTypeAll.valid()) {
        auto v = ArrayToVector(CallS<void*>(Res_FindObjectsOfTypeAll, typeObj));
        std::vector<void*> scene;
        scene.reserve(v.size());
        for (void* o : v) if (o && IsPlausibleObject(o) && IsAlive(o)) scene.push_back(o);
        return scene;
    }
    return {};
}

// Filters an already-collected component list to those attached to go or its descendants.
// Unity 6 removed the non-generic GetComponentsInChildren(Type) overload, so callers
// that need to inspect many roots should fetch the scene list once and filter per root.
inline std::vector<void*> FilterInChildren(void* go, const std::vector<void*>& comps) {
    std::vector<void*> out;
    if (!go) return out;
    void* rootTr = GOTransform(go);
    if (!rootTr) return out;
    for (void* c : comps) {
        if (!c || !IsAlive(c)) continue;
        void* cgo = CompGameObject(c);
        if (!cgo || !IsAlive(cgo)) continue;
        if (cgo == go) { out.push_back(c); continue; }
        void* tr = GOTransform(cgo);
        for (int depth = 0; tr && depth < 128; depth++) {
            void* parent = GetParent(tr);
            if (!parent) break;
            if (parent == rootTr) { out.push_back(c); break; }
            tr = parent;
        }
    }
    return out;
}

inline std::vector<void*> GetComponentsInChildren(void* go, const void* cls) {
    if (!go || !cls) return {};
    // Do not call GameObject.GetComponentsInChildren(Type) directly: on Unity 6 it
    // resolves to a broken/removed binding and crashes inside libunity when invoked.
    // Always use the Type-scan + transform-ancestry filter path instead.
    return FilterInChildren(go, FindObjectsOfType(cls));
}

inline std::vector<void*> FindAllByName(const char* ns, const char* name) {
    void* cls = FindClass(ns, name);
    if (!cls) return {};
    return FindObjectsOfType(cls);
}
inline void* FindFirstByName(const char* ns, const char* name) {
    auto v = FindAllByName(ns, name);
    for (void* o : v) if (o && IsAlive(o)) return o;
    return nullptr;
}

// Instance field helpers (FindField walks base classes, so this works for inherited fields).
inline Vector3 GetInstVector3(void* inst, const void* cls, const char* field, Vector3 def = Vector3(0, 0, 0)) {
    void* f = FindField(cls, field);
    if (!inst || !f) return def;
    Vector3 v = def;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return def;
    return v;
}
inline void SetInstVector3(void* inst, const void* cls, const char* field, Vector3 v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}
inline float GetInstFloat(void* inst, const void* cls, const char* field, float def = 0.f) {
    void* f = FindField(cls, field);
    if (!inst || !f) return def;
    float v = def;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return def;
    return v;
}
inline void SetInstFloat(void* inst, const void* cls, const char* field, float v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}
inline bool GetInstBool(void* inst, const void* cls, const char* field, bool def = false) {
    void* f = FindField(cls, field);
    if (!inst || !f) return def;
    bool v = def;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return def;
    return v;
}
inline void SetInstBool(void* inst, const void* cls, const char* field, bool v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}
inline int GetInstInt(void* inst, const void* cls, const char* field, int def = 0) {
    void* f = FindField(cls, field);
    if (!inst || !f) return def;
    int v = def;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return def;
    return v;
}
inline void SetInstInt(void* inst, const void* cls, const char* field, int v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}
inline void* GetInstObject(void* inst, const void* cls, const char* field) {
    void* f = FindField(cls, field);
    if (!inst || !f || !IsPlausibleObject(inst)) return nullptr;
    // Only read fields declared as reference types. Value-type/struct fields are
    // smaller than a pointer and copying 8 bytes from them reads adjacent memory.
    if (api.field_get_type) {
        int k = ParseType(api.field_get_type(f)).kind;
        if (k != 0x0e && k != 0x12 && k != 0x14 && k != 0x15 && k != 0x1c && k != 0x1d)
            return nullptr;
    }
    void* v = nullptr;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return nullptr;
    return v;
}
inline void SetInstObject(void* inst, const void* cls, const char* field, void* v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}
inline Color GetInstColor(void* inst, const void* cls, const char* field, Color def = Color(1, 1, 1, 1)) {
    void* f = FindField(cls, field);
    if (!inst || !f) return def;
    Color v = def;
    if (!GetInstanceFieldRaw(inst, f, &v, sizeof(v))) return def;
    return v;
}
inline void SetInstColor(void* inst, const void* cls, const char* field, Color v) {
    void* f = FindField(cls, field);
    if (inst && f) SetInstanceFieldRaw(inst, f, &v, sizeof(v));
}

// ---------------------------------------------------------------------------
// Renderer / material helpers
// ---------------------------------------------------------------------------
inline void* sPropBaseColor = nullptr, *sPropColor = nullptr, *sPropTintColor = nullptr,
        *sPropEmissionColor = nullptr;

inline void RendSetEnabled(void* rend, bool enabled) {
    if (IsPlausibleObject(rend) && Rend_set_enabled.valid()) CallI<void>(Rend_set_enabled, rend, enabled);
}
inline bool RendGetEnabled(void* rend) {
    return (IsPlausibleObject(rend) && Rend_get_enabled.valid()) ? CallI<bool>(Rend_get_enabled, rend) : false;
}
inline void* RendGetMaterial(void* rend) {
    if (!IsPlausibleObject(rend) || !Rend_get_material.valid()) return nullptr;
    void* m = CallI<void*>(Rend_get_material, rend);
    return IsPlausibleObject(m) ? m : nullptr;
}
inline void* RendGetBounds(void* rend) {
    return nullptr;
}
inline Bounds GetBounds(void* rend) {
    if (!IsPlausibleObject(rend) || !Rend_get_bounds.valid()) return Bounds{};
    return CallI<Bounds>(Rend_get_bounds, rend);
}

inline void* PickColorProp(void* mat) {
    if (!IsPlausibleObject(mat)) return nullptr;
    if (Mat_HasProperty.valid()) {
        if (sPropBaseColor && CallI<bool>(Mat_HasProperty, mat, sPropBaseColor)) return sPropBaseColor;
        if (sPropColor && CallI<bool>(Mat_HasProperty, mat, sPropColor)) return sPropColor;
        if (sPropTintColor && CallI<bool>(Mat_HasProperty, mat, sPropTintColor)) return sPropTintColor;
        if (sPropEmissionColor && CallI<bool>(Mat_HasProperty, mat, sPropEmissionColor)) return sPropEmissionColor;
    }
    return sPropColor;
}

inline void SetMatColorProp(void* mat, void* prop, Color c) {
    if (!IsPlausibleObject(mat)) return;
    if (prop && Mat_SetColor_Str.valid()) {
        CallI<void>(Mat_SetColor_Str, mat, prop, c);
    } else if (Mat_set_color.valid()) {
        CallI<void>(Mat_set_color, mat, c);
    }
}

inline void SetMatColor(void* mat, Color c) {
    if (!IsPlausibleObject(mat)) return;
    SetMatColorProp(mat, PickColorProp(mat), c);
}

inline void SetMatColorPropUnchecked(void* mat, void* prop, Color c) {
    if (prop && Mat_SetColor_Str.valid()) CallI<void>(Mat_SetColor_Str, mat, prop, c);
    else if (Mat_set_color.valid()) CallI<void>(Mat_set_color, mat, c);
}
inline void SetMatColorUnchecked(void* mat, void* prop, Color c) {
    if (prop) SetMatColorPropUnchecked(mat, prop, c);
    else if (Mat_set_color.valid()) CallI<void>(Mat_set_color, mat, c);
}

inline void SetRendererColor(void* rend, Color c) {
    if (!IsPlausibleObject(rend)) return;
    void* mat = RendGetMaterial(rend);
    if (mat) SetMatColor(mat, c);
}

// ---------------------------------------------------------------------------
// Collider / Rigidbody / Physics / CharacterController
// ---------------------------------------------------------------------------
inline bool ColGetEnabled(void* col) {
    return (IsPlausibleObject(col) && Col_get_enabled.valid()) ? CallI<bool>(Col_get_enabled, col) : false;
}
inline void ColSetEnabled(void* col, bool v) {
    if (IsPlausibleObject(col) && Col_set_enabled.valid()) CallI<void>(Col_set_enabled, col, v);
}
inline void* ColGetAttachedRigidbody(void* col) {
    if (!IsPlausibleObject(col) || !Col_get_attachedRigidbody.valid()) return nullptr;
    void* r = CallI<void*>(Col_get_attachedRigidbody, col);
    return IsPlausibleObject(r) ? r : nullptr;
}

inline bool RBValid(void* rb) { return IsPlausibleObject(rb); }
inline Vector3 RBGetVelocity(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_velocity.valid()) ? CallI<Vector3>(RB_get_velocity, rb) : Vector3(0, 0, 0);
}
inline void RBSetVelocity(void* rb, Vector3 v) {
    if (IsPlausibleObject(rb) && RB_set_velocity.valid()) CallI<void>(RB_set_velocity, rb, v);
}
inline Vector3 RBGetAngularVelocity(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_angularVelocity.valid()) ? CallI<Vector3>(RB_get_angularVelocity, rb) : Vector3(0, 0, 0);
}
inline void RBSetAngularVelocity(void* rb, Vector3 v) {
    if (IsPlausibleObject(rb) && RB_set_angularVelocity.valid()) CallI<void>(RB_set_angularVelocity, rb, v);
}
inline Vector3 RBGetPosition(void* rb) {
    if (!IsPlausibleObject(rb)) return Vector3(0, 0, 0);
    if (RB_get_position.valid()) return CallI<Vector3>(RB_get_position, rb);
    return GetPosition(CompTransform(rb));
}
inline void RBSetPosition(void* rb, Vector3 v) {
    if (!IsPlausibleObject(rb)) return;
    if (RB_set_position.valid()) CallI<void>(RB_set_position, rb, v);
    else SetPosition(CompTransform(rb), v);
}
inline bool RBGetUseGravity(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_useGravity.valid()) ? CallI<bool>(RB_get_useGravity, rb) : false;
}
inline void RBSetUseGravity(void* rb, bool v) {
    if (IsPlausibleObject(rb) && RB_set_useGravity.valid()) CallI<void>(RB_set_useGravity, rb, v);
}
inline bool RBGetIsKinematic(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_isKinematic.valid()) ? CallI<bool>(RB_get_isKinematic, rb) : false;
}
inline void RBSetIsKinematic(void* rb, bool v) {
    if (IsPlausibleObject(rb) && RB_set_isKinematic.valid()) CallI<void>(RB_set_isKinematic, rb, v);
}
inline float RBGetMass(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_mass.valid()) ? CallI<float>(RB_get_mass, rb) : 0.f;
}
inline void RBSetMass(void* rb, float v) {
    if (IsPlausibleObject(rb) && RB_set_mass.valid()) CallI<void>(RB_set_mass, rb, v);
}
inline float RBGetDrag(void* rb) {
    if (!IsPlausibleObject(rb)) return 0.f;
    if (RB_get_drag.valid()) return CallI<float>(RB_get_drag, rb);
    if (RB_get_linearDamping.valid()) return CallI<float>(RB_get_linearDamping, rb);
    return 0.f;
}
inline void RBSetDrag(void* rb, float v) {
    if (!IsPlausibleObject(rb)) return;
    if (RB_set_drag.valid()) CallI<void>(RB_set_drag, rb, v);
    else if (RB_set_linearDamping.valid()) CallI<void>(RB_set_linearDamping, rb, v);
}
inline float RBGetAngularDrag(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_angularDrag.valid()) ? CallI<float>(RB_get_angularDrag, rb) : 0.f;
}
inline void RBSetAngularDrag(void* rb, float v) {
    if (IsPlausibleObject(rb) && RB_set_angularDrag.valid()) CallI<void>(RB_set_angularDrag, rb, v);
}
inline bool RBGetFreezeRotation(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_freezeRotation.valid()) ? CallI<bool>(RB_get_freezeRotation, rb) : false;
}
inline void RBSetFreezeRotation(void* rb, bool v) {
    if (IsPlausibleObject(rb) && RB_set_freezeRotation.valid()) CallI<void>(RB_set_freezeRotation, rb, v);
}
inline bool RBGetDetectCollisions(void* rb) {
    return (IsPlausibleObject(rb) && RB_get_detectCollisions.valid()) ? CallI<bool>(RB_get_detectCollisions, rb) : true;
}
inline void RBSetDetectCollisions(void* rb, bool v) {
    if (IsPlausibleObject(rb) && RB_set_detectCollisions.valid()) CallI<void>(RB_set_detectCollisions, rb, v);
}
inline void RBAddForce(void* rb, Vector3 force, int mode) {
    if (IsPlausibleObject(rb) && RB_AddForce.valid()) CallI<void>(RB_AddForce, rb, force, mode);
}
inline void RBSleep(void* rb) { if (IsPlausibleObject(rb) && RB_Sleep.valid()) CallI<void>(RB_Sleep, rb); }
inline void RBWakeUp(void* rb) { if (IsPlausibleObject(rb) && RB_WakeUp.valid()) CallI<void>(RB_WakeUp, rb); }
inline void RBMovePosition(void* rb, Vector3 v) {
    if (IsPlausibleObject(rb) && RB_MovePosition.valid()) CallI<void>(RB_MovePosition, rb, v);
}

inline Vector3 PhysGetGravity() { return CallS<Vector3>(Phys_get_gravity); }
inline void PhysSetGravity(Vector3 g) { CallS<void>(Phys_set_gravity, g); }

inline bool PhysicsRaycast(Vector3 origin, Vector3 dir, RaycastHit& hit, float maxDist, int mask = -5, int query = 1) {
    memset(&hit, 0, sizeof(hit));
    if (Phys_Raycast6.valid()) {
        return CallS<bool>(Phys_Raycast6, origin, dir, &hit, maxDist, mask, query);
    }
    if (Phys_Raycast4.valid()) {
        return CallS<bool>(Phys_Raycast4, origin, dir, &hit, maxDist);
    }
    return false;
}

inline std::vector<void*> PhysicsOverlapSphere(Vector3 pos, float radius) {
    if (!Phys_OverlapSphere.valid()) return {};
    return ArrayToVector(CallS<void*>(Phys_OverlapSphere, pos, radius));
}

inline int CCMove(void* cc, Vector3 motion) {
    return (IsPlausibleObject(cc) && CC_Move.valid()) ? CallI<int>(CC_Move, cc, motion) : 0;
}
inline bool CCSimpleMove(void* cc, Vector3 speed) {
    return (IsPlausibleObject(cc) && CC_SimpleMove.valid()) ? CallI<bool>(CC_SimpleMove, cc, speed) : false;
}
inline bool CCGetDetectCollisions(void* cc) {
    return (IsPlausibleObject(cc) && CC_get_detectCollisions.valid()) ? CallI<bool>(CC_get_detectCollisions, cc) : true;
}
inline void CCSetDetectCollisions(void* cc, bool v) {
    if (IsPlausibleObject(cc) && CC_set_detectCollisions.valid()) CallI<void>(CC_set_detectCollisions, cc, v);
}
inline void CCSetOverlapRecovery(void* cc, bool v) {
    if (IsPlausibleObject(cc) && CC_set_enableOverlapRecovery.valid()) CallI<void>(CC_set_enableOverlapRecovery, cc, v);
}
inline bool CCGetOverlapRecovery(void* cc) {
    return (IsPlausibleObject(cc) && CC_get_enableOverlapRecovery.valid()) ? CallI<bool>(CC_get_enableOverlapRecovery, cc) : true;
}

// ---------------------------------------------------------------------------
// Camera
// ---------------------------------------------------------------------------
inline void* CamGetMain() { return Cam_get_main.valid() ? CallS<void*>(Cam_get_main) : nullptr; }
inline Ray CamScreenPointToRay(void* cam, Vector3 screenPos) {
    return CallI<Ray>(Cam_ScreenPointToRay, cam, screenPos);
}

// ---------------------------------------------------------------------------
// Time / Application
// ---------------------------------------------------------------------------
inline float TimeDelta() { return CallS<float>(Time_get_deltaTime); }
inline float TimeUnscaledDelta() {
    return Time_get_unscaledDeltaTime.valid() ? CallS<float>(Time_get_unscaledDeltaTime) : TimeDelta();
}
inline float TimeNow() { return CallS<float>(Time_get_time); }
inline float TimeUnscaledNow() {
    return Time_get_unscaledTime.valid() ? CallS<float>(Time_get_unscaledTime) : TimeNow();
}
inline float TimeRealtime() { return CallS<float>(Time_get_realtimeSinceStartup); }
inline int TimeFrameCount() { return Time_get_frameCount.valid() ? CallS<int>(Time_get_frameCount) : -1; }
inline float GetTimeScale() { return CallS<float>(Time_get_timeScale); }
inline void SetTimeScale(float v) { CallS<void>(Time_set_timeScale, v); }
inline float GetFixedDelta() { return CallS<float>(Time_get_fixedDeltaTime); }
inline void SetFixedDelta(float v) { CallS<void>(Time_set_fixedDeltaTime, v); }

inline std::string AppString(const MethodRef& m) {
    if (!m.valid()) return "";
    return ReadStringRaw(CallS<void*>(m));
}
inline int AppGetTargetFrameRate() {
    return App_get_targetFrameRate.valid() ? CallS<int>(App_get_targetFrameRate) : -1;
}
inline void AppSetTargetFrameRate(int v) {
    if (App_set_targetFrameRate.valid()) CallS<void>(App_set_targetFrameRate, v);
}

// ---------------------------------------------------------------------------
// UGUI / Text / TextMesh / LineRenderer / misc
// ---------------------------------------------------------------------------
inline void SetTextColor(void* text, Color c) {
    if (text && Text_set_color.valid()) CallI<void>(Text_set_color, text, c);
}
inline void SetTextString(void* text, const std::string& s) {
    if (text && Text_set_text.valid()) CallI<void>(Text_set_text, text, NewStringRaw(s.c_str()));
}

inline void RT_Set(Vector2 v, const MethodRef& m, void* rt) {
    if (rt && m.valid()) CallI<void>(m, rt, v);
}

inline float ALGetVolume() {
    return AL_get_volume.valid() ? CallS<float>(AL_get_volume) : 1.f;
}
inline void ALSetVolume(float v) {
    if (AL_set_volume.valid()) CallS<void>(AL_set_volume, v);
}

// ---------------------------------------------------------------------------
// XR
// ---------------------------------------------------------------------------
inline bool XRTryBool(uint64_t deviceId, void* featureName, bool& out) {
    if (!deviceId || !featureName) return false;
    if (XR_TryBoolManaged.valid()) {
        bool value = false;
        if (!CallS<bool>(XR_TryBoolManaged, (uint64_t) deviceId, featureName, &value)) return false;
        out = value;
        return true;
    }
    if (!xrTryBool) return false;
    bool value = false;
    if (!xrTryBool(deviceId, featureName, &value)) return false;
    out = value;
    return true;
}
inline bool XRTryFloat(uint64_t deviceId, void* featureName, float& out) {
    if (!deviceId || !featureName) return false;
    if (XR_TryFloatManaged.valid()) {
        float value = 0.f;
        if (!CallS<bool>(XR_TryFloatManaged, (uint64_t) deviceId, featureName, &value)) return false;
        out = value;
        return true;
    }
    if (!xrTryFloat) return false;
    float value = 0.f;
    if (!xrTryFloat(deviceId, featureName, &value)) return false;
    out = value;
    return true;
}
inline bool XRTryVec2(uint64_t deviceId, void* featureName, Vector2& out) {
    if (!deviceId || !featureName) return false;
    if (XR_TryVec2Managed.valid()) {
        Vector2 value{};
        if (!CallS<bool>(XR_TryVec2Managed, (uint64_t) deviceId, featureName, &value)) return false;
        out = value;
        return true;
    }
    if (!xrTryVec2) return false;
    Vector2 value{};
    if (!xrTryVec2(deviceId, featureName, &value)) return false;
    out = value;
    return true;
}

// ControllerInputPoller wrappers. XRNode is a plain int enum (LeftHand=4, RightHand=5, Head=3).
// These are static managed methods, so CallS invokes them directly with no instance.
inline bool XRNodeBool(const MethodRef& m, int node) {
    return (m.valid()) ? CallS<bool>(m, node) : false;
}
inline float XRNodeFloat(const MethodRef& m, int node) {
    return (m.valid()) ? CallS<float>(m, node) : 0.f;
}
inline Vector2 XRNodeVec2(const MethodRef& m, int node) {
    return (m.valid()) ? CallS<Vector2>(m, node) : Vector2(0.f, 0.f);
}
inline Vector3 XRNodeVec3(const MethodRef& m, int node) {
    return (m.valid()) ? CallS<Vector3>(m, node) : Vector3(0.f, 0.f, 0.f);
}
inline Quaternion XRNodeQuat(const MethodRef& m, int node) {
    return (m.valid()) ? CallS<Quaternion>(m, node) : Identity();
}

// ---------------------------------------------------------------------------
// Legacy Input (invoked through il2cpp_runtime_invoke for safety)
// ---------------------------------------------------------------------------
inline bool g_inputBroken = false;

inline bool InputRuntimeCall(const MethodRef& m, void** params, void* outBoxed) {
    if (g_inputBroken || !m.valid()) return false;
    void* exc = nullptr;
    void* ret = RuntimeInvoke(m, nullptr, params, &exc);
    if (exc) { g_inputBroken = true; return false; }
    (void) outBoxed;
    (void) ret;
    return true;
}

inline bool InputMousePosition(Vector3& out) {
    if (g_inputBroken || !Input_get_mousePosition.valid()) return false;
    void* exc = nullptr;
    void* ret = RuntimeInvoke(Input_get_mousePosition, nullptr, nullptr, &exc);
    if (exc) { g_inputBroken = true; return false; }
    if (!ret) return false;
    void* data = Unbox(ret);
    if (!data) return false;
    memcpy(&out, data, sizeof(Vector3));
    return true;
}
inline bool InputMouseButton(int button, int which, bool& out) {
    const MethodRef& m = which == 0 ? Input_GetMouseButton : (which == 1 ? Input_GetMouseButtonDown : Input_GetMouseButtonUp);
    if (g_inputBroken || !m.valid()) return false;
    int b = button;
    void* params[1] = {&b};
    void* exc = nullptr;
    void* ret = RuntimeInvoke(m, nullptr, params, &exc);
    if (exc) { g_inputBroken = true; return false; }
    out = ret ? *reinterpret_cast<uint8_t*>(Unbox(ret)) != 0 : false;
    return true;
}
inline bool InputKey(int keyCode, const MethodRef& m, bool& out) {
    if (g_inputBroken || !m.valid()) return false;
    int k = keyCode;
    void* params[1] = {&k};
    void* exc = nullptr;
    void* ret = RuntimeInvoke(m, nullptr, params, &exc);
    if (exc) { g_inputBroken = true; return false; }
    out = ret ? *reinterpret_cast<uint8_t*>(Unbox(ret)) != 0 : false;
    return true;
}
inline bool InputTouchCount(int& out) {
    if (g_inputBroken || !Input_get_touchCount.valid()) return false;
    void* exc = nullptr;
    void* ret = RuntimeInvoke(Input_get_touchCount, nullptr, nullptr, &exc);
    if (exc) { g_inputBroken = true; return false; }
    out = ret ? *reinterpret_cast<int32_t*>(Unbox(ret)) : 0;
    return true;
}

// ---------------------------------------------------------------------------
// Extra runtime helpers
// ---------------------------------------------------------------------------
inline XRDevice GetXRDevice(int node) {
    XRDevice d{0, 0};
    if (XR_GetDeviceAtXRNode.valid()) d = CallS<XRDevice>(XR_GetDeviceAtXRNode, node);
    return d;
}

inline void SetGraphicColor(void* graphic, Color c) {
    if (graphic && Text_set_color.valid()) CallI<void>(Text_set_color, graphic, c);
}

inline void SetGraphicRaycastTarget(void* graphic, bool v) {
    if (graphic && Text_set_raycastTarget.valid()) CallI<void>(Text_set_raycastTarget, graphic, v);
}

inline Color ColLerp(Color a, Color b, float t) {
    if (t < 0.f) t = 0.f;
    if (t > 1.f) t = 1.f;
    return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}
inline Color ColAlpha(Color c, float a) { c.a = a; return c; }
inline Color ColScale(Color c, float s) { return Color(c.r * s, c.g * s, c.b * s, c.a); }

inline void* AddCanvasGroup(void* go) {
    if (!go || !cCanvasGroup) return nullptr;
    return AddComponent(go, cCanvasGroup);
}
inline void SetCanvasGroupAlpha(void* cg, float a) {
    if (cg && CG_set_alpha.valid()) CallI<void>(CG_set_alpha, cg, a);
}

inline std::vector<void*> FindAudioSources() {
    if (!cAudioSource) return {};
    return FindObjectsOfType(cAudioSource);
}

inline void* InstantiateObject(void* obj) {
    if (!obj || !Obj_Instantiate.valid()) return nullptr;
    return CallS<void*>(Obj_Instantiate, obj);
}
inline void* InstantiateObjectAt(void* obj, Vector3 pos, Quaternion rot) {
    if (!obj) return nullptr;
    if (Obj_InstantiateAt.valid()) return CallS<void*>(Obj_InstantiateAt, obj, pos, rot);
    return InstantiateObject(obj);
}
inline void SetMatFloat(void* mat, const char* name, float v) {
    if (!mat || !name || !Mat_SetFloat_Str.valid()) return;
    CallI<void>(Mat_SetFloat_Str, mat, PinnedString(name), v);
}
inline void SetMatInt(void* mat, const char* name, int v) {
    if (!mat || !name || !Mat_SetInt_Str.valid()) return;
    CallI<void>(Mat_SetInt_Str, mat, PinnedString(name), v);
}
// Unity 6 maps Material.SetInt to SetInteger, which no longer updates Float shader
// properties (Hidden/Internal-Colored's _ZTest/_ZWrite/_SrcBlend/_DstBlend etc.).
// Always write both Float and Int so through-wall render states actually change.
inline void SetMatNum(void* mat, const char* name, float f) {
    if (!mat || !name) return;
    if (Mat_SetFloat_Str.valid()) CallI<void>(Mat_SetFloat_Str, mat, PinnedString(name), f);
    if (Mat_SetInt_Str.valid()) CallI<void>(Mat_SetInt_Str, mat, PinnedString(name), (int) f);
}
inline float GetMatFloat(void* mat, const char* name, float def = 0.f) {
    if (!mat || !name || !Mat_GetFloat_Str.valid()) return def;
    return CallI<float>(Mat_GetFloat_Str, mat, PinnedString(name));
}

inline void* RuntimeInvokeStatic(const MethodRef& m, void** args) {
    if (!m.valid() || !m.info || !api.runtime_invoke) return nullptr;
    void* exc = nullptr;
    void* ret = api.runtime_invoke(m.info, nullptr, args, &exc);
    return exc ? nullptr : ret;
}

inline void* ResGetBuiltin(const void* cls, const char* name) {
    if (!Res_GetBuiltinResource.valid() || !cls || !name) return nullptr;
    void* typeObj = TypeObj(cls);
    void* str = NewStringRaw(name);
    return CallS<void*>(Res_GetBuiltinResource, typeObj, str);
}

inline void* FontCreateDynamic(const char* fontName, int size) {
    if (!Font_CreateDynamic.valid() || !fontName) return nullptr;
    void* n = NewStringRaw(fontName);
    return CallS<void*>(Font_CreateDynamic, n, size);
}

inline void* NewMaterialWithShader(void* shader) {
    if (!cMaterial || !shader || !Mat_ctor_shader.valid() || !api.object_new) return nullptr;
    void* mat = api.object_new(cMaterial);
    if (!mat) return nullptr;
    CallI<void>(Mat_ctor_shader, mat, shader);
    return mat;
}

// Raw layouts for Sprite.Create / Sprite.border IL2CPP interop (UnityEngine.Rect / Vector4).
struct URectVal { float x, y, width, height; };
struct UVec4Val { float x, y, z, w; };

// Builds a 48x48 RGBA32 texture with an antialiased rounded-rect alpha mask and
// converts it to a 9-sliced Sprite (100 PPU, 16px border, 14px corner radius).
// Fearing Gorilla's runtime does not expose the builtin UI/Skin sprites, so this
// is the reliable source for Rounded/Glass/Neon/Compact style panels.
inline void* MakeProceduralRoundedSprite() {
    if (!cTexture2D || !cSprite || !cColor || !api.object_new || !api.array_new ||
        !Tex_SetPixels.valid() || !Sprite_Create.valid() || (!Tex_ctor4.valid() && !Tex_ctor2.valid()))
        return nullptr;
    const int S = 48, R = 14, B = 16;
    void* tex = api.object_new(cTexture2D);
    if (!tex) return nullptr;
    const int rgba32 = 4; // UnityEngine.TextureFormat.RGBA32
    if (Tex_ctor4.valid()) CallI<void>(Tex_ctor4, tex, S, S, rgba32, false);
    else CallI<void>(Tex_ctor2, tex, S, S);
    void* arr = api.array_new(cColor, (size_t)(S * S));
    if (!arr) return nullptr;
    Color* px = reinterpret_cast<Color*>(reinterpret_cast<char*>(arr) + 0x20);
    const float half = S * 0.5f;
    const float inner = half - (float) R;
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float dx = std::fabs((x + 0.5f) - half) - inner;
            float dy = std::fabs((y + 0.5f) - half) - inner;
            if (dx < 0.f) dx = 0.f;
            if (dy < 0.f) dy = 0.f;
            float dist = std::sqrt(dx * dx + dy * dy) - (float) R;
            float a = 0.5f - dist;
            if (a < 0.f) a = 0.f;
            if (a > 1.f) a = 1.f;
            px[y * S + x] = Color(1.f, 1.f, 1.f, a);
        }
    }
    CallI<void>(Tex_SetPixels, tex, arr);
    if (Tex_Apply2.valid()) CallI<void>(Tex_Apply2, tex, false, false);
    else if (Tex_Apply1.valid()) CallI<void>(Tex_Apply1, tex, false);
    else if (Tex_Apply0.valid()) CallI<void>(Tex_Apply0, tex);
    URectVal rect{0.f, 0.f, (float) S, (float) S};
    Vector2 pivot{0.5f, 0.5f};
    UVec4Val border{(float) B, (float) B, (float) B, (float) B};
    void* spr = CallS<void*>(Sprite_Create, tex, rect, pivot, 100.f, (uint32_t) 0, (int) 0, border);
    if (!spr) {
        Log("procedural rounded sprite: Sprite.Create returned null");
        return nullptr;
    }
    if (api.gchandle_new) {
        api.gchandle_new(tex, true);
        api.gchandle_new(spr, true);
    }
    if (Sprite_get_border.valid()) {
        UVec4Val b = CallI<UVec4Val>(Sprite_get_border, spr);
        Log("rounded UI sprite: procedural 48px r14 border %.1f/%.1f/%.1f/%.1f spr=%p",
            b.x, b.y, b.z, b.w, spr);
    } else {
        Log("rounded UI sprite: procedural 48px r14 (border getter unavailable) spr=%p", spr);
    }
    return spr;
}

// Built-in 9-sliced rounded UI sprite used by the Rounded/Glass/Neon/Compact menu styles.
inline void* GetRoundedSprite() {
    static void* cached = nullptr;
    static bool tried = false;
    if (tried) return cached;
    tried = true;
    cached = MakeProceduralRoundedSprite();
    if (cached) return cached;
    if (!cSprite || !Res_GetBuiltinResource.valid()) return cached;
    const char* names[] = {"UI/Skin/UISprite.psd", "UI/Skin/Background.psd", "UI/Skin/Knob.psd"};
    for (const char* n : names) {
        void* s = ResGetBuiltin(cSprite, n);
        if (s) { cached = s; Log("rounded UI sprite: builtin %s", n); break; }
    }
    if (!cached) Log("rounded UI sprite unavailable");
    return cached;
}

inline void* GetOverlayShader() {
    static void* cached = nullptr;
    static bool tried = false;
    if (tried) return cached;
    tried = true;
    if (!Shader_Find.valid()) return cached;
    // Prefer URP-capable shaders. Built-in GUI/Text, Unlit and Standard materials are
    // not rendered by the URP pipeline (Fearing Gorilla), which made ESP markers,
    // tracers, pointer dot/line and spawned primitives invisible.
    const char* names[] = {
            "Universal Render Pipeline/Unlit",
            "Universal Render Pipeline/Lit",
            "Universal Render Pipeline/Particles/Unlit",
            "Sprites/Default",
            "UI/Default",
            "Unlit/Color",
            "GUI/Text Shader",
            "Standard"
    };
    for (const char* n : names) {
        void* s = CallS<void*>(Shader_Find, NewStringRaw(n));
        if (s) { cached = s; Log("line shader: %s", n); break; }
    }
    if (!cached) Log("no usable overlay shader found");
    return cached;
}
inline void* GetLineShader() { return GetOverlayShader(); }

// Creates a fresh per-object overlay material so markers/lines can each carry their own color.
// Raw = no implicit GC pin; callers that keep the material must pin it once.
inline void* CreateLineMaterialRaw() {
    void* shader = GetOverlayShader();
    if (!shader) return nullptr;
    void* mat = NewMaterialWithShader(shader);
    if (mat) SetMatColor(mat, Color(1, 1, 1, 1));
    return mat;
}
inline void* CreateLineMaterial() {
    void* mat = CreateLineMaterialRaw();
    if (mat && api.gchandle_new) api.gchandle_new(mat, true);
    return mat;
}

// Creates and assigns a URP-compatible overlay material via sharedMaterial (no instancing).
inline void* AssignOverlayMaterial(void* rend, Color c) {
    if (!rend) return nullptr;
    void* mat = CreateLineMaterial();
    if (!mat) return nullptr;
    SetMatColor(mat, c);
    if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, rend, mat);
    else SetRendererColor(rend, c);
    return mat;
}

// Cached pixel palette (0 reserved for neutral platforms): avoids leaking one pinned material
// per spawned fun object / confetti piece while staying URP-visible.
inline void* GetCachedOverlayMaterial(int slot, Color c) {
    static void* mats[16] = {};
    if (slot < 0) slot = 0;
    if (slot > 15) slot = 15;
    if (!mats[slot] || !IsAlive(mats[slot])) {
        void* mat = CreateLineMaterial();
        if (!mat) return nullptr;
        mats[slot] = mat;
    }
    SetMatColor(mats[slot], c);
    return mats[slot];
}
inline void* AssignCachedOverlayMaterial(void* rend, int slot, Color c) {
    if (!rend) return nullptr;
    void* mat = GetCachedOverlayMaterial(slot, c);
    if (!mat) { SetRendererColor(rend, c); return nullptr; }
    if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, rend, mat);
    else SetRendererColor(rend, c);
    return mat;
}

// ---------------------------------------------------------------------------
// Through-wall / cham material helpers (v3.6)
// The old build used GUI/Text Shader for chams/markers; it exposes no _ZTest
// property and did not render correctly on URP mesh renderers (tracers used
// URP/Unlit and worked). We now:
//   1. Pick an actual through-wall shader with a writable _ZTest property
//      (Hidden/Internal-Colored or any loaded shader exposing _ZTest + color +
//      blending), probing Shader.Find names and Resources.FindObjectsOfTypeAll.
//   2. If no _ZTest shader exists, fall back to the known-good URP Unlit
//      overlay material (visible chams; never GUI/Text).
//   3. Keep markers/tracers on the proven URP Unlit overlay path.
// ---------------------------------------------------------------------------
inline bool MatHasProp(void* mat, const char* name) {
    if (!mat || !Mat_HasProperty.valid() || !name) return false;
    return CallI<bool>(Mat_HasProperty, mat, PinnedString(name));
}

inline bool& ChamShaderThroughWallFlag() {
    static bool throughWall = false;
    return throughWall;
}
inline std::string& ChamShaderNameRef() {
    static std::string name;
    return name;
}
inline bool ChamMaterialThroughWall() { return ChamShaderThroughWallFlag(); }

inline bool ChamShaderNameExcluded(const std::string& nm) {
    if (nm.empty()) return true;
    static const char* bad[] = {
            "Skybox", "UI/", "Canvas", "Cursor", "Graphic", "TextMeshPro", "TMP/",
            "DOTS", "HDRP", "Shader Graphs", "InternalError", "Gizmo", "Debug",
            "Blit", "PostProcess", "Post-processing", "Terrain", "SpeedTree",
            "Nature/", "Trail", "Line", "Sprite Mask"
    };
    for (const char* b : bad) if (nm.find(b) != std::string::npos) return true;
    return false;
}

// Scores a shader for use as an ESP cham material. Returns false when the
// shader has no usable color property or is an unrelated UI/effect shader.
inline bool ProbeChamShader(void* sh, bool& ztest, bool& blend, int& score) {
    ztest = false;
    blend = false;
    score = -100000;
    if (!sh || !IsAlive(sh)) return false;
    std::string nm = NameOf(sh);
    if (ChamShaderNameExcluded(nm)) return false;
    void* mat = NewMaterialWithShader(sh);
    if (!mat) return false;
    bool hasColor = MatHasProp(mat, "_Color") || MatHasProp(mat, "_BaseColor") ||
                    MatHasProp(mat, "_TintColor");
    bool zt = MatHasProp(mat, "_ZTest");
    bool zw = MatHasProp(mat, "_ZWrite");
    bool bl = MatHasProp(mat, "_SrcBlend") || MatHasProp(mat, "_DstBlend") ||
              MatHasProp(mat, "_Blend") || MatHasProp(mat, "_Surface");
    bool tex = MatHasProp(mat, "_MainTex") || MatHasProp(mat, "_BaseMap");
    if (Obj_Destroy.valid()) CallS<void>(Obj_Destroy, mat);
    if (!hasColor) return false;
    int s = 300;
    if (zt) s += 1000;
    if (zw) s += 80;
    if (bl) s += 60;
    if (!tex) s += 20;
    if (nm == "Hidden/Internal-Colored") s += 600;
    else if (nm.rfind("Hidden/", 0) == 0) s += 100;
    if (nm.rfind("Universal Render Pipeline/", 0) == 0) s += 150;
    if (nm.find("Unlit") != std::string::npos || nm.find("unlit") != std::string::npos) s += 40;
    if (nm.find("Text") != std::string::npos || nm.find("GUI") != std::string::npos) s -= 500;
    ztest = zt;
    blend = bl;
    score = s;
    return true;
}

inline double ChamProbeNowSec() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Selects a through-wall shader when one is loaded; games often load their gameplay
// shaders after our first ESP frame, so a failed probe is retried every ~2.5s instead
// of permanently caching the visible-only fallback.
inline void* GetChamShader() {
    static void* cached = nullptr;
    static bool cachedThroughWall = false;
    static double nextProbeAt = 0.0;
    static bool loggedFallback = false;
    static std::string loggedName;
    if (cached && cachedThroughWall) return cached;
    double now = ChamProbeNowSec();
    if (cached && now < nextProbeAt) return cached;
    nextProbeAt = now + 2.5;
    bool canProbe = cMaterial && Mat_HasProperty.valid() && Mat_ctor_shader.valid();
    size_t probed = 0, ztestCount = 0;
    if (canProbe) {
        int bestScore = -100000;
        void* bestShader = nullptr;
        std::string bestName;
        int bestBlend = 0;
        std::vector<void*> seen;
        auto consider = [&](void* sh) {
            if (!sh) return;
            for (void* p : seen) if (p == sh) return;
            seen.push_back(sh);
            probed++;
            bool zt = false, bl = false;
            int sc = -100000;
            if (!ProbeChamShader(sh, zt, bl, sc)) return;
            if (zt) ztestCount++;
            std::string nm = NameOf(sh);
            // Through-wall mode requires a writable _ZTest + a color property.
            // Blend/surface control is strongly preferred (keeps the cham translucent
            // instead of filling the body/screen with a solid color).
            if (zt && sc > bestScore) {
                bestScore = sc;
                bestShader = sh;
                bestName = nm;
                bestBlend = bl ? 1 : 0;
            }
            if (zt && ztestCount <= 8)
                Log("cham candidate: %s _ZTest=%d blend=%d score=%d", nm.c_str(), 1, bl ? 1 : 0, sc);
        };
        if (Shader_Find.valid()) {
            const char* curated[] = {
                    "Hidden/Internal-Colored",
                    "Universal Render Pipeline/Unlit",
                    "Universal Render Pipeline/Particles/Unlit",
                    "Universal Render Pipeline/Lit",
                    "Sprites/Default",
                    "UI/Default",
                    "GUI/Text Shader",
                    "Unlit/Color",
                    "Unlit/Transparent",
                    "Standard"
            };
            for (const char* n : curated) consider(CallS<void*>(Shader_Find, NewStringRaw(n)));
        }
        if (!bestShader && Res_FindObjectsOfTypeAll.valid() && cShader) {
            void* arr = CallS<void*>(Res_FindObjectsOfTypeAll, TypeObj(cShader));
            size_t scanned = 0;
            for (void* sh : ArrayToVector(arr)) {
                consider(sh);
                if (++scanned >= 1024) break;
            }
        }
        if (bestShader) {
            cached = bestShader;
            cachedThroughWall = true;
            ChamShaderThroughWallFlag() = true;
            ChamShaderNameRef() = bestName;
            if (loggedName != bestName || !loggedFallback) {
                loggedName = bestName;
                loggedFallback = false;
                Log("cham shader: %s (%p) throughWall=1 score=%d blend=%d probed=%zu ztestCands=%zu",
                    bestName.c_str(), cached, bestScore, bestBlend, probed, ztestCount);
            }
            return cached;
        }
    }
    void* fb = GetOverlayShader();
    cached = fb;
    cachedThroughWall = false;
    ChamShaderThroughWallFlag() = false;
    ChamShaderNameRef() = fb ? NameOf(fb) : "";
    if (!loggedFallback) {
        loggedFallback = true;
        Log("cham shader: no _ZTest shader found yet (probed=%zu ztestCands=%zu) - using overlay fallback '%s' (retrying)",
            probed, ztestCount, ChamShaderNameRef().empty() ? "none" : ChamShaderNameRef().c_str());
    }
    return cached;
}
inline void ConfigureChamMaterial(void* mat) {
    if (!mat) return;
    // Hidden/Internal-Colored and URP shaders declare these as Float properties.
    // Unity 6's Material.SetInt only writes Integer properties, so write both float
    // and int (SetMatNum) to make ZTest=Always actually take effect through walls.
    if (MatHasProp(mat, "_ZTest")) SetMatNum(mat, "_ZTest", 8.f);        // CompareFunction.Always
    if (MatHasProp(mat, "_ZWrite")) SetMatNum(mat, "_ZWrite", 0.f);
    if (MatHasProp(mat, "_Cull")) SetMatNum(mat, "_Cull", 0.f);          // CullMode.Off
    if (MatHasProp(mat, "_ZBias")) SetMatNum(mat, "_ZBias", 0.f);
    if (MatHasProp(mat, "_Surface")) SetMatNum(mat, "_Surface", 1.f);    // URP transparent
    if (MatHasProp(mat, "_Blend")) SetMatNum(mat, "_Blend", 0.f);        // URP alpha blend
    if (MatHasProp(mat, "_SrcBlend")) SetMatNum(mat, "_SrcBlend", 5.f);  // SrcAlpha
    if (MatHasProp(mat, "_DstBlend")) SetMatNum(mat, "_DstBlend", 10.f); // OneMinusSrcAlpha
    if (MatHasProp(mat, "_SrcBlendAlpha")) SetMatNum(mat, "_SrcBlendAlpha", 1.f);
    if (MatHasProp(mat, "_DstBlendAlpha")) SetMatNum(mat, "_DstBlendAlpha", 10.f);
    if (MatHasProp(mat, "_AlphaClip")) SetMatNum(mat, "_AlphaClip", 0.f);
    if (MatHasProp(mat, "_Cutoff")) SetMatNum(mat, "_Cutoff", 0.f);
    if (Mat_EnableKeyword.valid()) {
        if (MatHasProp(mat, "_Surface") || MatHasProp(mat, "_Blend"))
            CallI<void>(Mat_EnableKeyword, mat, PinnedString("_SURFACE_TYPE_TRANSPARENT"));
    }
    if (Mat_DisableKeyword.valid() && MatHasProp(mat, "_AlphaClip"))
        CallI<void>(Mat_DisableKeyword, mat, PinnedString("_ALPHATEST_ON"));
    if (Mat_set_renderQueue.valid()) CallI<void>(Mat_set_renderQueue, mat, 4000); // transparent queue, drawn after world
    if (Obj_set_name.valid()) CallI<void>(Obj_set_name, mat, NewStringRaw("IIUniChamMat"));
}
inline void LogChamMaterialProbe(void* mat, const char* tag) {
    if (!mat) { Log("cham probe %s: null material", tag); return; }
    Log("cham probe %s: shader='%s' throughWall=%d _BaseColor=%d _Color=%d _ZTest=%d(f=%.0f) _ZWrite=%d(f=%.0f) _Surface=%d _Blend=%d _SrcBlend=%d(f=%.0f) _DstBlend=%d(f=%.0f) _Cull=%d(f=%.0f) _BaseMap=%d _MainTex=%d rq=%d",
        tag, ChamShaderNameRef().c_str(), ChamMaterialThroughWall() ? 1 : 0,
        MatHasProp(mat, "_BaseColor") ? 1 : 0, MatHasProp(mat, "_Color") ? 1 : 0,
        MatHasProp(mat, "_ZTest") ? 1 : 0, GetMatFloat(mat, "_ZTest", -1.f),
        MatHasProp(mat, "_ZWrite") ? 1 : 0, GetMatFloat(mat, "_ZWrite", -1.f),
        MatHasProp(mat, "_Surface") ? 1 : 0, MatHasProp(mat, "_Blend") ? 1 : 0,
        MatHasProp(mat, "_SrcBlend") ? 1 : 0, GetMatFloat(mat, "_SrcBlend", -1.f),
        MatHasProp(mat, "_DstBlend") ? 1 : 0, GetMatFloat(mat, "_DstBlend", -1.f),
        MatHasProp(mat, "_Cull") ? 1 : 0, GetMatFloat(mat, "_Cull", -1.f),
        MatHasProp(mat, "_BaseMap") ? 1 : 0, MatHasProp(mat, "_MainTex") ? 1 : 0,
        Mat_get_renderQueue.valid() ? CallI<int>(Mat_get_renderQueue, mat) : -1);
}
// Raw = no implicit GC pin; callers that keep the material must pin it once.
inline void* CreateChamMaterialRaw() {
    void* shader = GetChamShader();
    if (!shader) return nullptr;
    void* mat = NewMaterialWithShader(shader);
    if (!mat) return nullptr;
    ConfigureChamMaterial(mat);
    SetMatColor(mat, Color(1, 1, 1, 1));
    return mat;
}
inline void* CreateChamMaterial() {
    void* mat = CreateChamMaterialRaw();
    if (mat && api.gchandle_new) api.gchandle_new(mat, true);
    return mat;
}
// Material for our own LineRenderer tracers/markers. Uses the same through-wall shader
// as chams when available so tracers and markers stay visible behind geometry.
inline void* CreateTracerMaterialRaw() {
    void* mat = CreateChamMaterialRaw();
    if (mat) return mat;
    return CreateLineMaterialRaw();
}
inline void* CreateTracerMaterial() {
    void* mat = CreateTracerMaterialRaw();
    if (mat && api.gchandle_new) api.gchandle_new(mat, true);
    return mat;
}
// Whether an alpha-blended material configured by ConfigureChamMaterial is used.
// (Call GetChamShader() first so the flag reflects the current selection.)
inline bool TracerMaterialThroughWall() { return ChamMaterialThroughWall(); }
inline void* AssignChamMaterial(void* rend, Color c) {
    if (!rend) return nullptr;
    void* mat = CreateChamMaterial();
    if (!mat) return AssignOverlayMaterial(rend, c);
    SetMatColor(mat, c);
    if (Rend_set_sharedMaterial.valid()) CallI<void>(Rend_set_sharedMaterial, rend, mat);
    else SetRendererColor(rend, c);
    return mat;
}

// Unity <= 2022 (Kord/FG/TDiB) encodes handles as 32-bit tokens whose low 3 bits
// are the handle type (1..4; pinned == 4); Unity 6 (Animal Company) returns
// pointer-sized tagged handles (always above 4 GB on arm64). Validate only the
// token form so pointer handles are passed straight through. Rejecting malformed
// tokens or double-freeing corrupts the handle table.
inline void SafeGcHandleFree(GcHandle h) {
    if (!h || !api.gchandle_free) return;
    if (h <= 0xffffffffULL) {
        uint32_t ty = (uint32_t) h & 7u;
        if (ty < 1u || ty > 4u) {
            static int badTy = 0;
            if (badTy < 5) { badTy++; Log("gch free skip: malformed handle 0x%llx type %u", (unsigned long long) h, ty); }
            return;
        }
    }
    api.gchandle_free(h);
}

// --- URP render pipeline asset helpers (QualitySettings setters are stripped in FG)
inline void* GetRenderPipelineAsset() {
    void* a = nullptr;
    if (GS_get_currentRenderPipeline.valid()) a = CallS<void*>(GS_get_currentRenderPipeline);
    if ((!a || !IsAlive(a)) && QS_get_renderPipeline.valid()) a = CallS<void*>(QS_get_renderPipeline);
    return (a && IsAlive(a)) ? a : nullptr;
}
inline bool URPGetInt(const MethodRef& getter, int& out) {
    void* a = GetRenderPipelineAsset();
    if (!a || !getter.valid()) return false;
    out = CallI<int>(getter, a);
    return true;
}
inline bool URPSetInt(const MethodRef& setter, int v) {
    void* a = GetRenderPipelineAsset();
    if (!a || !setter.valid()) return false;
    CallI<void>(setter, a, v);
    return true;
}
inline bool URPGetFloat(const MethodRef& getter, float& out) {
    void* a = GetRenderPipelineAsset();
    if (!a || !getter.valid()) return false;
    out = CallI<float>(getter, a);
    return true;
}
inline bool URPSetFloat(const MethodRef& setter, float v) {
    void* a = GetRenderPipelineAsset();
    if (!a || !setter.valid()) return false;
    CallI<void>(setter, a, v);
    return true;
}
inline bool URPGetBool(const MethodRef& getter, bool& out) {
    void* a = GetRenderPipelineAsset();
    if (!a || !getter.valid()) return false;
    out = CallI<bool>(getter, a);
    return true;
}
inline bool URPSetBool(const MethodRef& setter, bool v) {
    void* a = GetRenderPipelineAsset();
    if (!a || !setter.valid()) return false;
    CallI<void>(setter, a, v);
    return true;
}

inline bool RSGetFog() {
    if (!RS_get_fog.valid()) return false;
    return CallS<bool>(RS_get_fog);
}
inline void RSSetFog(bool v) {
    if (RS_set_fog.valid()) CallS<void>(RS_set_fog, v);
}
inline int QSGetVSync() {
    if (!QS_get_vSyncCount.valid()) return 0;
    return CallS<int>(QS_get_vSyncCount);
}
inline void QSSetVSync(int v) {
    if (QS_set_vSyncCount.valid()) CallS<void>(QS_set_vSyncCount, v);
}

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
inline bool Init() {
    using namespace UR;
    cObject = FindClass("UnityEngine", "Object");
    cGameObject = FindClass("UnityEngine", "GameObject");
    cComponent = FindClass("UnityEngine", "Component");
    cTransform = FindClass("UnityEngine", "Transform");
    cBehaviour = FindClass("UnityEngine", "Behaviour");
    cRenderer = FindClass("UnityEngine", "Renderer");
    cMaterial = FindClass("UnityEngine", "Material");
    cShader = FindClass("UnityEngine", "Shader");
    cCamera = FindClass("UnityEngine", "Camera");
    cRigidbody = FindClass("UnityEngine", "Rigidbody");
    cPhysics = FindClass("UnityEngine", "Physics");
    cTime = FindClass("UnityEngine", "Time");
    cApplication = FindClass("UnityEngine", "Application");
    cResources = FindClass("UnityEngine", "Resources");
    cFont = FindClass("UnityEngine", "Font");
    cTextMesh = FindClass("UnityEngine", "TextMesh");
    cLineRenderer = FindClass("UnityEngine", "LineRenderer");
    cLight = FindClass("UnityEngine", "Light");
    cAudioListener = FindClass("UnityEngine", "AudioListener");
    cCollider = FindClass("UnityEngine", "Collider");
    cCharacterController = FindClass("UnityEngine", "CharacterController");
    cSkinnedMeshRenderer = FindClass("UnityEngine", "SkinnedMeshRenderer");
    cMeshRenderer = FindClass("UnityEngine", "MeshRenderer");
    cMeshCollider = FindClass("UnityEngine", "MeshCollider");
    cRectTransform = FindClass("UnityEngine", "RectTransform");
    cCanvasRenderer = FindClass("UnityEngine", "CanvasRenderer");
    cRenderSettings = FindClass("UnityEngine", "RenderSettings");
    cQualitySettings = FindClass("UnityEngine", "QualitySettings");
    cGraphicsSettings = FindClass("UnityEngine.Rendering", "GraphicsSettings");
    cURPAsset = FindClass("UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset");
    cURPCamData = FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData");
    cAudioSource = FindClass("UnityEngine", "AudioSource");
    cAudioClip = FindClass("UnityEngine", "AudioClip");
    cSkybox = FindClass("UnityEngine", "Skybox");
    cScreen = FindClass("UnityEngine", "Screen");
    cCanvasGroup = FindClass("UnityEngine", "CanvasGroup");
    cUIText = FindClass("UnityEngine.UI", "Text");
    cImage = FindClass("UnityEngine.UI", "Image");
    cSprite = FindClass("UnityEngine", "Sprite");
    cTexture2D = FindClass("UnityEngine", "Texture2D");
    cCanvas = FindClass("UnityEngine", "Canvas");
    cCanvasScaler = FindClass("UnityEngine.UI", "CanvasScaler");
    cGraphicRaycaster = FindClass("UnityEngine.UI", "GraphicRaycaster");
    cFontUpdateTracker = FindClass("UnityEngine.UI", "FontUpdateTracker");
    cXRInputDevices = FindClass("UnityEngine.XR", "InputDevices");
    cXRInputTracking = FindClass("UnityEngine.XR", "InputTracking");
    cControllerInputPoller = FindClass("", "ControllerInputPoller");
    cOVRInput = FindClass("", "OVRInput");
    cInput = FindClass("UnityEngine", "Input");
    cVector2 = FindClass("UnityEngine", "Vector2");
    cVector3 = FindClass("UnityEngine", "Vector3");
    cQuaternion = FindClass("UnityEngine", "Quaternion");
    cColor = FindClass("UnityEngine", "Color");
    cBounds = FindClass("UnityEngine", "Bounds");
    cRay = FindClass("UnityEngine", "Ray");
    cRaycastHit = FindClass("UnityEngine", "RaycastHit");
    cSystemType = FindClass("System", "Type");
    cSystemString = FindClass("System", "String");

    if (!cObject || !cGameObject || !cTransform || !cCamera || !cTime) {
        Log("U::Init missing core Unity classes (obj=%p go=%p tr=%p cam=%p time=%p)",
            cObject, cGameObject, cTransform, cCamera, cTime);
        return false;
    }
    if (!cVector3) Log("Warning: UnityEngine.Vector3 class not found");
    if (!cSystemType) Log("Warning: System.Type class not found");

    auto TypeSpec = [&]() { return TS::Class(cSystemType); };
    auto V3 = [&]() { return TS::Class(cVector3); };
    auto V2 = [&]() { return TS::Class(cVector2); };
    auto Quat = [&]() { return TS::Class(cQuaternion); };
    auto Col = [&]() { return TS::Class(cColor); };
    auto Hit = [&]() { return TS::Class(cRaycastHit); };

    // Object
    if (cObject) {
        Obj_Destroy = FindMethod(cObject, "Destroy", {TS::Class(cObject)});
        Obj_FindObjectsOfType = FindMethod(cObject, "FindObjectsOfType", {TypeSpec()}, false);
        Obj_FindObjectsByType3 = FindMethod(cObject, "FindObjectsByType",
                                            {TypeSpec(), TS::Wildcard(), TS::Wildcard()}, false);
        if (!Obj_FindObjectsOfType.valid() && !Obj_FindObjectsByType3.valid())
            Obj_FindObjectsByType = FindMethod(cObject, "FindObjectsByType", {TypeSpec(), TS::Wildcard()}, false);
        if (!Obj_FindObjectsOfType.valid() && !Obj_FindObjectsByType3.valid() && !Obj_FindObjectsByType.valid())
            Obj_FindObjectsOfType2 = FindMethod(cObject, "FindObjectsOfType", {TypeSpec(), TS::Bool()}, false);
        Log("find objects api: FOT1=%d FOB3=%d FOB2=%d FOT2=%d",
            Obj_FindObjectsOfType.valid() ? 1 : 0, Obj_FindObjectsByType3.valid() ? 1 : 0,
            Obj_FindObjectsByType.valid() ? 1 : 0, Obj_FindObjectsOfType2.valid() ? 1 : 0);
        Obj_get_name = FindMethod(cObject, "get_name", {});
        Obj_set_name = FindMethod(cObject, "set_name", {TS::String()}, false);
        Obj_op_Equality = FindMethod(cObject, "op_Equality", {TS::Class(cObject), TS::Class(cObject)}, false);
        Obj_DontDestroyOnLoad = FindMethod(cObject, "DontDestroyOnLoad", {TS::Class(cObject)}, false);
        Obj_Instantiate = FindMethod(cObject, "Instantiate", {TS::Class(cObject)}, false);
        Obj_InstantiateAt = FindMethod(cObject, "Instantiate",
                                       {TS::Class(cObject), V3(), Quat()}, false);
    }

    // GameObject / Component
    if (cGameObject) {
        GO_CreatePrimitive = FindMethod(cGameObject, "CreatePrimitive", {TS::Wildcard()});
        GO_GetComponent = FindMethod(cGameObject, "GetComponent", {TypeSpec()});
        GO_GetComponentsInChildren = FindMethod(cGameObject, "GetComponentsInChildren", {TypeSpec()});
        GO_AddComponent = FindMethod(cGameObject, "AddComponent", {TypeSpec()});
        GO_SetActive = FindMethod(cGameObject, "SetActive", {TS::Bool()});
        GO_get_activeSelf = FindMethod(cGameObject, "get_activeSelf", {});
        GO_get_transform = FindMethod(cGameObject, "get_transform", {});
        GO_set_layer = FindMethod(cGameObject, "set_layer", {TS::Int()}, false);
        GO_Find = FindMethod(cGameObject, "Find", {TS::String()}, false);
        GO_ctor = FindMethod(cGameObject, ".ctor", {TS::String()}, false);
        GO_Ctor0 = FindMethod(cGameObject, ".ctor", {}, false);
    }
    if (cComponent) {
        Comp_get_transform = FindMethod(cComponent, "get_transform", {});
        Comp_get_gameObject = FindMethod(cComponent, "get_gameObject", {});
        Comp_GetComponent = FindMethod(cComponent, "GetComponent", {TypeSpec()});
        Comp_GetComponents = FindMethod(cComponent, "GetComponents", {TypeSpec()}, false);
        Comp_GetComponentsInChildren = FindMethod(cComponent, "GetComponentsInChildren", {TypeSpec()}, false);
    }

    // Transform
    if (cTransform) {
        Tr_get_position = FindMethod(cTransform, "get_position", {});
        Tr_set_position = FindMethod(cTransform, "set_position", {V3()});
        Tr_get_localPosition = FindMethod(cTransform, "get_localPosition", {});
        Tr_set_localPosition = FindMethod(cTransform, "set_localPosition", {V3()});
        Tr_get_rotation = FindMethod(cTransform, "get_rotation", {});
        Tr_set_rotation = FindMethod(cTransform, "set_rotation", {Quat()});
        Tr_get_localRotation = FindMethod(cTransform, "get_localRotation", {});
        Tr_set_localRotation = FindMethod(cTransform, "set_localRotation", {Quat()});
        Tr_get_forward = FindMethod(cTransform, "get_forward", {});
        Tr_get_right = FindMethod(cTransform, "get_right", {});
        Tr_get_up = FindMethod(cTransform, "get_up", {});
        Tr_get_localScale = FindMethod(cTransform, "get_localScale", {});
        Tr_set_localScale = FindMethod(cTransform, "set_localScale", {V3()});
        Tr_get_eulerAngles = FindMethod(cTransform, "get_eulerAngles", {}, false);
        Tr_set_eulerAngles = FindMethod(cTransform, "set_eulerAngles", {V3()}, false);
        Tr_get_localEulerAngles = FindMethod(cTransform, "get_localEulerAngles", {}, false);
        Tr_set_localEulerAngles = FindMethod(cTransform, "set_localEulerAngles", {V3()}, false);
        Tr_get_parent = FindMethod(cTransform, "get_parent", {});
        Tr_SetParent = FindMethod(cTransform, "SetParent", {TS::Class(cTransform)});
        Tr_GetChild = FindMethod(cTransform, "GetChild", {TS::Int()});
        Tr_get_childCount = FindMethod(cTransform, "get_childCount", {});
        Tr_InverseTransformPoint = FindMethod(cTransform, "InverseTransformPoint", {V3()});
        Tr_TransformPoint = FindMethod(cTransform, "TransformPoint", {V3()});
        Tr_get_root = FindMethod(cTransform, "get_root", {}, false);
    }
    if (cBehaviour) {
        Beh_get_enabled = FindMethod(cBehaviour, "get_enabled", {});
        Beh_set_enabled = FindMethod(cBehaviour, "set_enabled", {TS::Bool()});
        Beh_get_isActiveAndEnabled = FindMethod(cBehaviour, "get_isActiveAndEnabled", {}, false);
    }

    // Renderer / Material / Shader
    if (cRenderer) {
        Rend_get_enabled = FindMethod(cRenderer, "get_enabled", {});
        Rend_set_enabled = FindMethod(cRenderer, "set_enabled", {TS::Bool()});
        Rend_get_material = FindMethod(cRenderer, "get_material", {});
        Rend_get_sharedMaterial = FindMethod(cRenderer, "get_sharedMaterial", {}, false);
        Rend_set_sharedMaterial = FindMethod(cRenderer, "set_sharedMaterial", {TS::Class(cMaterial)}, false);
        Rend_get_sharedMaterials = FindMethod(cRenderer, "get_sharedMaterials", {}, false);
        Rend_set_sharedMaterials = FindMethod(cRenderer, "set_sharedMaterials", {TS::Wildcard(0)}, false);
        Rend_get_bounds = FindMethod(cRenderer, "get_bounds", {});
    }
    if (cMaterial) {
        Mat_SetColor_Str = FindMethod(cMaterial, "SetColor", {TS::String(), Col()});
        Mat_SetColor_Int = FindMethod(cMaterial, "SetColor", {TS::Int(), Col()}, false);
        Mat_HasProperty = FindMethod(cMaterial, "HasProperty", {TS::String()}, false);
        Mat_set_color = FindMethod(cMaterial, "set_color", {Col()}, false);
        Mat_get_color = FindMethod(cMaterial, "get_color", {}, false);
        Mat_set_shader = FindMethod(cMaterial, "set_shader", {TS::Class(cShader)}, false);
        Mat_get_shader = FindMethod(cMaterial, "get_shader", {}, false);
        Mat_EnableKeyword = FindMethod(cMaterial, "EnableKeyword", {TS::String()}, false);
        Mat_DisableKeyword = FindMethod(cMaterial, "DisableKeyword", {TS::String()}, false);
        Mat_SetFloat_Str = FindMethod(cMaterial, "SetFloat", {TS::String(), TS::Float()}, false);
        Mat_GetFloat_Str = FindMethod(cMaterial, "GetFloat", {TS::String()}, false);
        Mat_SetInt_Str = FindMethod(cMaterial, "SetInt", {TS::String(), TS::Int()}, false);
        Mat_GetInt_Str = FindMethod(cMaterial, "GetInt", {TS::String()}, false);
        Mat_set_renderQueue = FindMethod(cMaterial, "set_renderQueue", {TS::Int()}, false);
        Mat_get_renderQueue = FindMethod(cMaterial, "get_renderQueue", {}, false);
        Mat_ctor_shader = FindMethod(cMaterial, ".ctor", {TS::Class(cShader)}, false);
        Log("material bindings: colorStr=%d colorInt=%d sharedMats=%d/%d renderQueue=%d/%d enableKw=%d disableKw=%d",
            Mat_SetColor_Str.valid() ? 1 : 0, Mat_SetColor_Int.valid() ? 1 : 0,
            Rend_get_sharedMaterials.valid() ? 1 : 0, Rend_set_sharedMaterials.valid() ? 1 : 0,
            Mat_get_renderQueue.valid() ? 1 : 0, Mat_set_renderQueue.valid() ? 1 : 0,
            Mat_EnableKeyword.valid() ? 1 : 0, Mat_DisableKeyword.valid() ? 1 : 0);
        sPropBaseColor = PinnedString("_BaseColor");
        sPropColor = PinnedString("_Color");
        sPropTintColor = PinnedString("_TintColor");
        sPropEmissionColor = PinnedString("_EmissionColor");
    }
    if (cShader) {
        Shader_Find = FindMethod(cShader, "Find", {TS::String()});
        Shader_SetGlobalFloat = FindMethod(cShader, "SetGlobalFloat", {TS::String(), TS::Float()}, false);
        Shader_SetGlobalColor = FindMethod(cShader, "SetGlobalColor", {TS::String(), Col()}, false);
    }

    // Camera
    if (cCamera) {
        Cam_get_main = FindMethod(cCamera, "get_main", {}, false);
        Cam_ScreenPointToRay = FindMethod(cCamera, "ScreenPointToRay", {V3()});
        Cam_get_fieldOfView = FindMethod(cCamera, "get_fieldOfView", {}, false);
        Cam_set_fieldOfView = FindMethod(cCamera, "set_fieldOfView", {TS::Float()}, false);
        Cam_get_farClipPlane = FindMethod(cCamera, "get_farClipPlane", {}, false);
        Cam_set_farClipPlane = FindMethod(cCamera, "set_farClipPlane", {TS::Float()}, false);
        Cam_get_nearClipPlane = FindMethod(cCamera, "get_nearClipPlane", {}, false);
        Cam_set_nearClipPlane = FindMethod(cCamera, "set_nearClipPlane", {TS::Float()}, false);
        Cam_get_depth = FindMethod(cCamera, "get_depth", {}, false);
        Cam_Render = ResolveIcallMethod(cCamera, "Render", {}, false);
        Cam_get_backgroundColor = FindMethod(cCamera, "get_backgroundColor", {}, false);
        Cam_set_backgroundColor = FindMethod(cCamera, "set_backgroundColor", {Col()}, false);
        Cam_get_clearFlags = FindMethod(cCamera, "get_clearFlags", {}, false);
        Cam_set_clearFlags = FindMethod(cCamera, "set_clearFlags", {TS::Wildcard()}, false);
        Cam_get_cullingMask = FindMethod(cCamera, "get_cullingMask", {}, false);
        Cam_set_cullingMask = FindMethod(cCamera, "set_cullingMask", {TS::Int()}, false);
    }

    // Collider / CharacterController / Rigidbody / Physics
    if (cCollider) {
        Col_get_enabled = FindMethod(cCollider, "get_enabled", {});
        Col_set_enabled = FindMethod(cCollider, "set_enabled", {TS::Bool()});
        Col_get_attachedRigidbody = FindMethod(cCollider, "get_attachedRigidbody", {});
        Col_get_isTrigger = FindMethod(cCollider, "get_isTrigger", {}, false);
        Col_set_isTrigger = FindMethod(cCollider, "set_isTrigger", {TS::Bool()}, false);
    }
    if (cCharacterController) {
        CC_Move = FindMethod(cCharacterController, "Move", {V3()});
        CC_SimpleMove = FindMethod(cCharacterController, "SimpleMove", {V3()}, false);
        CC_get_velocity = FindMethod(cCharacterController, "get_velocity", {}, false);
        CC_get_isGrounded = FindMethod(cCharacterController, "get_isGrounded", {}, false);
        CC_get_detectCollisions = FindMethod(cCharacterController, "get_detectCollisions", {}, false);
        CC_set_detectCollisions = FindMethod(cCharacterController, "set_detectCollisions", {TS::Bool()}, false);
        CC_get_enableOverlapRecovery = FindMethod(cCharacterController, "get_enableOverlapRecovery", {}, false);
        CC_set_enableOverlapRecovery = FindMethod(cCharacterController, "set_enableOverlapRecovery", {TS::Bool()}, false);
    }
    if (cRigidbody) {
        RB_get_velocity = FindMethod(cRigidbody, "get_velocity", {});
        RB_set_velocity = FindMethod(cRigidbody, "set_velocity", {V3()});
        RB_get_angularVelocity = FindMethod(cRigidbody, "get_angularVelocity", {});
        RB_set_angularVelocity = FindMethod(cRigidbody, "set_angularVelocity", {V3()}, false);
        RB_get_position = FindMethod(cRigidbody, "get_position", {}, false);
        RB_set_position = FindMethod(cRigidbody, "set_position", {V3()}, false);
        RB_get_rotation = FindMethod(cRigidbody, "get_rotation", {}, false);
        RB_set_rotation = FindMethod(cRigidbody, "set_rotation", {Quat()}, false);
        RB_get_useGravity = FindMethod(cRigidbody, "get_useGravity", {});
        RB_set_useGravity = FindMethod(cRigidbody, "set_useGravity", {TS::Bool()});
        RB_get_isKinematic = FindMethod(cRigidbody, "get_isKinematic", {});
        RB_set_isKinematic = FindMethod(cRigidbody, "set_isKinematic", {TS::Bool()}, false);
        RB_get_detectCollisions = FindMethod(cRigidbody, "get_detectCollisions", {}, false);
        RB_set_detectCollisions = FindMethod(cRigidbody, "set_detectCollisions", {TS::Bool()}, false);
        RB_get_mass = FindMethod(cRigidbody, "get_mass", {}, false);
        RB_set_mass = FindMethod(cRigidbody, "set_mass", {TS::Float()}, false);
        RB_get_drag = FindMethod(cRigidbody, "get_drag", {}, false);
        RB_set_drag = FindMethod(cRigidbody, "set_drag", {TS::Float()}, false);
        RB_get_linearDamping = FindMethod(cRigidbody, "get_linearDamping", {}, false);
        RB_set_linearDamping = FindMethod(cRigidbody, "set_linearDamping", {TS::Float()}, false);
        RB_get_angularDrag = FindMethod(cRigidbody, "get_angularDrag", {}, false);
        RB_set_angularDrag = FindMethod(cRigidbody, "set_angularDrag", {TS::Float()}, false);
        RB_get_freezeRotation = FindMethod(cRigidbody, "get_freezeRotation", {}, false);
        RB_set_freezeRotation = FindMethod(cRigidbody, "set_freezeRotation", {TS::Bool()}, false);
        RB_AddForce = FindMethod(cRigidbody, "AddForce", {V3(), TS::Wildcard()});
        RB_Sleep = FindMethod(cRigidbody, "Sleep", {}, false);
        RB_WakeUp = FindMethod(cRigidbody, "WakeUp", {}, false);
        RB_MovePosition = FindMethod(cRigidbody, "MovePosition", {V3()}, false);
        RB_MoveRotation = FindMethod(cRigidbody, "MoveRotation", {Quat()}, false);
    }
    if (cPhysics) {
        Phys_get_gravity = FindMethod(cPhysics, "get_gravity", {});
        Phys_set_gravity = FindMethod(cPhysics, "set_gravity", {V3()});
        Phys_Raycast6 = FindMethod(cPhysics, "Raycast", {V3(), V3(), TS::Class(cRaycastHit, 1), TS::Float(), TS::Int(), TS::Wildcard()});
        Phys_Raycast4 = FindMethod(cPhysics, "Raycast", {V3(), V3(), TS::Class(cRaycastHit, 1), TS::Float()});
        Phys_OverlapSphere = FindMethod(cPhysics, "OverlapSphere", {V3(), TS::Float()});
    }

    // Time / Application
    if (cTime) {
        Time_get_time = FindMethod(cTime, "get_time", {});
        Time_get_deltaTime = FindMethod(cTime, "get_deltaTime", {});
        Time_get_unscaledDeltaTime = FindMethod(cTime, "get_unscaledDeltaTime", {}, false);
        Time_get_unscaledTime = FindMethod(cTime, "get_unscaledTime", {}, false);
        Time_get_realtimeSinceStartup = FindMethod(cTime, "get_realtimeSinceStartup", {}, false);
        Time_get_frameCount = FindMethod(cTime, "get_frameCount", {}, false);
        Time_get_timeScale = FindMethod(cTime, "get_timeScale", {});
        Time_set_timeScale = FindMethod(cTime, "set_timeScale", {TS::Float()});
        Time_get_fixedDeltaTime = FindMethod(cTime, "get_fixedDeltaTime", {}, false);
        Time_set_fixedDeltaTime = FindMethod(cTime, "set_fixedDeltaTime", {TS::Float()}, false);
    }
    if (cApplication) {
        App_get_unityVersion = FindMethod(cApplication, "get_unityVersion", {}, false);
        App_get_productName = FindMethod(cApplication, "get_productName", {}, false);
        App_get_version = FindMethod(cApplication, "get_version", {}, false);
        App_get_companyName = FindMethod(cApplication, "get_companyName", {}, false);
        App_get_targetFrameRate = FindMethod(cApplication, "get_targetFrameRate", {}, false);
        App_set_targetFrameRate = FindMethod(cApplication, "set_targetFrameRate", {TS::Int()}, false);
    }
    if (cResources) {
        Res_GetBuiltinResource = FindMethod(cResources, "GetBuiltinResource", {TypeSpec(), TS::String()});
        Res_FindObjectsOfTypeAll = FindMethod(cResources, "FindObjectsOfTypeAll", {TypeSpec()}, false);
    }
    if (cFont) Font_CreateDynamic = FindMethod(cFont, "CreateDynamicFontFromOSFont", {TS::String(), TS::Int()}, false);

    // UI
    if (cCanvas) {
        Canvas_set_renderMode = FindMethod(cCanvas, "set_renderMode", {TS::Wildcard()});
        Canvas_set_worldCamera = FindMethod(cCanvas, "set_worldCamera", {TS::Wildcard()}, false);
        Canvas_ForceUpdateCanvases = FindMethod(cCanvas, "ForceUpdateCanvases", {}, false);
    }
    if (cFontUpdateTracker)
        FontUpdate_RebuildForFont = FindMethod(cFontUpdateTracker, "RebuildForFont", {TS::Class(cFont)}, false);
    if (cCanvasScaler) CS_set_dynamicPixelsPerUnit = FindMethod(cCanvasScaler, "set_dynamicPixelsPerUnit", {TS::Float()}, false);
    if (cRectTransform) {
        RT_set_sizeDelta = FindMethod(cRectTransform, "set_sizeDelta", {V2()});
        RT_set_anchoredPosition = FindMethod(cRectTransform, "set_anchoredPosition", {V2()});
        RT_set_anchorMin = FindMethod(cRectTransform, "set_anchorMin", {V2()}, false);
        RT_set_anchorMax = FindMethod(cRectTransform, "set_anchorMax", {V2()}, false);
        RT_set_pivot = FindMethod(cRectTransform, "set_pivot", {V2()}, false);
    }
    if (cTexture2D) {
        Tex_ctor4 = FindMethod(cTexture2D, ".ctor", {TS::Int(), TS::Int(), TS::Wildcard(), TS::Bool()}, false);
        Tex_ctor2 = FindMethod(cTexture2D, ".ctor", {TS::Int(), TS::Int()}, false);
        Tex_SetPixels = FindMethod(cTexture2D, "SetPixels", {TS::Wildcard()}, false);
        Tex_Apply0 = FindMethod(cTexture2D, "Apply", {}, false);
        Tex_Apply1 = FindMethod(cTexture2D, "Apply", {TS::Bool()}, false);
        Tex_Apply2 = FindMethod(cTexture2D, "Apply", {TS::Bool(), TS::Bool()}, false);
        Tex_set_filterMode = FindMethod(cTexture2D, "set_filterMode", {TS::Wildcard()}, false);
        Tex_set_wrapMode = FindMethod(cTexture2D, "set_wrapMode", {TS::Wildcard()}, false);
    }
    if (cSprite) {
        Sprite_Create = FindMethod(cSprite, "Create", {TS::Class(cTexture2D), TS::Wildcard(), TS::Wildcard(),
                                                      TS::Float(), TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
        Sprite_get_border = FindMethod(cSprite, "get_border", {}, false);
    }
    if (cImage) {
        // Image-specific methods (inherited Graphic color/raycast setters are bound via Text above).
        Img_set_sprite = FindMethod(cImage, "set_sprite", {TS::Class(cSprite)}, false);
        Img_get_sprite = FindMethod(cImage, "get_sprite", {}, false);
        Img_set_type = FindMethod(cImage, "set_type", {TS::Wildcard()}, false);
        Img_set_preserveAspect = FindMethod(cImage, "set_preserveAspect", {TS::Bool()}, false);
        Img_set_pixelsPerUnitMultiplier = FindMethod(cImage, "set_pixelsPerUnitMultiplier", {TS::Float()}, false);
        Log("Image bindings: sprite=%d/%d type=%d ppu=%d", Img_set_sprite.valid() ? 1 : 0,
            Img_get_sprite.valid() ? 1 : 0, Img_set_type.valid() ? 1 : 0,
            Img_set_pixelsPerUnitMultiplier.valid() ? 1 : 0);
        Log("Sprite bindings: tex=%p ctor4=%d ctor2=%d setpx=%d apply=%d/%d/%d create=%d border=%d point=%d clamp=%d",
            cTexture2D, Tex_ctor4.valid() ? 1 : 0, Tex_ctor2.valid() ? 1 : 0, Tex_SetPixels.valid() ? 1 : 0,
            Tex_Apply0.valid() ? 1 : 0, Tex_Apply1.valid() ? 1 : 0, Tex_Apply2.valid() ? 1 : 0,
            Sprite_Create.valid() ? 1 : 0, Sprite_get_border.valid() ? 1 : 0,
            Tex_set_filterMode.valid() ? 1 : 0, Tex_set_wrapMode.valid() ? 1 : 0);
    }
    if (cUIText) {
        Text_get_color = FindMethod(cUIText, "get_color", {}, false);
        Text_get_fontSize = FindMethod(cUIText, "get_fontSize", {}, false);
        Text_get_font = FindMethod(cUIText, "get_font", {}, false);
        Text_set_text = FindMethod(cUIText, "set_text", {TS::String()});
        Text_get_text = FindMethod(cUIText, "get_text", {}, false);
        Text_set_font = FindMethod(cUIText, "set_font", {TS::Class(cFont)});
        Text_set_fontSize = FindMethod(cUIText, "set_fontSize", {TS::Int()});
        Text_set_color = FindMethod(cUIText, "set_color", {Col()});
        Text_set_alignment = FindMethod(cUIText, "set_alignment", {TS::Wildcard()});
        Text_set_supportRichText = FindMethod(cUIText, "set_supportRichText", {TS::Bool()}, false);
        Text_set_resizeTextForBestFit = FindMethod(cUIText, "set_resizeTextForBestFit", {TS::Bool()}, false);
        Text_set_resizeTextMinSize = FindMethod(cUIText, "set_resizeTextMinSize", {TS::Int()}, false);
        Text_set_resizeTextMaxSize = FindMethod(cUIText, "set_resizeTextMaxSize", {TS::Int()}, false);
        Text_set_fontStyle = FindMethod(cUIText, "set_fontStyle", {TS::Wildcard()}, false);
        Text_set_horizontalOverflow = FindMethod(cUIText, "set_horizontalOverflow", {TS::Wildcard()}, false);
        Text_set_verticalOverflow = FindMethod(cUIText, "set_verticalOverflow", {TS::Wildcard()}, false);
        Text_set_raycastTarget = FindMethod(cUIText, "set_raycastTarget", {TS::Bool()}, false);
        // Inherited from UnityEngine.UI.Graphic (works for both Text and Image).
        Graphic_SetAllDirty = FindMethod(cUIText, "SetAllDirty", {}, false);
        Graphic_SetVerticesDirty = FindMethod(cUIText, "SetVerticesDirty", {}, false);
        Graphic_SetMaterialDirty = FindMethod(cUIText, "SetMaterialDirty", {}, false);
        Log("UI refresh bindings: forceCanvas=%d rebuildFont=%d allDirty=%d vertDirty=%d matDirty=%d",
            Canvas_ForceUpdateCanvases.valid() ? 1 : 0, FontUpdate_RebuildForFont.valid() ? 1 : 0,
            Graphic_SetAllDirty.valid() ? 1 : 0, Graphic_SetVerticesDirty.valid() ? 1 : 0,
            Graphic_SetMaterialDirty.valid() ? 1 : 0);
    }
    if (cTextMesh) {
        TM_set_text = FindMethod(cTextMesh, "set_text", {TS::String()});
        TM_set_font = FindMethod(cTextMesh, "set_font", {TS::Class(cFont)}, false);
        TM_set_fontSize = FindMethod(cTextMesh, "set_fontSize", {TS::Int()}, false);
        TM_set_characterSize = FindMethod(cTextMesh, "set_characterSize", {TS::Float()}, false);
        TM_set_anchor = FindMethod(cTextMesh, "set_anchor", {TS::Wildcard()}, false);
        TM_set_alignment = FindMethod(cTextMesh, "set_alignment", {TS::Wildcard()}, false);
        TM_set_color = FindMethod(cTextMesh, "set_color", {Col()}, false);
    }
    if (cLineRenderer) {
        LR_set_positionCount = FindMethod(cLineRenderer, "set_positionCount", {TS::Int()});
        LR_SetPosition = FindMethod(cLineRenderer, "SetPosition", {TS::Int(), V3()});
        LR_set_useWorldSpace = FindMethod(cLineRenderer, "set_useWorldSpace", {TS::Bool()}, false);
        LR_set_startWidth = FindMethod(cLineRenderer, "set_startWidth", {TS::Float()}, false);
        LR_set_endWidth = FindMethod(cLineRenderer, "set_endWidth", {TS::Float()}, false);
        LR_set_startColor = FindMethod(cLineRenderer, "set_startColor", {Col()}, false);
        LR_set_endColor = FindMethod(cLineRenderer, "set_endColor", {Col()}, false);
        LR_set_material = FindMethod(cLineRenderer, "set_material", {TS::Class(cMaterial)}, false);
    }
    if (cAudioListener) {
        AL_get_volume = FindMethod(cAudioListener, "get_volume", {});
        AL_set_volume = FindMethod(cAudioListener, "set_volume", {TS::Float()});
    }
    if (cAudioSource) {
        AS_get_volume = FindMethod(cAudioSource, "get_volume", {}, false);
        AS_set_volume = FindMethod(cAudioSource, "set_volume", {TS::Float()}, false);
        AS_get_pitch = FindMethod(cAudioSource, "get_pitch", {}, false);
        AS_set_pitch = FindMethod(cAudioSource, "set_pitch", {TS::Float()}, false);
        AS_get_mute = FindMethod(cAudioSource, "get_mute", {}, false);
        AS_set_mute = FindMethod(cAudioSource, "set_mute", {TS::Bool()}, false);
        AS_get_loop = FindMethod(cAudioSource, "get_loop", {}, false);
        AS_set_loop = FindMethod(cAudioSource, "set_loop", {TS::Bool()}, false);
        AS_get_spatialBlend = FindMethod(cAudioSource, "get_spatialBlend", {}, false);
        AS_set_spatialBlend = FindMethod(cAudioSource, "set_spatialBlend", {TS::Float()}, false);
        AS_get_dopplerLevel = FindMethod(cAudioSource, "get_dopplerLevel", {}, false);
        AS_set_dopplerLevel = FindMethod(cAudioSource, "set_dopplerLevel", {TS::Float()}, false);
        AS_get_priority = FindMethod(cAudioSource, "get_priority", {}, false);
        AS_set_priority = FindMethod(cAudioSource, "set_priority", {TS::Int()}, false);
        AS_Play = FindMethod(cAudioSource, "Play", {}, false);
        AS_Stop = FindMethod(cAudioSource, "Stop", {}, false);
        AS_Pause = FindMethod(cAudioSource, "Pause", {}, false);
        AS_UnPause = FindMethod(cAudioSource, "UnPause", {}, false);
        AS_get_isPlaying = FindMethod(cAudioSource, "get_isPlaying", {}, false);
        AS_PlayOneShot = FindMethod(cAudioSource, "PlayOneShot", {TS::Class(cAudioClip), TS::Float()}, false);
        AS_set_playOnAwake = FindMethod(cAudioSource, "set_playOnAwake", {TS::Bool()}, false);
        if (cAudioClip) AS_set_clip = FindMethod(cAudioSource, "set_clip", {TS::Class(cAudioClip)}, false);
    }
    if (cAudioClip) {
        AC_Create = FindMethod(cAudioClip, "Create",
                               {TS::String(), TS::Int(), TS::Int(), TS::Int(), TS::Bool()}, false);
        AC_SetData = FindMethod(cAudioClip, "SetData", {TS::Wildcard(), TS::Int()}, false);
    }
    if (cLight) {
        Light_get_intensity = FindMethod(cLight, "get_intensity", {}, false);
        Light_set_intensity = FindMethod(cLight, "set_intensity", {TS::Float()}, false);
        Light_get_range = FindMethod(cLight, "get_range", {}, false);
        Light_set_range = FindMethod(cLight, "set_range", {TS::Float()}, false);
        Light_get_color = FindMethod(cLight, "get_color", {}, false);
        Light_set_color = FindMethod(cLight, "set_color", {Col()}, false);
        Light_get_shadows = FindMethod(cLight, "get_shadows", {}, false);
        Light_set_shadows = FindMethod(cLight, "set_shadows", {TS::Wildcard()}, false);
        Light_get_type = FindMethod(cLight, "get_type", {}, false);
        Light_set_type = FindMethod(cLight, "set_type", {TS::Wildcard()}, false);
    }
    if (cCanvasGroup) {
        CG_get_alpha = FindMethod(cCanvasGroup, "get_alpha", {}, false);
        CG_set_alpha = FindMethod(cCanvasGroup, "set_alpha", {TS::Float()}, false);
        CG_set_interactable = FindMethod(cCanvasGroup, "set_interactable", {TS::Bool()}, false);
        CG_set_blocksRaycasts = FindMethod(cCanvasGroup, "set_blocksRaycasts", {TS::Bool()}, false);
    }
    if (cScreen) {
        Screen_get_width = FindMethod(cScreen, "get_width", {}, false);
        Screen_get_height = FindMethod(cScreen, "get_height", {}, false);
        Screen_set_sleepTimeout = FindMethod(cScreen, "set_sleepTimeout", {TS::Int()}, false);
    }
    if (cRenderSettings) {
        RS_get_fog = FindMethod(cRenderSettings, "get_fog", {}, false);
        RS_set_fog = FindMethod(cRenderSettings, "set_fog", {TS::Bool()}, false);
        RS_get_ambientLight = FindMethod(cRenderSettings, "get_ambientLight", {}, false);
        RS_set_ambientLight = FindMethod(cRenderSettings, "set_ambientLight", {Col()}, false);
        RS_get_ambientIntensity = FindMethod(cRenderSettings, "get_ambientIntensity", {}, false);
        RS_set_ambientIntensity = FindMethod(cRenderSettings, "set_ambientIntensity", {TS::Float()}, false);
        RS_get_fogColor = FindMethod(cRenderSettings, "get_fogColor", {}, false);
        RS_set_fogColor = FindMethod(cRenderSettings, "set_fogColor", {Col()}, false);
        RS_get_fogDensity = FindMethod(cRenderSettings, "get_fogDensity", {}, false);
        RS_set_fogDensity = FindMethod(cRenderSettings, "set_fogDensity", {TS::Float()}, false);
        RS_get_fogStartDistance = FindMethod(cRenderSettings, "get_fogStartDistance", {}, false);
        RS_set_fogStartDistance = FindMethod(cRenderSettings, "set_fogStartDistance", {TS::Float()}, false);
        RS_get_fogEndDistance = FindMethod(cRenderSettings, "get_fogEndDistance", {}, false);
        RS_set_fogEndDistance = FindMethod(cRenderSettings, "set_fogEndDistance", {TS::Float()}, false);
        RS_get_skybox = FindMethod(cRenderSettings, "get_skybox", {}, false);
        RS_set_skybox = FindMethod(cRenderSettings, "set_skybox", {TS::Class(cMaterial)}, false);
        RS_get_reflectionIntensity = FindMethod(cRenderSettings, "get_reflectionIntensity", {}, false);
        RS_set_reflectionIntensity = FindMethod(cRenderSettings, "set_reflectionIntensity", {TS::Float()}, false);
    }
    if (cQualitySettings) {
        QS_get_vSyncCount = FindMethod(cQualitySettings, "get_vSyncCount", {}, false);
        QS_set_vSyncCount = FindMethod(cQualitySettings, "set_vSyncCount", {TS::Int()}, false);
        QS_get_shadows = FindMethod(cQualitySettings, "get_shadows", {}, false);
        QS_set_shadows = FindMethod(cQualitySettings, "set_shadows", {TS::Wildcard()}, false);
        QS_get_antiAliasing = FindMethod(cQualitySettings, "get_antiAliasing", {}, false);
        QS_set_antiAliasing = FindMethod(cQualitySettings, "set_antiAliasing", {TS::Int()}, false);
        QS_get_pixelLightCount = FindMethod(cQualitySettings, "get_pixelLightCount", {}, false);
        QS_set_pixelLightCount = FindMethod(cQualitySettings, "set_pixelLightCount", {TS::Int()}, false);
        QS_get_shadowDistance = FindMethod(cQualitySettings, "get_shadowDistance", {}, false);
        QS_set_shadowDistance = FindMethod(cQualitySettings, "set_shadowDistance", {TS::Float()}, false);
        QS_get_masterTextureLimit = FindMethod(cQualitySettings, "get_masterTextureLimit", {}, false);
        QS_set_masterTextureLimit = FindMethod(cQualitySettings, "set_masterTextureLimit", {TS::Int()}, false);
        QS_get_anisotropicFiltering = FindMethod(cQualitySettings, "get_anisotropicFiltering", {}, false);
        QS_set_anisotropicFiltering = FindMethod(cQualitySettings, "set_anisotropicFiltering", {TS::Wildcard()}, false);
        QS_get_skinWeights = FindMethod(cQualitySettings, "get_skinWeights", {}, false);
        QS_set_skinWeights = FindMethod(cQualitySettings, "set_skinWeights", {TS::Wildcard()}, false);
        QS_get_renderPipeline = FindMethod(cQualitySettings, "get_renderPipeline", {}, false);
    }
    if (cGraphicsSettings) {
        GS_get_currentRenderPipeline = FindMethod(cGraphicsSettings, "get_currentRenderPipeline", {}, false);
    }
    if (cURPAsset) {
        URP_get_msaaSampleCount = FindMethod(cURPAsset, "get_msaaSampleCount", {}, false);
        URP_set_msaaSampleCount = FindMethod(cURPAsset, "set_msaaSampleCount", {TS::Int()}, false);
        URP_get_shadowDistance = FindMethod(cURPAsset, "get_shadowDistance", {}, false);
        URP_set_shadowDistance = FindMethod(cURPAsset, "set_shadowDistance", {TS::Float()}, false);
        URP_get_maxAdditionalLightsCount = FindMethod(cURPAsset, "get_maxAdditionalLightsCount", {}, false);
        URP_set_maxAdditionalLightsCount = FindMethod(cURPAsset, "set_maxAdditionalLightsCount", {TS::Int()}, false);
        URP_get_supportsMainLightShadows = FindMethod(cURPAsset, "get_supportsMainLightShadows", {}, false);
        URP_set_supportsMainLightShadows = FindMethod(cURPAsset, "set_supportsMainLightShadows", {TS::Bool()}, false);
        URP_get_supportsAdditionalLightShadows = FindMethod(cURPAsset, "get_supportsAdditionalLightShadows", {}, false);
        URP_set_supportsAdditionalLightShadows = FindMethod(cURPAsset, "set_supportsAdditionalLightShadows", {TS::Bool()}, false);
        URP_get_supportsSoftShadows = FindMethod(cURPAsset, "get_supportsSoftShadows", {}, false);
        URP_set_supportsSoftShadows = FindMethod(cURPAsset, "set_supportsSoftShadows", {TS::Bool()}, false);
        URP_get_mainLightRenderingMode = FindMethod(cURPAsset, "get_mainLightRenderingMode", {}, false);
        URP_set_mainLightRenderingMode = FindMethod(cURPAsset, "set_mainLightRenderingMode", {TS::Wildcard()}, false);
        URP_get_additionalLightsRenderingMode = FindMethod(cURPAsset, "get_additionalLightsRenderingMode", {}, false);
        URP_set_additionalLightsRenderingMode = FindMethod(cURPAsset, "set_additionalLightsRenderingMode", {TS::Wildcard()}, false);
        URP_get_shadowCascadeCount = FindMethod(cURPAsset, "get_shadowCascadeCount", {}, false);
        URP_set_shadowCascadeCount = FindMethod(cURPAsset, "set_shadowCascadeCount", {TS::Int()}, false);
        URP_get_renderScale = FindMethod(cURPAsset, "get_renderScale", {}, false);
        URP_set_renderScale = FindMethod(cURPAsset, "set_renderScale", {TS::Float()}, false);
        URP_get_supportsHDR = FindMethod(cURPAsset, "get_supportsHDR", {}, false);
        URP_set_supportsHDR = FindMethod(cURPAsset, "set_supportsHDR", {TS::Bool()}, false);
        Log("URP bindings: asset=%p msaa=%d/%d shadowDist=%d/%d addLights=%d/%d mainSh=%d/%d soft=%d/%d renderScale=%d/%d",
            cURPAsset, URP_get_msaaSampleCount.valid() ? 1 : 0, URP_set_msaaSampleCount.valid() ? 1 : 0,
            URP_get_shadowDistance.valid() ? 1 : 0, URP_set_shadowDistance.valid() ? 1 : 0,
            URP_get_maxAdditionalLightsCount.valid() ? 1 : 0, URP_set_maxAdditionalLightsCount.valid() ? 1 : 0,
            URP_get_supportsMainLightShadows.valid() ? 1 : 0, URP_set_supportsMainLightShadows.valid() ? 1 : 0,
            URP_get_supportsSoftShadows.valid() ? 1 : 0, URP_set_supportsSoftShadows.valid() ? 1 : 0,
            URP_get_renderScale.valid() ? 1 : 0, URP_set_renderScale.valid() ? 1 : 0);
    } else {
        Log("URP asset class missing; legacy QualitySettings fallback only");
    }

    // XR
    if (cXRInputDevices) {
        XR_GetDeviceAtXRNode = FindMethod(cXRInputDevices, "GetDeviceAtXRNode", {TS::Wildcard()});
        // Unity 6.x: managed TryGetFeatureValue_*(UInt64 deviceId, String usage, out value)
        XR_TryBoolManaged = FindMethod(cXRInputDevices, "TryGetFeatureValue_bool",
                                       {TS::Wildcard(), TS::String(), TS::Wildcard()}, false);
        XR_TryFloatManaged = FindMethod(cXRInputDevices, "TryGetFeatureValue_float",
                                        {TS::Wildcard(), TS::String(), TS::Wildcard()}, false);
        XR_TryVec2Managed = FindMethod(cXRInputDevices, "TryGetFeatureValue_Vector2f",
                                       {TS::Wildcard(), TS::String(), TS::Wildcard()}, false);
    }
    if (cXRInputTracking) {
        XR_GetLocalPosition = FindMethod(cXRInputTracking, "GetLocalPosition", {TS::Wildcard()});
        XR_GetLocalRotation = FindMethod(cXRInputTracking, "GetLocalRotation", {TS::Wildcard()});
    }
    xrTryBool = reinterpret_cast<FnTryBool>(SafeResolveIcall("UnityEngine.XR.InputDevices::TryGetFeatureValue_bool"));
    xrTryFloat = reinterpret_cast<FnTryFloat>(SafeResolveIcall("UnityEngine.XR.InputDevices::TryGetFeatureValue_float"));
    xrTryVec2 = reinterpret_cast<FnTryVec2>(SafeResolveIcall("UnityEngine.XR.InputDevices::TryGetFeatureValue_Vector2f"));
    xrHaptic = reinterpret_cast<FnHaptic>(SafeResolveIcall("UnityEngine.XR.InputDevices::SendHapticImpulse"));
    if (cControllerInputPoller) {
        CIP_TriggerFloat = FindMethod(cControllerInputPoller, "TriggerFloat", {TS::Wildcard()}, false);
        CIP_GripFloat = FindMethod(cControllerInputPoller, "GripFloat", {TS::Wildcard()}, false);
        CIP_Primary2DAxis = FindMethod(cControllerInputPoller, "Primary2DAxis", {TS::Wildcard()}, false);
        CIP_SecondaryButtonPress = FindMethod(cControllerInputPoller, "SecondaryButtonPress", {TS::Wildcard()}, false);
        CIP_PrimaryButtonPress = FindMethod(cControllerInputPoller, "PrimaryButtonPress", {TS::Wildcard()}, false);
        CIP_GetGrab = FindMethod(cControllerInputPoller, "GetGrab", {TS::Wildcard()}, false);
        CIP_GetIndexPressed = FindMethod(cControllerInputPoller, "GetIndexPressed", {TS::Wildcard()}, false);
        CIP_DevicePosition = FindMethod(cControllerInputPoller, "DevicePosition", {TS::Wildcard()}, false);
        CIP_DeviceRotation = FindMethod(cControllerInputPoller, "DeviceRotation", {TS::Wildcard()}, false);
    }
    if (cOVRInput) {
        OVRInput_SetControllerVibration = FindMethod(cOVRInput, "SetControllerVibration",
                                                     {TS::Wildcard(), TS::Wildcard(), TS::Wildcard()}, false);
    }
    xrPollerOk = cControllerInputPoller && CIP_TriggerFloat.valid() && CIP_GripFloat.valid() &&
                 CIP_Primary2DAxis.valid() && (CIP_PrimaryButtonPress.valid() || CIP_SecondaryButtonPress.valid());
    bool stdXR = cXRInputDevices && XR_GetDeviceAtXRNode.valid() && xrTryBool && xrTryFloat && xrTryVec2;
    bool managedXR = cXRInputDevices && XR_GetDeviceAtXRNode.valid() &&
                     XR_TryBoolManaged.valid() && XR_TryFloatManaged.valid() && XR_TryVec2Managed.valid();
    hasXR = stdXR || managedXR || xrPollerOk;
    xrUsePoller = !stdXR && !managedXR && xrPollerOk;
    Log("XR bindings: std=%d managed=%d poller=%d usePoller=%d cip=%p trig=%d grip=%d axis=%d pri=%d sec=%d pos=%d rot=%d ovrHaptic=%d",
        stdXR ? 1 : 0, managedXR ? 1 : 0, xrPollerOk ? 1 : 0, xrUsePoller ? 1 : 0, cControllerInputPoller,
        CIP_TriggerFloat.valid() ? 1 : 0, CIP_GripFloat.valid() ? 1 : 0, CIP_Primary2DAxis.valid() ? 1 : 0,
        CIP_PrimaryButtonPress.valid() ? 1 : 0, CIP_SecondaryButtonPress.valid() ? 1 : 0, CIP_DevicePosition.valid() ? 1 : 0,
        CIP_DeviceRotation.valid() ? 1 : 0, OVRInput_SetControllerVibration.valid() ? 1 : 0);

    // Legacy Input
    if (cInput) {
        Input_get_mousePosition = FindMethod(cInput, "get_mousePosition", {}, false);
        Input_GetMouseButton = FindMethod(cInput, "GetMouseButton", {TS::Int()}, false);
        Input_GetMouseButtonDown = FindMethod(cInput, "GetMouseButtonDown", {TS::Int()}, false);
        Input_GetMouseButtonUp = FindMethod(cInput, "GetMouseButtonUp", {TS::Int()}, false);
        Input_GetKey = FindMethod(cInput, "GetKey", {TS::Wildcard()}, false);
        Input_GetKeyDown = FindMethod(cInput, "GetKeyDown", {TS::Wildcard()}, false);
        Input_get_touchCount = FindMethod(cInput, "get_touchCount", {}, false);
    }
    hasLegacyInput = Input_get_mousePosition.valid() && Input_GetMouseButton.valid() &&
                     Input_GetMouseButtonDown.valid();

    hasUGUI = cUIText && cCanvas && cRectTransform && Text_set_text.valid() &&
              Text_set_font.valid() && Text_set_color.valid() && Canvas_set_renderMode.valid();
    fFog = nullptr;
    Log("bindings: ugui=%d image=%d xr=%d input=%d uiCanvas=%d textMesh=%d line=%p light=%p cc=%p",
        hasUGUI ? 1 : 0, (cImage && Text_set_color.valid()) ? 1 : 0, hasXR ? 1 : 0, hasLegacyInput ? 1 : 0,
        hasUGUI ? 1 : 0, cTextMesh ? 1 : 0, (void*) cLineRenderer, (void*) cLight, (void*) cCharacterController);
    return true;
}

} // namespace U
