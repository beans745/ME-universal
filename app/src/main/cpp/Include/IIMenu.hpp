#pragma once

#include "XRInput.hpp"
#include "BNMIncludes.hpp"
#include "BNMResolve.hpp"
using namespace BNM::IL2CPP;
#include "PhotonResolve.hpp"
#include "PlayerPrefs.h"

#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <thread>
#include <android/log.h>

using namespace BNM;
using namespace BNM::Structures;
using namespace BNM::Defaults;

class IIMenu {
private:
    using Obj = BNM::IL2CPP::Il2CppObject;

    struct RGBA { float r, g, b, a; };

    struct Btn {
        std::string text;
        std::function<void()> method;
        std::function<void()> enableMethod;
        std::function<void()> disableMethod;
        bool togglable = true;
        std::string tip;
        bool enabled = false;
    };

    struct BtnObj {
        GameObject* go = nullptr;
        std::string name;
        bool inside = false;
        bool armed = false;
    };

    struct RewindFrame {
        Vector3 pos, lh, rh, vel;
        Quaternion lr, rr;
    };

    struct Theme { RGBA bg, text, button, pressed; };

    struct GunResult {
        bool valid = false;
        RaycastHit ray;
        GameObject* pointer = nullptr;
        bool hit = false;
    };

    static inline const char* version = "1.5.0";
    static inline bool initialised = false;

    static inline float hue = 0.f;
    static inline Material* boardMaterial = nullptr;
    static inline float buttonClickDelay = 0.f;
    static inline GameObject* menu = nullptr;
    static inline GameObject* reference = nullptr;
    static inline bool offrot = false;

    static inline bool leftPrimary = false, leftSecondary = false;
    static inline bool rightPrimary = false, rightSecondary = false;
    static inline bool leftGrab = false, rightGrab = false;
    static inline bool leftTrigger = false, rightTrigger = false;

    static inline float deltaTime = 0.f;
    static inline float time = 0.f;
    static inline long frameCount = 0;

    static inline int buttonSound = 8;
    static inline bool LerpMenu = false;
    static inline float menuscale = 1.f;

    static inline bool previousGhostKey = false, previousInvisKey = false;
    static inline bool previousNoclipKey = false, perviousTeleportKey = false;
    static inline bool previousDash = false;

    static inline bool walkHave = false;
    static inline Vector3 walkNormal = Vector3(0, 0, 0);

    static inline bool closeHave = false;
    static inline Vector3 closePosition = Vector3(0, 0, 0);

    static inline float tagGunDelay = 0.f, idGunDelay = 0.f, splashDelay = 0.f;
    static inline float lastTime = 0.f;
    static inline float oldSlide = 0.f;

    static inline GameObject* leftPlatform = nullptr;
    static inline GameObject* rightPlatform = nullptr;
    static inline GameObject* checkpoint = nullptr;
    static inline std::vector<RewindFrame> positions;

    static inline GameObject* lineRenderHolder = nullptr;
    struct LinePoolItem { GameObject* go; LineRenderer* lr; };
    static inline std::vector<LinePoolItem> linePool;
    static inline std::vector<GameObject*> espPool;

    static inline GameObject* lvT = nullptr;
    static inline GameObject* rvT = nullptr;

    static inline bool buttonNotifications = true;
    static inline bool enabledRecent = false;
    static inline bool highPunchPower = false;
    static inline bool espCollide = false;
    static inline bool righthand = false;

    static inline RGBA bgColor = {1.0f, 0.5f, 0.0f, 1.0f};
    static inline RGBA textColor = {1.0f, 0.7450981f, 0.4901961f, 1.0f};
    static inline RGBA buttonColor = {0.666f, 0.333f, 0.0f, 1.0f};
    static inline RGBA buttonPressedColor = {0.333f, 0.150f, 0.0f, 1.0f};

    static inline std::string menuName = "ii's <b>Stupid</b> Menu";
    static inline int themeIndex = 0;
    static inline int buttonIndex = 0;
    static inline int favoriteColor = 2;

    static inline std::string currentNotification = "";
    static inline float notifactionResetTime = 0.f;

    static inline int currentCategory = 0;
    static inline int currentPage = 0;

    static inline std::vector<std::vector<Btn>> buttons;
    static inline std::vector<std::string> favorites;
    static inline std::vector<std::string> enabledList;
    static inline std::vector<BtnObj> btnObjs;

    // gun
    static inline GameObject* GunPointer = nullptr;
    static inline LineRenderer* GunLine = nullptr;
    static inline GameObject* GunLineGO = nullptr;
    static inline bool gunUsedThisFrame = false;

    static inline Obj* playerMgr = nullptr;
    static inline Obj* gtPlayer = nullptr;
    static inline Obj* localRig = nullptr;
    static inline Transform* leftHandT = nullptr;
    static inline Transform* rightHandT = nullptr;
    static inline Transform* headT = nullptr;
    static inline Transform* bodyT = nullptr;
    static inline Transform* camT = nullptr;
    static inline Rigidbody* rb = nullptr;

    static inline std::vector<Obj*> rigCache;
    static inline long rigCacheFrame = -1;

    static inline std::vector<Vector3> punchLastLeft, punchLastRight;
    static inline bool motdDone = false;

    // ---- Extended port state / captured baselines ----
    static inline bool baseCaptured = false;
    static inline float baseArmReach = 0.4f, baseUnStick = 0.05f, baseVelLimit = 50.f;
    static inline float baseSlideThreshold = 0.f, baseSlideFactor = 0.f, baseFullSlip = 0.f;
    static inline float basePrecision = 0.f, baseTeleportGuard = 0.f, baseSlideSteer = 0.f, basePressDepth = 0.f;
    static inline float baseMaxJump = 9.f, baseJumpMult = 1.f;
    static inline float baseSwimMult = 1.f, baseWaterDrag = 0.f, baseWaterAngularDrag = 0.f, baseBuoyancy = 0.f;
    static inline float baseStrokeSpeed = 0.f, baseStrokeBoost = 0.f, baseStrokeCooldown = 0.f, baseHandSmooth = 0.f;
    static inline float baseSlideMaxVol = 0.f, basePitchMin = 0.f, basePitchMax = 0.f, baseSlideHaptic = 0.f;
    static inline float baseTapVol = 0.1f, baseTapMinVol = 0.f, baseTapFullSpeed = 0.f, baseTapDelay = 0.f;
    static inline float baseTapVibTime = 0.f, baseTapVibStr = 0.f, baseTapHapticMin = 0.f, basePulseLength = 0.f;
    static inline float baseTaggedVibTime = 0.f, baseTaggedVibStr = 0.f, baseFreezeDuration = 0.f;
    static inline float baseSize = 1.f;
    static inline float baseRigR = 0.5f, baseRigG = 0.5f, baseRigB = 0.5f;
    static inline bool baseUseGravity = true, baseDisableTutorial = false, baseNoAfkKick = false;
    static inline bool baseShowOwnName = false, baseCosmeticsHidden = false, baseMuted = false, baseDeathHidden = false;
    static inline bool baseSkinEnabled = true;
    static inline Vector3 baseWorldGravity = Vector3(0, -9.81f, 0);
    static inline std::string baseRigName;
    static inline RGBA platformColor = {0.6f, 0.6f, 0.6f, 1.f};
    static inline std::vector<GameObject*> gunSpawns;
    static inline std::vector<GameObject*> orbitObjs;
    static inline float platformGunDelay = 0.f, gunThingDelay = 0.f;
    static inline float backflipStart = 0.f;
    static inline Vector3 backflipForward = Vector3(0, 0, 0);
    static inline float headSpinAngle = 0.f;
    static inline Vector3 frozenRigPos = Vector3(0, 0, 0);
    static inline bool previousWarpKey = false, previousJumpKey = false;
    static inline bool grappleHave = false;
    static inline Vector3 grapplePoint = Vector3(0, 0, 0);
    // Fearing Gorilla classes
    static Class& C_PM() { static Class c("", "PlayerManager"); return c; }
    static Class& C_Player() { static Class c("FearingGorilla.Locomotion", "Player"); return c; }
    static Class& C_Rig() { static Class c("", "Rig"); return c; }
    static Class& C_IKRigger() { static Class c("", "IKRigger"); return c; }
    static Class& C_Behaviour() { static Class c("UnityEngine", "Behaviour"); return c; }
    static Class& C_Transform() { static Class c("UnityEngine", "Transform"); return c; }
    static Class& C_Rigidbody() { static Class c("UnityEngine", "Rigidbody"); return c; }
    static Class& C_Physics() { static Class c("UnityEngine", "Physics"); return c; }
    static Class& C_Time() { static Class c("UnityEngine", "Time"); return c; }
    static Class& C_Collider() { static Class c("UnityEngine", "Collider"); return c; }
    static Class& C_MeshCollider() { static Class c("UnityEngine", "MeshCollider"); return c; }
    static Class& C_Photon() {
        static Class c("Photon.Pun", "PhotonNetwork", Image("PhotonUnityNetworking"));
        return c;
    }
    static Class& C_NetCtl() {
        static Class c("networking", "PhotonController");
        return c;
    }

    template<typename T>
    static T GetF(Obj* inst, Class& cls, const char* name) {
        Field<T> f = cls.GetField(name);
        if (!inst || !f.IsValid()) return T();
        f.SetInstance(inst);
        return f.Get();
    }

    template<typename T>
    static void SetF(Obj* inst, Class& cls, const char* name, T value) {
        Field<T> f = cls.GetField(name);
        if (!inst || !f.IsValid()) return;
        f.SetInstance(inst);
        f.Set(value);
    }

    template<typename T>
    static T GetStaticF(Class& cls, const char* name) {
        Field<T> f = cls.GetField(name);
        if (!f.IsValid()) return T();
        return f.Get();
    }

    static Transform* TransformOf(Obj* o) {
        if (!o) return nullptr;
        return ((Component*) o)->GetTransform();
    }

    static Color Col(const RGBA& c) { return Color(c.r, c.g, c.b, c.a); }

    static Shader* UberShader() { return Shader::Find("Universal Render Pipeline/Lit"); }
    static Shader* TextShader() { return Shader::Find("GUI/Text Shader"); }
    static void FixShader(Renderer* rend) {
        if (!rend) return;
        Material* mat = rend->GetMaterial();
        if (!mat) return;

        Shader* shader = Shader::Find("Universal Render Pipeline/Lit");
        if (!shader) shader = Shader::Find("Standard");
        if (!shader) shader = Shader::Find("Unlit/Color");
        if (shader) mat->SetShader(shader);
    }

    static void SetBehaviourEnabled(Obj* o, bool v) {
        if (!o) return;
        static Method<void> m = C_Behaviour().GetMethod("set_enabled", 1);
        m.SetInstance(o);
        m(v);
    }

    static bool GetBehaviourEnabled(Obj* o) {
        if (!o) return false;
        static Method<bool> m = C_Behaviour().GetMethod("get_enabled", 0);
        m.SetInstance(o);
        return m();
    }

    static bool PlayerIsLocal(Obj* rig) {
        if (!rig) return false;
        return GetF<bool>(rig, C_Rig(), "isLocalRig");
    }

    static Vector3 InverseTransformPoint(Transform* t, Vector3 p) {
        static Method<Vector3> m = C_Transform().GetMethod("InverseTransformPoint", 1);
        m.SetInstance(t);
        return m(p);
    }

    template<typename R>
    static bool FindM(Obj* o, const char* name, int argc, Method<R>& out) {
        if (!o) return false;
        auto* k = o->klass;
        while (k) {
            Method<R> m = Class(k).GetMethod(name, argc);
            if (m.IsValid()) { out = m; return true; }
            k = k->parent;
        }
        return false;
    }

    static std::string MonoStr(Mono::String* s) {
        if (!s) return "";
        return s->str();
    }

    static Vector3 Cross(Vector3 a, Vector3 b) {
        return Vector3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
    }

    static Vector3 RotateVec(Quaternion q, Vector3 v) {
        Vector3 u(q.x, q.y, q.z);
        Vector3 t = Cross(u, v) * 2.0f;
        return v + t * q.w + Cross(u, t);
    }

    static float RandF() { return (float) rand() / (float) RAND_MAX; }

    static void Serialize() {
        static Method<void> m = C_Photon().GetMethod("RunViewUpdate", 0);
        m();
    }

    static void SendAllOutgoing() {
        static Method<void> m = C_Photon().GetMethod("SendAllOutgoingCommands", 0);
        m();
    }

    static void ConnectToRegion(const char* region) {
        static Method<void> m = C_Photon().GetMethod("ConnectToRegion", 1);
        m(CreateMonoString(region));
    }

    static void ReturnToSinglePlayer() {
        static Method<void> m = C_Photon().GetMethod("Disconnect", 0);
        if (m.IsValid()) m();
    }

    static void TeleportPlayer(Vector3 position) {
        if (!rb) return;
        Transform* t = rb->GetTransform();
        if (t) t->SetPosition(position);
        rb->SetVelocity(Vector3(0, 0, 0));
        if (gtPlayer) SetF<Vector3>(gtPlayer, C_Player(), "currentVelocity", Vector3(0, 0, 0));
    }

    static void SetPlayerColor(float r, float g, float b) {
        if (!localRig) return;
        SetF<float>(localRig, C_Rig(), "red", r);
        SetF<float>(localRig, C_Rig(), "green", g);
        SetF<float>(localRig, C_Rig(), "blue", b);
    }

    static Color RigColor(Obj* rig) {
        if (!rig) return Color(1, 1, 1, 1);
        float r = GetF<float>(rig, C_Rig(), "red");
        float g = GetF<float>(rig, C_Rig(), "green");
        float b = GetF<float>(rig, C_Rig(), "blue");
        return Color(r, g, b, 1.0f);
    }

    static std::string RigName(Obj* rig) {
        if (!rig) return "";
        Obj* txt = GetF<Obj*>(rig, C_Rig(), "playerText");
        if (!txt) return "";
        static Method<Mono::String*> get_text = Class("UnityEngine.UI", "Text").GetMethod("get_text", 0);
        if (!get_text.IsValid()) return "";
        get_text.SetInstance(txt);
        return MonoStr(get_text());
    }

    static Transform* RigHandTransform(Obj* rig, const char* handField) {
        if (!rig) return nullptr;
        Obj* ik = GetF<Obj*>(rig, C_Rig(), handField);
        if (!ik) return nullptr;
        Obj* target = GetF<Obj*>(ik, C_IKRigger(), "rigTarget");
        if (!target) target = GetF<Obj*>(ik, C_IKRigger(), "overrideTarget");
        if (!target) target = GetF<Obj*>(ik, C_IKRigger(), "poseFallback");
        return (Transform*) target;
    }

    static std::vector<Obj*>& GetRigs() {
        if (rigCacheFrame != frameCount) {
            rigCacheFrame = frameCount;
            rigCache.clear();
            auto arr = GameObject::FindObjectsOfType(C_Rig().GetMonoType());
            if (arr) {
                for (auto o : arr->ToVector())
                    if (o) rigCache.push_back((Obj*) o);
            }
        }
        return rigCache;
    }

    static void SetRigHeadOffset(int axis, float value, bool add) {
        Obj* head = GetF<Obj*>(localRig, C_Rig(), "head");
        if (!head) return;
        Field<Vector3> f = C_IKRigger().GetField("rotationOffset");
        if (!f.IsValid()) return;
        f.SetInstance(head);
        Vector3 v = f.Get();
        float* p = axis == 0 ? &v.x : (axis == 1 ? &v.y : &v.z);
        *p = add ? (*p + value) : value;
        f.Set(v);
    }

    static void ToggleColliders(bool enabled) {
        auto arr = GameObject::FindObjectsOfType(C_MeshCollider().GetMonoType());
        if (!arr) return;
        static Method<void> setEnabled = C_Collider().GetMethod("set_enabled", 1);
        for (auto o : arr->ToVector()) {
            if (!o) continue;
            setEnabled.SetInstance(o);
            setEnabled(enabled);
        }
    }

    static GameObject* MakeObj(Vector3 pos, Quaternion rot, Vector3 scale, PrimitiveType type,
                               RGBA c, Transform* parent = nullptr) {
        GameObject* obj = GameObject::CreatePrimitive(type);
        Renderer* renderer = (Renderer*) obj->GetComponent(Renderer::GetType());

        if (c.a == 0.f) {
            if (renderer) GameObject::Destroy(renderer);
        } else if (renderer) {
            FixShader(renderer);
            renderer->GetMaterial()->SetColor(Col(c));
        }

        Transform* t = obj->GetTransform();
        if (parent) t->SetParent(parent);
        t->SetPosition(pos);
        t->SetRotation(rot);
        t->SetLocalScale(scale);
        return obj;
    }

    static void KillCollider(GameObject* o) {
        Component* c = o->GetComponent(Collider::GetType());
        if (c) GameObject::Destroy(c);
    }

    static void MenuText(GameObject* canvasObject, const std::string& text, RGBA color,
                         Vector3 pos, Vector2 size) {
        GameObject* holder = MakeObj(Vector3(0, 0, 0), Quaternion::identity, Vector3(1, 1, 1),
                                     PrimitiveType::Cube, {0, 0, 0, 0}, canvasObject->GetTransform());
        KillCollider(holder);

        static Font* arial = nullptr;
        static bool fontTried = false;
        if (!fontTried) {
            fontTried = true;
            arial = (Font*) Resources::GetBuiltinResource(Font::GetType(), "Arial.ttf");
            if (!arial) arial = (Font*) Resources::GetBuiltinResource(Font::GetType(), "LegacyRuntime.ttf");
            if (!arial) {
                auto arr = Resources::FindObjectsOfTypeAll(Font::GetType());
                if (arr) {
                    for (auto o : arr->ToVector()) {
                        if (o) { arial = (Font*) o; break; }
                    }
                }
            }
            __android_log_print(ANDROID_LOG_INFO, "IIMenuPort", "menu font=%p", (void*) arial);
        }

        Text* t = (Text*) holder->AddComponent(Text::GetType());
        t->SetText(text.c_str());
        t->SetFont(arial);
        t->SetSupportRichText(true);
        t->SetFontSize(1);
        t->SetColor(Col(color));
        t->SetFontStyle((FontStyle) 2);
        t->SetAlignment(TextAnchor::MiddleCenter);
        t->SetTextResizeForBestFit(true);
        t->SetResizeTextMinSize(0);

        RectTransform* rt = (RectTransform*) t->GetComponent(RectTransform::GetType());
        rt->SetSizeDelta(size);
        rt->SetPosition(pos);
        rt->SetRotation(Quaternion::FromEuler(Vector3(180.0f, 90.0f, 90.0f)));
    }

    static void SendNotification(const std::string& text, bool requiresReload = true, float clearTime = 5.f) {
        bool isOld = (currentNotification == text);
        notifactionResetTime = time + clearTime;
        currentNotification = text;
        if (requiresReload && !isOld) ReloadMenu();
    }

    static void PlayButtonSound() {
        try {
            XRInput::SendHapticImpulse(Controller::Right, 0.5f, 0.075f);
        } catch (...) {
        }
    }

    static GunResult RenderGun() {
        GunResult res;
        gunUsedThisFrame = true;

        Vector3 StartPosition = rightHandT->GetPosition();
        Vector3 Direction = rightHandT->GetForward();
        Vector3 rayStart = StartPosition + (Direction / 4.0f);

        RaycastHit rh;
        bool hit = Physics::Raycast(rayStart, Direction, rh);

        Vector3 EndPosition = hit ? rh.point : (StartPosition + Direction * 512.0f);

        if (!GunPointer) {
            GunPointer = MakeObj(EndPosition, Quaternion::identity, Vector3(0.1f, 0.1f, 0.1f),
                                 PrimitiveType::Sphere, {1, 1, 1, 1});
        }
        GunPointer->SetActive(true);
        GunPointer->GetTransform()->SetPosition(EndPosition);

        Renderer* pr = (Renderer*) GunPointer->GetComponent(Renderer::GetType());
        if (pr) {
            FixShader(pr);                            // ← was TextShader()
            pr->GetMaterial()->SetColor(Col(rightTrigger ? buttonPressedColor : buttonColor));
        }
        KillCollider(GunPointer);

        if (!GunLine) {
            GunLineGO = MakeObj(Vector3(0, 0, 0), Quaternion::identity, Vector3(1, 1, 1),
                                PrimitiveType::Sphere, {0, 0, 0, 0});
            KillCollider(GunLineGO);
            GunLine = (LineRenderer*) GunLineGO->AddComponent(LineRenderer::GetType());
            GunLine->SetMaterial((Material*) Material::GetClass().CreateNewObjectParameters(TextShader()));
        } else {
            GunLine->GetGameObject()->SetActive(true);
        }

        GunLine->SetStartColor(Col(bgColor));
        GunLine->SetEndColor(Col(bgColor));
        GunLine->SetStartWidth(0.025f);
        GunLine->SetEndWidth(0.025f);
        GunLine->SetUseWorldScape(true);

        if (rightTrigger) {
            const int Step = 10;
            GunLine->SetPositionCount(Step);
            GunLine->SetPosition(0, StartPosition);
            for (int i = 1; i < Step - 1; i++) {
                float t = (float) i / (float) (Step - 1);
                Vector3 p = Vector3::Lerp(StartPosition, EndPosition, t);
                if (RandF() > 0.75f) {
                    p = p + Vector3((RandF() * 0.2f) - 0.1f, (RandF() * 0.2f) - 0.1f, (RandF() * 0.2f) - 0.1f);
                }
                GunLine->SetPosition(i, p);
            }
            GunLine->SetPosition(Step - 1, EndPosition);
        } else {
            GunLine->SetPositionCount(2);
            GunLine->SetPosition(0, StartPosition);
            GunLine->SetPosition(1, EndPosition);
        }

        res.valid = true;
        res.ray = rh;
        res.hit = hit;
        res.pointer = GunPointer;
        return res;
    }

    static Obj* RigFromRay(const GunResult& g) {
        if (!g.hit) return nullptr;
        Collider* c = (Collider*) g.ray.GetCollider();
        if (!c) return nullptr;
        Obj* rig = (Obj*) c->GetComponentInParent(C_Rig().GetMonoType(), true);
        return rig;
    }

    static void GunHousekeeping() {

        if (!gunUsedThisFrame) {
            if (GunPointer) { GameObject::Destroy(GunPointer); GunPointer = nullptr; }
            if (GunLineGO) { GameObject::Destroy(GunLineGO); GunLineGO = nullptr; GunLine = nullptr; }
        } else {
            if (GunPointer) GunPointer->SetActive(false);
            if (GunLine) GunLine->GetGameObject()->SetActive(false);
        }
        gunUsedThisFrame = false;
    }

    static void EnsureLineHolder() {
        if (!lineRenderHolder)
            lineRenderHolder = (GameObject*) GameObject::GetClass().CreateNewObjectParameters(CreateMonoString("LineRender_Holder"));
    }

    static void HideLinePool() {
        for (auto& it : linePool) if (it.go) it.go->SetActive(false);
    }

    static LineRenderer* TakeLine(size_t& used) {
        EnsureLineHolder();
        if (used >= linePool.size()) {
            GameObject* lh = (GameObject*) GameObject::GetClass().CreateNewObjectParameters(CreateMonoString("LineObject"));
            lh->GetTransform()->SetParent(lineRenderHolder->GetTransform());
            LineRenderer* lr = (LineRenderer*) lh->AddComponent(LineRenderer::GetType());
            lr->SetMaterial((Material*) Material::GetClass().CreateNewObjectParameters(TextShader()));
            lr->SetStartWidth(0.025f);
            lr->SetEndWidth(0.025f);
            lr->SetUseWorldScape(true);
            lr->SetPositionCount(2);
            linePool.push_back({lh, lr});
        }
        auto& it = linePool[used++];
        it.go->SetActive(true);
        return it.lr;
    }

    static void DestroyEspPool() {
        for (auto g : espPool) if (g) GameObject::Destroy(g);
        espPool.clear();
    }

    static void DestroyLinePoolObjects() {
        for (auto& it : linePool) if (it.go) GameObject::Destroy(it.go);
        linePool.clear();
    }

    static void Tracers(int mode) {
        bool run = (mode == 1) ? (frameCount % 3 == 0) : (frameCount % 5 != 0);
        if (!run) return;

        HideLinePool();
        size_t used = 0;
        Vector3 rhp = rightHandT->GetPosition();
        auto& rigs = GetRigs();

        if (mode == 2) {
            float lowest = 1e30f;
            Obj* closest = nullptr;
            for (auto r : rigs) {
                if (PlayerIsLocal(r)) continue;
                float d = Vector3::Distance(headT->GetPosition(), TransformOf(r)->GetPosition());
                if (d < lowest) { lowest = d; closest = r; }
            }
            if (closest) {
                LineRenderer* lr = TakeLine(used);
                Color c = RigColor(closest);
                lr->SetStartColor(c);
                lr->SetEndColor(c);
                lr->SetPosition(1, TransformOf(closest)->GetPosition());
                lr->SetPosition(0, rhp);
            }
            return;
        }

        int ri = 0;
        for (auto r : rigs) {
            if (PlayerIsLocal(r)) continue;

            LineRenderer* lr = TakeLine(used);
            Color c = (mode == 3)
                    ? Color::HSVToRGB(std::fmod(time * 0.12f + (float) ri * 0.17f, 1.0f), 1.0f, 1.0f)
                    : RigColor(r);
            ri++;
            lr->SetStartColor(c);
            lr->SetEndColor(c);
            lr->SetPosition(0, rhp);
            if (mode == 0 || mode == 3 || frameCount % 6 == 0)
                lr->SetPosition(1, TransformOf(r)->GetPosition());
        }
    }

    static void Esp(PrimitiveType shape, Vector3 scale, bool rainbow = false) {
        if (frameCount % 3 != 0) return;
        for (auto g : espPool) if (g) g->SetActive(false);

        size_t used = 0;
        for (auto r : GetRigs()) {
            if (PlayerIsLocal(r)) continue;
            Color c = rainbow
                    ? Color::HSVToRGB(std::fmod(time * 0.12f + (float) used * 0.17f, 1.0f), 1.0f, 1.0f)
                    : RigColor(r);

            GameObject* g;
            if (used < espPool.size()) {
                g = espPool[used];
            } else {
                EnsureLineHolder();
                g = GameObject::CreatePrimitive(shape);
                g->GetTransform()->SetParent(lineRenderHolder->GetTransform());
                g->GetTransform()->SetLocalScale(scale);
                Renderer* rr = (Renderer*) g->GetComponent(Renderer::GetType());
                FixShader(rr);
                if (!espCollide) KillCollider(g);
                espPool.push_back(g);
            }
            used++;
            g->SetActive(true);
            Renderer* rr = (Renderer*) g->GetComponent(Renderer::GetType());
            rr->GetMaterial()->SetColor(c);
            g->GetTransform()->SetPosition(TransformOf(r)->GetPosition());
        }
    }

    static void RecolorPlatform(GameObject* p) {
        if (!p) return;
        Renderer* r = (Renderer*) p->GetComponent(Renderer::GetType());
        if (r && r->GetMaterial()) r->GetMaterial()->SetColor(Col(platformColor));
    }

    static GameObject* SpawnPlatform(Transform* hand, bool slippy) {
        (void) slippy;
        return MakeObj(hand->GetPosition(), hand->GetRotation(), Vector3(0.025f, 0.15f, 0.2f),
                       PrimitiveType::Cube, platformColor);
    }

    static void PlatformLogic(bool left, bool right, bool slippy) {
        if (left) {
            if (!leftPlatform) leftPlatform = SpawnPlatform(leftHandT, slippy);
            else RecolorPlatform(leftPlatform);
        } else if (leftPlatform) { GameObject::Destroy(leftPlatform); leftPlatform = nullptr; }

        if (right) {
            if (!rightPlatform) rightPlatform = SpawnPlatform(rightHandT, slippy);
            else RecolorPlatform(rightPlatform);
        } else if (rightPlatform) { GameObject::Destroy(rightPlatform); rightPlatform = nullptr; }
    }

    static void FlyStep(Vector3 dir) {
        if (!rb) return;
        rb->SetVelocity(Vector3(0, 0, 0));
        Transform* t = rb->GetTransform();
        if (t) t->SetPosition(t->GetPosition() + dir * (25.0f * deltaTime));
    }

    static void WallWalk(float pull) {
        if (!rb || !rightHandT) return;
        if (!rightGrab) {
            walkHave = false;
            return;
        }
        RaycastHit hit;
        Vector3 origin = rightHandT->GetPosition();
        Vector3 dir = rightHandT->GetForward();
        if (Physics::Raycast(origin, dir, hit, 0.25f)) {
            walkNormal = hit.normal;
            walkHave = true;
        }
        if (walkHave) {
            rb->AddForce(walkNormal * -pull, ForceMode::Acceleration);
            rb->AddForce(Vector3(0, 9.81f, 0), ForceMode::Acceleration);
        }
    }

    static void PhysicsTimeStep(float speed) {
        static Method<float> fdt = C_Time().GetMethod("get_fixedDeltaTime", 0);
        static Method<Vector3> grav = C_Physics().GetMethod("get_gravity", 0);
        static Method<void> mp = C_Rigidbody().GetMethod("MovePosition", 1);
        Vector3 disp = (rb->GetVelocity() + grav()) * (fdt() * speed);
        mp.SetInstance(rb);
        mp(rb->GetTransform()->GetPosition() + disp);
    }

    static void FpsCap(float fps) {
        static Method<float> rt = C_Time().GetMethod("get_realtimeSinceStartup", 0);
        float targetDelta = 1.0f / fps;
        float elapsed = rt() - lastTime;
        if (elapsed < targetDelta) {
            int sleepMs = (int) ((targetDelta - elapsed) * 1000.0f);
            if (sleepMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
        }
        lastTime = rt();
    }

    // ---------------- Extended feature helpers ----------------
    static float CapF(float v, float def, float minAbs = 0.001f) {
        return std::fabs(v) > minAbs ? v : def;
    }

    static float PF(const char* name, float def = 0.f) {
        if (!gtPlayer) return def;
        return GetF<float>(gtPlayer, C_Player(), name);
    }

    static void SetPF(const char* name, float v) {
        if (gtPlayer) SetF<float>(gtPlayer, C_Player(), name, v);
    }

    static float PMF(const char* name, float def = 0.f) {
        if (!playerMgr) return def;
        return GetF<float>(playerMgr, C_PM(), name);
    }

    static void SetPMF(const char* name, float v) {
        if (playerMgr) SetF<float>(playerMgr, C_PM(), name, v);
    }

    static void SetRigBool(const char* field, bool v) {
        if (localRig) SetF<bool>(localRig, C_Rig(), field, v);
    }

    static void CaptureBase() {
        if (baseCaptured || !gtPlayer) return;
        baseCaptured = true;
        baseArmReach = CapF(PF("armReach"), 0.4f);
        baseUnStick = CapF(PF("unStickDistance"), 0.05f, 0.00001f);
        baseVelLimit = CapF(PF("velocityLimit"), 50.f);
        baseSlideThreshold = PF("slideJumpThreshold");
        baseSlideFactor = PF("defaultSlideFactor");
        baseFullSlip = PF("fullSlip");
        basePrecision = PF("defaultPrecision");
        baseTeleportGuard = PF("teleportGuard");
        baseSlideSteer = PF("slideSteer");
        basePressDepth = PF("pressDepth");
        baseMaxJump = CapF(PF("maxJumpSpeed"), 9.f, 0.01f);
        baseJumpMult = CapF(PF("jumpMultiplier"), 1.f, 0.01f);
        baseSwimMult = CapF(PF("swimMultiplier"), 1.f);
        baseWaterDrag = PF("waterDrag");
        baseWaterAngularDrag = PF("waterAngularDrag");
        baseBuoyancy = PF("buoyancy");
        baseStrokeSpeed = PF("surfaceJumpStrokeSpeed");
        baseStrokeBoost = PF("surfaceJumpBoost");
        baseStrokeCooldown = PF("surfaceJumpCooldown");
        baseHandSmooth = PF("handVelocitySmoothingTime");
        baseSlideMaxVol = PF("slideMaxVolume");
        basePitchMin = PF("slidePitchMin");
        basePitchMax = PF("slidePitchMax");
        baseSlideHaptic = PF("slideHapticStrength");
        baseSize = CapF(PF("size"), 1.f);

        if (localRig) {
            baseRigR = GetF<float>(localRig, C_Rig(), "red");
            baseRigG = GetF<float>(localRig, C_Rig(), "green");
            baseRigB = GetF<float>(localRig, C_Rig(), "blue");
            baseShowOwnName = GetF<bool>(localRig, C_Rig(), "showOwnName");
            baseCosmeticsHidden = GetF<bool>(localRig, C_Rig(), "cosmeticsHidden");
            baseMuted = GetF<bool>(localRig, C_Rig(), "muted");
            baseDeathHidden = GetF<bool>(localRig, C_Rig(), "deathHidden");
            baseRigName = RigName(localRig);
            Obj* skin = GetF<Obj*>(localRig, C_Rig(), "mainSkin");
            if (skin) baseSkinEnabled = ((Renderer*) skin)->GetEnabled();
        }

        if (playerMgr) {
            baseTapVol = PMF("tapVolume", 0.1f);
            baseTapMinVol = PMF("handTapMinVolume");
            baseTapFullSpeed = PMF("handTapFullSpeed");
            baseTapDelay = PMF("tapDelay");
            baseTapVibTime = PMF("tapVibrationTime");
            baseTapVibStr = PMF("tapVibrationStrength");
            baseTapHapticMin = PMF("tapHapticMinStrength");
            basePulseLength = PMF("pulseLength");
            baseTaggedVibTime = PMF("taggedVibrationTime");
            baseTaggedVibStr = PMF("taggedVibrationStrength");
            baseFreezeDuration = PMF("freezeDuration");
            baseDisableTutorial = GetF<bool>(playerMgr, C_PM(), "disableTutorial");
        }

        if (rb) baseUseGravity = rb->GetUseGravity();
        Obj* pc = GetStaticF<Obj*>(C_NetCtl(), "instance");
        if (pc) baseNoAfkKick = GetF<bool>(pc, C_NetCtl(), "noAfkKick");

        Vector3 g = Physics::GetGravity();
        if (std::fabs(g.y) > 0.01f) baseWorldGravity = g;

        __android_log_print(ANDROID_LOG_INFO, "IIMenuPort",
                            "base armReach=%.3f maxJump=%.3f jumpMult=%.3f velLimit=%.2f unStick=%.4f slideThr=%.3f slideF=%.3f fullSlip=%.3f prec=%.3f steer=%.3f press=%.3f tapVol=%.3f tapDelay=%.3f grav=%.2f size=%.3f name=%s",
                            baseArmReach, baseMaxJump, baseJumpMult, baseVelLimit, baseUnStick,
                            baseSlideThreshold, baseSlideFactor, baseFullSlip, basePrecision, baseSlideSteer,
                            basePressDepth, baseTapVol, baseTapDelay, baseWorldGravity.y, baseSize,
                            baseRigName.c_str());
    }

    static void ApplySpeed(float maxJump, float jumpMult) {
        SetPF("maxJumpSpeed", maxJump);
        SetPF("jumpMultiplier", jumpMult);
    }

    static void RestoreSpeed() {
        SetPF("maxJumpSpeed", baseMaxJump);
        SetPF("jumpMultiplier", baseJumpMult);
    }

    static void ApplyArm(float mult) {
        SetPF("armReach", baseArmReach * mult);
    }

    static void RestoreArm() {
        SetPF("armReach", baseArmReach);
    }

    static void ApplyPlayerSize(float s) {
        s = std::max(0.2f, std::min(5.0f, s));
        SetPF("size", s);
        Transform* t = TransformOf(localRig);
        if (t) t->SetLocalScale(Vector3(s, s, s));
    }

    static void ResetPlayerSize() {
        ApplyPlayerSize(baseSize > 0.2f ? baseSize : 1.0f);
    }

    static void ApplyRigScale(float x, float y, float z) {
        Transform* t = TransformOf(localRig);
        if (t) t->SetLocalScale(Vector3(x, y, z));
    }

    static void ResetRigScale() {
        Transform* t = TransformOf(localRig);
        if (t) {
            float s = CapF(PF("size"), 1.f);
            t->SetLocalScale(Vector3(s, s, s));
        }
    }

    static void RestoreColor() {
        SetPlayerColor(baseRigR, baseRigG, baseRigB);
    }

    static void SetLocalRigName(const std::string& n) {
        if (!localRig) return;
        Obj* txt = GetF<Obj*>(localRig, C_Rig(), "playerText");
        if (!txt) return;
        static Method<void> set_text = Class("UnityEngine.UI", "Text").GetMethod("set_text", 1);
        if (!set_text.IsValid()) return;
        set_text.SetInstance(txt);
        set_text(CreateMonoString(n));
    }

    static void RestoreRigName() {
        SetLocalRigName(baseRigName);
    }

    static void SetRigHeadPosOffset(int axis, float value) {
        Obj* head = GetF<Obj*>(localRig, C_Rig(), "head");
        if (!head) return;
        Field<Vector3> f = C_IKRigger().GetField("positionOffset");
        if (!f.IsValid()) return;
        f.SetInstance(head);
        Vector3 v = f.Get();
        if (axis == 0) v.x = value; else if (axis == 1) v.y = value; else v.z = value;
        f.Set(v);
    }

    static void ClearGunSpawns() {
        for (auto g : gunSpawns) if (g) GameObject::Destroy(g);
        gunSpawns.clear();
    }

    static void SpawnGunPrimitive(Vector3 pos, Vector3 scale, RGBA c) {
        if (gunSpawns.size() > 120) {
            if (gunSpawns.front()) GameObject::Destroy(gunSpawns.front());
            gunSpawns.erase(gunSpawns.begin());
        }
        GameObject* o = MakeObj(pos, Quaternion::identity, scale, PrimitiveType::Cube, c);
        KillCollider(o);
        gunSpawns.push_back(o);
    }

    static void ClearOrbitOrbs() {
        for (auto g : orbitObjs) if (g) GameObject::Destroy(g);
        orbitObjs.clear();
    }

    static void UpdateOrbitOrbs(int count, float speed, float radius) {
        if (!headT) return;
        while ((int) orbitObjs.size() < count) {
            int idx = (int) orbitObjs.size();
            Color c = Color::HSVToRGB((float) idx / (float) std::max(1, count), 1.f, 1.f);
            GameObject* o = MakeObj(headT->GetPosition() + Vector3(0, 0.3f, 0),
                                    Quaternion::identity, Vector3(0.12f, 0.12f, 0.12f),
                                    PrimitiveType::Sphere, {c.r, c.g, c.b, 1.0f});
            KillCollider(o);
            orbitObjs.push_back(o);
        }
        for (int i = 0; i < (int) orbitObjs.size(); i++) {
            if (i >= count) { if (orbitObjs[i]) orbitObjs[i]->SetActive(false); continue; }
            GameObject* o = orbitObjs[i];
            if (!o) continue;
            o->SetActive(true);
            float a = time * speed + (float) i * 6.2831853f / (float) count;
            Vector3 p = headT->GetPosition() +
                        Vector3(std::cos(a) * radius,
                                std::sin(time * 2.5f + (float) i) * 0.18f + 0.2f,
                                std::sin(a) * radius);
            o->GetTransform()->SetPosition(p);
            Color c = Color::HSVToRGB(std::fmod(time * 0.15f + (float) i / (float) count, 1.0f), 1.f, 1.f);
            Renderer* rr = (Renderer*) o->GetComponent(Renderer::GetType());
            if (rr) {
                FixShader(rr);
                rr->GetMaterial()->SetColor(c);
            }
        }
    }

    static void StartBackflip() {
        backflipStart = time;
        if (headT) {
            Vector3 f = headT->GetForward();
            Vector3 flat(f.x, 0.0f, f.z);
            float len = std::sqrt(flat.x * flat.x + flat.y * flat.y + flat.z * flat.z);
            backflipForward = len > 0.001f ? flat / len : Vector3(0, 0, 1);
        }
        if (rb) rb->SetVelocity(Vector3(0, 11.0f, 0) - backflipForward * 6.0f);
    }

    static void TickBackflip() {
        if (!rb) return;
        float t = time - backflipStart;
        if (t > 1.4f) {
            SetRigHeadOffset(0, 0.0f, false);
            return;
        }
        float upAmt, backAmt;
        if (t < 0.35f) { upAmt = 12.f; backAmt = -5.f; }
        else if (t < 0.7f) { upAmt = 3.f; backAmt = -10.f; }
        else if (t < 1.1f) { upAmt = -6.f; backAmt = -6.f; }
        else { upAmt = -2.f; backAmt = -2.f; }
        rb->SetVelocity(Vector3(0, upAmt, 0) + backflipForward * backAmt);
        SetRigHeadOffset(0, (t / 1.1f) * 360.0f, false);
    }

    static void StopBackflip() {
        SetRigHeadOffset(0, 0.0f, false);
    }

    static void HeadBangTick() {
        float period = 60.0f / 159.0f;
        float phase = std::fmod(time, period) / period;
        SetRigHeadOffset(0, phase < 0.15f ? 50.0f : 0.0f, false);
    }

    static void ApplyWorldGravity(float mult) {
        Physics::SetGravity(baseWorldGravity * mult);
    }

    static void SetAllLights(bool on) {
        auto arr = GameObject::FindObjectsOfType(Class("UnityEngine", "Light").GetMonoType());
        if (!arr) return;
        for (auto o : arr->ToVector()) if (o) SetBehaviourEnabled((Obj*) o, on);
    }

    static void JoinRoomCode(const std::string& code) {
        SendNotification("<color=grey>[</color><color=green>JOIN</color><color=grey>]</color> Joining " +
                         code + "...", false);
        bool ok = false;
        try { ok = PhotonNetwork::JoinRoom(code, nullptr); } catch (...) {}
        if (!ok)
            SendNotification("<color=grey>[</color><color=red>JOIN</color><color=grey>]</color> Failed to join " +
                             code, true);
    }

    static std::string CurrentRoomName() {
        try {
            Room* r = PhotonNetwork::GetCurrentRoom();
            if (r) return r->GetName();
        } catch (...) {}
        return "";
    }

    static std::vector<Btn*> CategoryList(int cat) {
        std::vector<Btn*> out;
        if (cat == 11 || cat == 12) {
            out.push_back(&buttons[cat][0]);
            const auto& names = (cat == 11) ? favorites : enabledList;
            for (auto& n : names) {
                Btn* b = FindButton(n);
                if (b) out.push_back(b);
            }
            return out;
        }
        for (auto& b : buttons[cat]) out.push_back(&b);
        return out;
    }

    static Btn* FindButton(const std::string& text) {
        for (size_t c = 0; c < buttons.size(); c++) {
            if (c == 11 || c == 12) continue;
            for (auto& b : buttons[c]) if (b.text == text) return &b;
        }
        return nullptr;
    }

    static int CategoryOf(const Btn* btn) {
        for (size_t c = 0; c < buttons.size(); c++)
            for (auto& b : buttons[c]) if (&b == btn) return (int) c;
        return -1;
    }

    static bool IsFavorite(const std::string& n) {
        return std::find(favorites.begin(), favorites.end(), n) != favorites.end();
    }

    static void ToggleFavorite(Btn* info) {
        if (info->text == "Exit Favorite Mods") return;
        auto it = std::find(favorites.begin(), favorites.end(), info->text);
        if (it != favorites.end()) favorites.erase(it);
        else favorites.push_back(info->text);
    }

    static void LoadEnabled() {
        enabledList.clear();
        for (size_t c = 0; c < buttons.size(); c++) {
            if (c == 11 || c == 12) continue;
            for (auto& b : buttons[c]) if (b.enabled) enabledList.push_back(b.text);
        }
    }

    static int LastPage() {
        int n = (int) CategoryList(currentCategory).size();
        return (int) std::ceil(n / 8.0) - 1;
    }

    static void ReloadMenu() {
        if (menu) {
            GameObject::Destroy(menu);
            menu = nullptr;
        }
        btnObjs.clear();
    }

    static GameObject* MakeMenuButton(GameObject* menuObj, Vector3 pos, Vector3 scale, const std::string& name) {
        GameObject* b = MakeObj(pos, Quaternion::identity, scale, PrimitiveType::Cube, buttonColor,
                                menuObj->GetTransform());
        KillCollider(b);
        BtnObj bo;
        bo.go = b;
        bo.name = name;
        btnObjs.push_back(bo);
        return b;
    }

    static void SetButtonColor(GameObject* button, bool enabled) {
        Renderer* r = (Renderer*) button->GetComponent(Renderer::GetType());
        if (!r) return;
        FixShader(r);                             // ← add
        r->GetMaterial()->SetColor(Col(enabled ? buttonPressedColor : buttonColor));
    }

    static void RenderMenu() {
        btnObjs.clear();

        menu = MakeObj(Vector3(0, 0, 0), Quaternion::identity, Vector3(0.1f, 0.3f, 0.3825f),
                       PrimitiveType::Cube, {0, 0, 0, 0});
        KillCollider(menu);
        Transform* menuT = menu->GetTransform();

        GameObject* bg = MakeObj(Vector3(0.1f, 0, 0), Quaternion::identity, Vector3(0.1f, 1, 1),
                                 PrimitiveType::Cube, bgColor, menuT);
        KillCollider(bg);

        GameObject* canvasObject = MakeObj(Vector3(0, 0, 0), Quaternion::identity, Vector3(1, 1, 1),
                                           PrimitiveType::Cube, {0, 0, 0, 0}, menuT);
        Canvas* canvas = (Canvas*) canvasObject->AddComponent(Canvas::GetType());
        KillCollider(canvasObject);
        CanvasScaler* scaler = (CanvasScaler*) canvasObject->AddComponent(CanvasScaler::GetType());
        canvasObject->AddComponent(GraphicRaycaster::GetType());
        canvas->SetRenderMode(RenderMode::WorldSpace);
        scaler->SetDynamicPixelsPerUnit(1000.0f);

        MenuText(canvasObject,
                 menuName + "<color=grey>[</color><color=white>" + std::to_string(currentPage + 1) +
                 "</color><color=grey>]</color>",
                 textColor, Vector3(0.11f, 0, 0.175f), Vector2(1, 0.1f));

        if (time > notifactionResetTime) currentNotification = "";
        MenuText(canvasObject, currentNotification, textColor, Vector3(0.11f, 0, 0.275f), Vector2(1, 0.1f));

        MakeMenuButton(menu, Vector3(0.1f, 0.0f, 0.225f), Vector3(0.09f, 0.9f, 0.08f), "@Disconnect");
        MenuText(canvasObject, "Disconnect", textColor, Vector3(0.11f, 0, 0.225f), Vector2(1, 0.1f));

        MakeMenuButton(menu, Vector3(0.1f, -0.175f, -0.225f), Vector3(0.09f, 0.09f, 0.09f), "@GlobalReturn");
        MenuText(canvasObject, "<", textColor, Vector3(0.11f, -0.175f, -0.225f), Vector2(1, 0.1f));

        MakeMenuButton(menu, Vector3(0.1f, 0.2f, 0), Vector3(0.09f, 0.2f, 0.9f), "@PreviousPage");
        MenuText(canvasObject, "<", textColor, Vector3(0.11f, 0.2f, 0), Vector2(1, 0.1f));

        MakeMenuButton(menu, Vector3(0.1f, -0.2f, 0), Vector3(0.09f, 0.2f, 0.9f), "@NextPage");
        MenuText(canvasObject, ">", textColor, Vector3(0.11f, -0.2f, 0), Vector2(1, 0.1f));

        auto list = CategoryList(currentCategory);
        int start = currentPage * 8;

        auto clamp01 = [](float v) { return std::max(0.0f, std::min(1.0f, v)); };
        RGBA favText = {
                clamp01(textColor.r + (favoriteColor == 0 ? 1.0f : 0.2f)),
                clamp01(textColor.g + (favoriteColor == 1 ? -0.1f : (favoriteColor == 0 ? -0.1f : 0.2f))),
                clamp01(textColor.b + (favoriteColor == 2 ? -0.1f : (favoriteColor == 0 ? -0.2f : 0.2f))),
                clamp01(textColor.a + (favoriteColor == 3 ? -0.7f : 0.0f))
        };

        int i = 0;
        for (int idx = start; idx < (int) list.size() && i < 8; idx++, i++) {
            Btn* data = list[idx];
            float z = 0.13f - (i * 0.04f);
            GameObject* b = MakeMenuButton(menu, Vector3(0.105f, 0, z), Vector3(0.09f, 0.9f, 0.08f),
                                           "@" + data->text);
            MenuText(canvasObject, data->text, IsFavorite(data->text) ? favText : textColor,
                     Vector3(0.11f, 0, z), Vector2(1, 0.1f));
            SetButtonColor(b, data->enabled);
        }

        float nativeScale = 1.0f;
        {
            nativeScale = GetF<float>(gtPlayer, C_Player(), "size");
            if (nativeScale <= 0.0f) nativeScale = 1.0f;
        }
        menuT->SetLocalScale(Vector3(0.1f, 0.3f, 0.3825f) * nativeScale * menuscale);
        RecenterMenu();
        __android_log_print(ANDROID_LOG_INFO, "IIMenuPort", "RenderMenu created menu=%p pos=%.2f,%.2f,%.2f", (void*) menu,
                            menuT->GetPosition().x, menuT->GetPosition().y, menuT->GetPosition().z);
    }

    static void RenderReference() {
        Transform* parent = righthand ? leftHandT : rightHandT;
        reference = MakeObj(Vector3(0, 0, 0), Quaternion::identity, Vector3(0.01f, 0.01f, 0.01f),
                            PrimitiveType::Sphere, bgColor, parent);
        KillCollider(reference);   // touches are resolved by proximity (see HandleButtonTouches)
        reference->GetTransform()->SetLocalPosition(Vector3(0.01f, -0.117f, 0.05f));
        reference->SetLayer(2);
    }

    static void RecenterMenu() {
        if (!menu || !camT) return;

        Transform* menuT = menu->GetTransform();
        if (!menuT) return;

        float distance = 0.7f;

        // Position in front of the camera
        Vector3 targetPos = camT->GetPosition() + camT->GetForward() * distance + camT->GetUp() * 0.03f;
        menuT->SetPosition(targetPos);

        Quaternion camRot = camT->GetRotation();
        Quaternion offset = Quaternion::FromEuler(Vector3(-90.0f, -90.0f, 180.0f));

        menuT->SetRotation(camRot * offset);
    }

    static void PressButton(const std::string& goName) {
        PlayButtonSound();

        if (goName == "Disconnect") { ReloadMenu(); ReturnToSinglePlayer(); return; }
        if (goName == "PreviousPage") {
            int last = LastPage();
            currentPage--;
            if (currentPage < 0) currentPage = last;
            ReloadMenu();
            return;
        }
        if (goName == "NextPage") {
            int last = LastPage();
            currentPage++;
            currentPage %= (last + 1);
            ReloadMenu();
            return;
        }
        if (goName == "GlobalReturn") { currentCategory = 0; currentPage = 0; ReloadMenu(); return; }

        Btn* button = FindButton(goName);
        if (!button) {
            for (int c : {11, 12}) if (buttons[c][0].text == goName) button = &buttons[c][0];
        }
        if (!button) return;

        if (leftGrab) {
            ToggleFavorite(button);
            ReloadMenu();
            return;
        }

        auto tipNote = [&](bool on) {
            if (!button->tip.empty() && buttonNotifications)
                SendNotification(std::string("<color=grey>[</color><color=") + (on ? "green>ENABLE" : "red>DISABLE") +
                                 "</color><color=grey>]</color> " + button->tip, false);
        };

        if (button->togglable) {
            button->enabled = !button->enabled;
            ReloadMenu();
            if (button->enabled) {
                tipNote(true);
                if (button->enableMethod) button->enableMethod();
            } else {
                tipNote(false);
                if (button->disableMethod) button->disableMethod();
            }
        } else {
            ReloadMenu();
            tipNote(true);
            if (button->method) button->method();
        }

        if (CategoryOf(button) == 12 && !enabledRecent) LoadEnabled();
    }

    static void HandleButtonTouches() {
        if (!menu || !reference) return;
        Vector3 fp = reference->GetTransform()->GetPosition();

        std::string pressed;
        for (auto& b : btnObjs) {
            Vector3 lp = InverseTransformPoint(b.go->GetTransform(), fp);
            bool inside = std::fabs(lp.x) < 1.2f && std::fabs(lp.y) < 0.55f && std::fabs(lp.z) < 0.55f;
            if (b.armed && inside && !b.inside) {
                if (time > buttonClickDelay) {
                    buttonClickDelay = time + 0.2f;
                    pressed = b.name.substr(1);
                }
            }
            b.inside = inside;
            b.armed = true;
            if (!pressed.empty()) break;
        }
        if (!pressed.empty()) PressButton(pressed);
    }

    static void Fbt() {
        Vector3 rPos = rightHandT->GetPosition();
        Vector3 lPos = leftHandT->GetPosition();
        Vector3 headFwd = camT->GetForward();
        Vector3 handDir = Vector3::Normalize(rPos - lPos);
        Vector3 up(0, 1, 0);
        Vector3 shoulderFwd = Cross(handDir, up);
        Vector3 headFwdFlat = Vector3::Normalize(Vector3(headFwd.x, 0.0f, headFwd.z));
        Vector3 finalFwd = Vector3::Normalize(Vector3::Lerp(shoulderFwd, headFwdFlat, 0.3f));
        camT->SetRotation(Quaternion::LookRotation(finalFwd, up));
    }

    static void ApplyTheme(int idx) {
        static const Theme themes[11] = {
                {{1.0f, 0.5f, 0.0f, 1}, {1.0f, 0.7450981f, 0.4901961f, 1}, {0.666f, 0.333f, 0.0f, 1}, {0.333f, 0.150f, 0.0f, 1}},
                {{1.0f, 0.0f, 0.0f, 1}, {1.0f, 1.0f, 1.0f, 1}, {0.0f, 0.0f, 0.0f, 1}, {1.0f, 0.0f, 0.0f, 1}},
                {{0.0f, 1.0f, 0.0f, 1}, {1.0f, 1.0f, 1.0f, 1}, {0.0f, 0.0f, 0.0f, 1}, {0.0f, 1.0f, 0.0f, 1}},
                {{0.0f, 0.0f, 1.0f, 1}, {1.0f, 1.0f, 1.0f, 1}, {0.0f, 0.0f, 0.0f, 1}, {0.0f, 0.0f, 1.0f, 1}},
                {{0.5f, 0.0f, 0.5f, 1}, {1.0f, 0.9f, 1.0f, 1}, {0.25f, 0.0f, 0.25f, 1}, {0.7f, 0.0f, 0.7f, 1}},
                {{0.0f, 0.7f, 0.7f, 1}, {1.0f, 0.2f, 0.8f, 1}, {0.0f, 0.3f, 0.3f, 1}, {1.0f, 0.0f, 0.7f, 1}},
                {{0.9f, 0.7f, 0.1f, 1}, {0.0f, 0.0f, 0.0f, 1}, {0.2f, 0.2f, 0.2f, 1}, {1.0f, 0.84f, 0.0f, 1}},
                {{0.7f, 0.9f, 1.0f, 1}, {0.1f, 0.2f, 0.4f, 1}, {0.5f, 0.7f, 0.9f, 1}, {0.2f, 0.4f, 0.8f, 1}},
                {{0.6f, 0.0f, 0.0f, 1}, {1.0f, 0.7f, 0.2f, 1}, {0.2f, 0.0f, 0.0f, 1}, {1.0f, 0.3f, 0.0f, 1}},
                {{0.05f, 0.05f, 0.1f, 1}, {0.6f, 0.8f, 1.0f, 1}, {0.1f, 0.1f, 0.2f, 1}, {0.4f, 0.6f, 1.0f, 1}},
                {{0.125f, 0.125f, 0.125f, 1}, {1.0f, 1.0f, 0.9f, 1}, {0.111f, 0.111f, 0.222f, 1}, {0.111f, 0.111f, 0.67f, 1}},
        };
        bgColor = themes[idx].bg;
        textColor = themes[idx].text;
        buttonColor = themes[idx].button;
        buttonPressedColor = themes[idx].pressed;
        if (boardMaterial) boardMaterial->SetColor(Col(bgColor));
    }

    static void SetupBoards(int modCount) {
        if (motdDone) return;
        GameObject* room = GameObject::Find("Environment Objects/LocalObjects_Prefab/TreeRoom");
        if (!room) return;

        Transform* rt = room->GetTransform();
        static Method<int> childCount = C_Transform().GetMethod("get_childCount", 0);
        static Method<Transform*> getChild = C_Transform().GetMethod("GetChild", 1);
        childCount.SetInstance(rt);
        int n = childCount();
        int boardIdx = 0;
        for (int i = 0; i < n; i++) {
            getChild.SetInstance(rt);
            Transform* child = getChild(i);
            if (!child) continue;
            GameObject* go = ((Component*) child)->GetGameObject();
            std::string name = go->GetName();
            if (name.find("UnityTempFile") != std::string::npos) {
                boardIdx++;
                if (boardIdx == 6) {
                    boardMaterial = (Material*) Material::GetClass().CreateNewObjectParameters();
                    {
                        Shader* s = Shader::Find("Universal Render Pipeline/Lit");
                        if (!s) s = Shader::Find("Standard");
                        if (!s) s = Shader::Find("Unlit/Color");
                        if (s) boardMaterial->SetShader(s);
                    }
                    Renderer* r = (Renderer*) go->GetComponent(Renderer::GetType());
                    r->SetMaterial(boardMaterial);
                    boardMaterial->SetColor(Col(bgColor));
                    break;
                }
            }
        }

        static Class tmp("TMPro", "TextMeshPro", Image("Unity.TextMeshPro"));
        GameObject* head = GameObject::Find("Environment Objects/LocalObjects_Prefab/TreeRoom/motdHeadingText");
        GameObject* body = GameObject::Find("Environment Objects/LocalObjects_Prefab/TreeRoom/motdBodyText");
        if (head) {
            Component* c = head->GetComponent(tmp);
            if (c) {
                static Method<void> setText = tmp.GetMethod("set_text", 1);
                setText.SetInstance(c);
                setText(CreateMonoString("Thanks for using ii's Stupid Menu!"));
            }
        }
        if (body) {
            Component* c = body->GetComponent(tmp);
            if (c) {
                static Method<void> setSize = tmp.GetMethod("set_fontSize", 1);
                static Method<void> setText = tmp.GetMethod("set_text", 1);
                setSize.SetInstance(c);
                setSize(100.0f);
                setText.SetInstance(c);
                std::string msg = std::string("You are currently using build ") + version +
                                  ". This menu was created by iiDk (@crimsoncauldron) on Discord. There are a total of <b>" +
                                  std::to_string(modCount) +
                                  "</b> mods on this menu. This menu runs completely standalone. "
                                  "<color=red>I, iiDk, am not responsible for any bans using this menu.</color> "
                                  "If you get banned while using this, it's your responsibility.";
                setText(CreateMonoString(msg));
            }
        }
        motdDone = true;
    }

    static Btn B(const char* text, std::function<void()> method, bool togglable, const char* tip,
                 std::function<void()> enable = nullptr, std::function<void()> disable = nullptr,
                 bool enabled = false) {
        Btn b;
        b.text = text;
        b.method = method;
        b.togglable = togglable;
        b.tip = tip ? tip : "";
        b.enableMethod = enable;
        b.disableMethod = disable;
        b.enabled = enabled;
        return b;
    }

    static Btn Exit(const char* text) {
        return B(text, []() { currentCategory = 0; currentPage = 0; }, false,
                 "Returns you back to the main category.");
    }

    static Btn OpenCat(const char* text, int cat, const char* tip) {
        return B(text, [cat]() { currentCategory = cat; currentPage = 0; }, false, tip);
    }

    static void BuildButtons() {
        buttons.clear();
        buttons.resize(19);

        auto armBtn = [](const char* name, float mult, const char* tip) {
            return B(name, [mult]() { ApplyArm(mult); }, true, tip, nullptr, []() { RestoreArm(); });
        };
        auto speedRel = [](const char* name, float mj, float jm, const char* tip) {
            return B(name, [mj, jm]() { ApplySpeed(baseMaxJump * mj, baseJumpMult * jm); }, true, tip,
                     nullptr, []() { RestoreSpeed(); });
        };
        auto colorBtn = [](const char* name, float r, float g, float b, const char* tip) {
            return B(name, [r, g, b]() { SetPlayerColor(r, g, b); }, true, tip, nullptr,
                     []() { RestoreColor(); });
        };
        auto sizeBtn = [](const char* name, float s, const char* tip) {
            return B(name, [s]() { ApplyPlayerSize(s); }, true, tip, nullptr,
                     []() { ResetPlayerSize(); });
        };
        auto rigScaleBtn = [](const char* name, float x, float y, float z, const char* tip) {
            return B(name, [x, y, z]() { ApplyRigScale(x, y, z); }, true, tip, nullptr,
                     []() { ResetRigScale(); });
        };
        auto joinBtn = [](const char* code) {
            std::string c(code);
            std::string label = "Join " + c;
            std::string tip = "Joins room code " + c + ".";
            return B(label.c_str(), [c]() { JoinRoomCode(c); }, false, tip.c_str());
        };

        // ---------------- Main [0] ----------------
        buttons[0] = {
                OpenCat("Settings", 2, "Opens the settings category."),
                OpenCat("Favorite Mods", 11, "Opens your favorite mods."),
                B("Enabled Mods", []() { currentCategory = 12; currentPage = 0; LoadEnabled(); }, false,
                  "Opens your enabled mods."),
                OpenCat("Movement Mods", 3, "Opens the movement category."),
                OpenCat("Speed Mods", 13, "Opens the speed category."),
                OpenCat("Arm Mods", 14, "Opens the arm reach category."),
                OpenCat("Physics Mods", 15, "Opens the movement physics category."),
                OpenCat("Player Mods", 16, "Opens the player settings category."),
                OpenCat("Fun Mods", 4, "Opens the fun category."),
                OpenCat("Advantage Mods", 5, "Opens the advantage category."),
                OpenCat("Rig Mods", 6, "Opens the rig category."),
                OpenCat("Color Mods", 17, "Opens the color category."),
                OpenCat("Visual Mods", 8, "Opens the visual category."),
                OpenCat("World Mods", 18, "Opens the world category."),
                OpenCat("Misc Mods", 7, "Opens the misc category."),
                OpenCat("Overpowered Mods", 9, "Opens the op category."),
                OpenCat("Safety Mods", 10, "Opens the safety category."),
        };

        // ---------------- Settings [2] ----------------
        buttons[2] = {
                Exit("Exit Settings"),
                B("Change Menu Theme", []() { themeIndex++; themeIndex %= 11; ApplyTheme(themeIndex); }, false,
                  "Changes the theme of the menu."),
                B("Change Platform Theme", []() {
                    static const RGBA pal[8] = {
                            {0.6f, 0.6f, 0.6f, 1}, {1.0f, 0.2f, 0.2f, 1}, {0.2f, 0.8f, 0.3f, 1},
                            {0.2f, 0.5f, 1.0f, 1}, {1.0f, 0.8f, 0.1f, 1}, {0.8f, 0.2f, 0.9f, 1},
                            {0.1f, 0.9f, 0.9f, 1}, {1.0f, 0.5f, 0.0f, 1}};
                    static int idx = 0;
                    idx = (idx + 1) % 8;
                    platformColor = pal[idx];
                    RecolorPlatform(leftPlatform);
                    RecolorPlatform(rightPlatform);
                }, false, "Changes the color of spawned platforms."),
                B("Change Button Sound", []() {
                    static const int sounds[5] = {8, 66, 67, 84, 106};
                    buttonIndex++;
                    buttonIndex %= 5;
                    buttonSound = sounds[buttonIndex];
                }, false, "Changes the button sound."),
                B("Change Favorite Color", []() { favoriteColor++; favoriteColor %= 4; }, false,
                  "Changes the text color of favorite mods."),
                B("Change Menu Scale", []() {
                    menuscale += 0.1f;
                    if (menuscale > 1.5f) menuscale = 0.3f;
                }, false, "Changes the menu scale."),
                B("Freeze Player in Menu", []() {
                    if (menu) {
                        if (!closeHave) {
                            closePosition = rb->GetTransform()->GetPosition();
                            closeHave = true;
                        } else {
                            rb->GetTransform()->SetPosition(closePosition);
                            rb->SetVelocity(Vector3(0, 0, 0));
                        }
                    } else closeHave = false;
                }, true, "Freezes your character while in the menu.", nullptr, nullptr, true),
                B("Button Notifications", []() { buttonNotifications = true; }, true,
                  "Shows notifications when clicking menu buttons, may cause lag.", nullptr,
                  []() { buttonNotifications = false; }, true),
                B("Enabled Recent", []() { enabledRecent = true; }, true,
                  "Shows recently disabled mods in enabled mods.", nullptr, []() { enabledRecent = false; }),
                B("Offset Menu Rotation", []() { offrot = true; }, true, "Offsets the menu rotation.", nullptr,
                  []() { offrot = false; }, true),
                B("Right Hand", []() { righthand = true; }, true, "Lets you switch menu hand.", nullptr,
                  []() { righthand = false; }),
                B("Lerp Menu", []() { LerpMenu = true; }, true, "Makes the menu Lerped.", nullptr,
                  []() { LerpMenu = false; }),
                B("High Punch Power", nullptr, true, "Makes punch mod more powerful.",
                  []() { highPunchPower = true; }, []() { highPunchPower = false; }),
                B("ESP Collisions", nullptr, true, "Makes ESP have collisions.",
                  []() { DestroyLinePoolObjects(); DestroyEspPool(); espCollide = true; },
                  []() { DestroyLinePoolObjects(); DestroyEspPool(); espCollide = false; }),
                B("Disable All Mods", []() {
                    for (size_t c = 0; c < buttons.size(); c++) {
                        if (c == 11 || c == 12) continue;
                        for (auto& b : buttons[c]) {
                            if (b.enabled) {
                                b.enabled = false;
                                if (b.disableMethod) { try { b.disableMethod(); } catch (...) {} }
                            }
                        }
                    }
                    enabledList.clear();
                }, false, "Turns off every enabled mod."),
        };

        // ---------------- Movement [3] ----------------
        buttons[3] = {
                Exit("Exit Movement Mods"),
                B("Platforms", []() { PlatformLogic(leftGrab, rightGrab, false); }, true,
                  "Spawns platforms when pressing grip."),
                B("Trigger Platforms", []() { PlatformLogic(leftTrigger, rightTrigger, false); }, true,
                  "Spawns platforms when pressing trigger."),
                B("Frozone", []() { PlatformLogic(leftGrab, rightGrab, true); }, true,
                  "Spawns slippy platforms when pressing grip."),
                B("Fly", []() {
                    if (rightPrimary) FlyStep(headT->GetForward());
                }, true, "Lets you fly around while holding A."),
                B("Trigger Fly", []() {
                    if (rightTrigger) FlyStep(headT->GetForward());
                }, true, "Lets you fly around while holding trigger."),
                B("Hand Fly", []() {
                    if (rightPrimary) FlyStep(rightHandT->GetForward());
                }, true, "Lets you fly around with your hand while holding A."),
                B("Slow Time", []() { PhysicsTimeStep(-0.15f); }, true, "Slows down physics."),
                B("Quick Time", []() { PhysicsTimeStep(0.15f); }, true, "Speeds up physics."),
                B("Up And Down", []() {
                    // TS passed (175 * dt) as the ForceMode argument which truncates to VelocityChange (2)
                    if (rightTrigger && rightGrab) rb->SetVelocity(Vector3(0, 0, 0));
                    if (rightTrigger && !rightGrab) rb->AddForce(Vector3(0, 1, 0), ForceMode::VelocityChange);
                    if (!rightTrigger && rightGrab) rb->AddForce(Vector3(0, -1, 0), ForceMode::VelocityChange);
                }, true, "Makes you go up when holding trigger, and down when holding grip."),
                B("Size Changer", []() {
                    float s = GetF<float>(gtPlayer, C_Player(), "size");
                    if (s <= 0.0f) s = 1.0f;
                    if (rightTrigger) s += 0.01f;
                    if (leftTrigger) s -= 0.01f;
                    if (s < 0.2f) s = 0.2f;
                    if (s > 5.0f) s = 5.0f;
                    if (rightTrigger || leftTrigger) {
                        SetF<float>(gtPlayer, C_Player(), "size", s);
                        Transform* rt = TransformOf(localRig);
                        if (rt) rt->SetLocalScale(Vector3(1, 1, 1) * s);
                    }
                }, true, "Makes you able to change size with triggers.", nullptr, []() {
                    SetF<float>(gtPlayer, C_Player(), "size", 1.0f);
                    Transform* rt = TransformOf(localRig);
                    if (rt) rt->SetLocalScale(Vector3(1, 1, 1));
                }),
                B("Checkpoint", []() {
                    if (rightGrab && !rightPrimary) {
                        if (!checkpoint) {
                            checkpoint = MakeObj(rightHandT->GetPosition(), Quaternion::identity,
                                                 Vector3(0.2f, 0.2f, 0.2f), PrimitiveType::Cube, bgColor);
                            KillCollider(checkpoint);
                        } else checkpoint->GetTransform()->SetPosition(rightHandT->GetPosition());
                    }
                    if (rightPrimary && checkpoint) {
                        TeleportPlayer(checkpoint->GetTransform()->GetPosition());
                        rb->SetVelocity(Vector3(0, 0, 0));
                    }
                }, true, "Place a checkpoint with grip and teleport to it with A.", nullptr, []() {
                    if (checkpoint) { GameObject::Destroy(checkpoint); checkpoint = nullptr; }
                }),
                B("Rewind", []() {
                    if (rightTrigger) {
                        if (!positions.empty()) {
                            RewindFrame f = positions.back();
                            TeleportPlayer(f.pos);
                            leftHandT->SetPosition(f.lh);
                            rightHandT->SetPosition(f.rh);
                            leftHandT->SetRotation(f.lr);
                            rightHandT->SetRotation(f.rr);
                            rb->SetVelocity(f.vel);
                            positions.pop_back();
                        }
                    } else {
                        positions.push_back({bodyT->GetPosition(), leftHandT->GetPosition(), rightHandT->GetPosition(),
                                             rb->GetVelocity(), leftHandT->GetRotation(), rightHandT->GetRotation()});
                        if (positions.size() > 8640) positions.erase(positions.begin());
                    }
                }, true, "Brings you back in time when holding trigger.", nullptr, []() { positions.clear(); }),
                B("No Tag Freeze", []() { SetF<bool>(gtPlayer, C_Player(), "disableMovement", false); }, true,
                  "Disables tag freeze on your character."),
                B("Low Gravity", []() { rb->AddForce(Vector3(0, 6.66f, 0), ForceMode::Acceleration); }, true,
                  "Makes gravity lower on your character."),
                B("Zero Gravity", []() { rb->AddForce(Vector3(0, 9.81f, 0), ForceMode::Acceleration); }, true,
                  "Cancels gravity on your character."),
                B("High Gravity", []() { rb->AddForce(Vector3(0, -7.77f, 0), ForceMode::Acceleration); }, true,
                  "Makes gravity higher on your character."),
                B("Weak Wall Walk", []() { WallWalk(5.0f); }, true,
                  "Makes you get brought towards any wall you touch when holding grip, but weaker."),
                B("Wall Walk", []() { WallWalk(9.81f); }, true,
                  "Makes you get brought towards any wall you touch when holding grip."),
                B("Teleport Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && !perviousTeleportKey) {
                            TeleportPlayer(g.pointer->GetTransform()->GetPosition());
                            rb->SetVelocity(Vector3(0, 0, 0));
                        }
                        perviousTeleportKey = rightTrigger;
                    }
                }, true, "Teleports you to wherever your hand desires."),
                B("Airstrike Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && !perviousTeleportKey) {
                            TeleportPlayer(Vector3(0, 30, 0) + g.pointer->GetTransform()->GetPosition());
                            rb->SetVelocity(Vector3(0, 0, 0));
                        }
                        perviousTeleportKey = rightTrigger;
                    }
                }, true, "Teleports you to wherever your hand desires, except farther up, then launches you back down."),
                B("Airstrike Random", []() {
                    auto& rigs = GetRigs();
                    if (rigs.empty()) return;
                    Obj* r = rigs[rand() % rigs.size()];
                    TeleportPlayer(Vector3(0, 30, 0) + TransformOf(r)->GetPosition());
                    rb->SetVelocity(Vector3(0, 0, 0));
                }, false, "Teleports you to a random player, except farther up, then launches you back down."),
                B("Teleport To Random", []() {
                    auto& rigs = GetRigs();
                    if (rigs.empty()) return;
                    Obj* r = rigs[rand() % rigs.size()];
                    TeleportPlayer(TransformOf(r)->GetPosition());
                    rb->SetVelocity(Vector3(0, 0, 0));
                }, false, "Teleports you to a random player."),
                B("Dash", []() {
                    if (rightPrimary && !previousDash)
                        rb->AddForce(headT->GetForward() * 10.0f, ForceMode::VelocityChange);
                    previousDash = rightPrimary;
                }, true, "Flings your character forwards when pressing A."),
                B("Iron Man", []() {
                    if (leftPrimary) rb->AddForce(leftHandT->GetRight() * (-15.0f * deltaTime), ForceMode::VelocityChange);
                    if (rightPrimary) rb->AddForce(rightHandT->GetRight() * (15.0f * deltaTime), ForceMode::VelocityChange);
                }, true, "Turns you into iron man. Use A and X to fly."),
                B("Noclip", []() {
                    if (rightTrigger && !previousNoclipKey) ToggleColliders(false);
                    if (!rightTrigger && previousNoclipKey) ToggleColliders(true);
                    previousNoclipKey = rightTrigger;
                }, true, "Lets you clip through objects while holding right trigger."),
                B("Speed Boost", []() {
                    SetF<float>(gtPlayer, C_Player(), "maxJumpSpeed", 350.0f);
                    SetF<float>(gtPlayer, C_Player(), "jumpMultiplier", 1.5f);
                }, true, "Gives you a speed boost."),
                B("Slingshot Fly", []() {
                    if (rightPrimary) {
                        Vector3 boost = headT->GetForward() * (56.0f * deltaTime);
                        rb->SetVelocity(rb->GetVelocity() + boost);
                    }
                }, true, "Hold A to accelerate forwards slingshot style."),
                B("Noclip Fly", []() {
                    if (rightPrimary) {
                        FlyStep(headT->GetForward());
                        ToggleColliders(false);
                    } else {
                        ToggleColliders(true);
                    }
                }, true, "Fly while holding A and clip through walls.", nullptr,
                  []() { ToggleColliders(true); }),
                B("Joystick Fly", []() {
                    Vector2 joy = XRInput::GetVector2Feature(Vector2Feature::Primary2DAxis, Controller::Left);
                    if (std::fabs(joy.x) < 0.15f && std::fabs(joy.y) < 0.15f) return;
                    Vector3 dir = headT->GetForward() * joy.y + headT->GetRight() * joy.x;
                    FlyStep(dir);
                }, true, "Fly around using your left joystick."),
                B("Sprint", []() {
                    if (leftTrigger) {
                        Vector3 f = headT->GetForward();
                        f.y = 0.0f;
                        rb->AddForce(f * 15.0f, ForceMode::Acceleration);
                    }
                }, true, "Hold left trigger to sprint forwards."),
                B("Boost Jump", []() {
                    if (leftPrimary && !previousJumpKey)
                        rb->AddForce(Vector3(0, 8.0f, 0), ForceMode::VelocityChange);
                    previousJumpKey = leftPrimary;
                }, true, "Press left trigger to give yourself an upward boost."),
                B("Grappling Hook", []() {
                    if (rightGrab) {
                        if (!grappleHave) {
                            RaycastHit hit;
                            if (Physics::Raycast(rightHandT->GetPosition(), rightHandT->GetForward(), hit, 100.0f)) {
                                grapplePoint = hit.point;
                                grappleHave = true;
                            }
                        }
                        if (grappleHave) {
                            Vector3 delta = grapplePoint - rb->GetTransform()->GetPosition();
                            float d = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
                            if (d > 0.5f)
                                rb->SetVelocity(rb->GetVelocity() + delta / d * (45.0f * deltaTime));
                        }
                    } else {
                        grappleHave = false;
                    }
                }, true, "Hold grip to pull yourself towards whatever you are pointing at.",
                  nullptr, []() { grappleHave = false; }),
                B("Wall Climb", []() {
                    if (!rightGrab) return;
                    RaycastHit hit;
                    if (Physics::Raycast(rightHandT->GetPosition(), rightHandT->GetForward(), hit, 0.35f)) {
                        rb->AddForce(Vector3(0, 14.0f, 0), ForceMode::Acceleration);
                        rb->AddForce(hit.normal * -5.0f, ForceMode::Acceleration);
                    }
                }, true, "Hold grip facing a wall to climb it."),
                B("Hover", []() {
                    if (rightPrimary && rightGrab) {
                        rb->SetVelocity(Vector3(0, 0, 0));
                        rb->AddForce(Vector3(0, 9.81f, 0), ForceMode::Acceleration);
                    }
                }, true, "Hold grip and A to hover in place."),
                B("Warp Step", []() {
                    if (leftSecondary && !previousWarpKey) {
                        TeleportPlayer(rb->GetTransform()->GetPosition() + headT->GetForward() * 3.0f);
                    }
                    previousWarpKey = leftSecondary;
                }, true, "Press B to warp three meters forwards."),
                B("Air Brake", []() {
                    if (leftTrigger && rightTrigger) {
                        rb->SetVelocity(Vector3(0, 0, 0));
                        rb->AddForce(Vector3(0, 9.81f, 0), ForceMode::Acceleration);
                    }
                }, true, "Hold both triggers to stop in mid-air."),
        };

        // ---------------- Fun [4] ----------------
        buttons[4] = {
                Exit("Exit Fun Mods"),
                B("RGB [CS]", []() {
                    hue = std::fmod(hue + 0.5f, 360.0f);
                    Color c = Color::HSVToRGB(hue / 360.0f, 1.0f, 1.0f);
                    SetPlayerColor(c.r, c.g, c.b);
                }, true, "makes u rainbow."),
                B("Get ID Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger) {
                            Obj* target = RigFromRay(g);
                            if (target && time > idGunDelay && !PlayerIsLocal(target)) {
                                idGunDelay = time + 0.5f;
                                SendNotification("ID: " + RigName(target));
                            }
                        }
                    }
                }, true, "Logs the name of whoever your hand desires."),
                B("Punch Mod", []() {
                    auto& rigs = GetRigs();
                    if (punchLastLeft.size() < rigs.size() + 1) {
                        punchLastLeft.resize(rigs.size() + 1, Vector3(0, 0, 0));
                        punchLastRight.resize(rigs.size() + 1, Vector3(0, 0, 0));
                    }
                    Vector3 notthem = headT->GetPosition();
                    int index = 0;
                    for (auto r : rigs) {
                        index++;
                        if (PlayerIsLocal(r)) continue;
                        Transform* rt = RigHandTransform(r, "rightHand");
                        if (rt) {
                            Vector3 they = rt->GetPosition();
                            if (Vector3::Distance(they, notthem) < 0.25f) {
                                Vector3 vel = Vector3::Normalize(they - punchLastRight[index]) * (highPunchPower ? 10.f : 5.f) + rb->GetVelocity();
                                rb->SetVelocity(vel);
                            }
                            punchLastRight[index] = they;
                        }
                        Transform* lt = RigHandTransform(r, "leftHand");
                        if (lt) {
                            Vector3 they = lt->GetPosition();
                            if (Vector3::Distance(they, notthem) < 0.25f) {
                                Vector3 vel = Vector3::Normalize(they - punchLastLeft[index]) * (highPunchPower ? 10.f : 5.f) + rb->GetVelocity();
                                rb->SetVelocity(vel);
                            }
                            punchLastLeft[index] = they;
                        }
                    }
                }, true, "Lets people punch you across the map."),
                B("Random Name", []() {
                    static const char chars[] = "abcdefghijklmnopqrstuvwxyz";
                    std::string name;
                    for (int i = 0; i < 6; i++) name += chars[rand() % 26];
                    SetLocalRigName(name);
                    SendNotification("<color=grey>[</color><color=green>NAME</color><color=grey>]</color> " + name,
                                     false);
                }, false, "Sets a random safe name on your rig."),
                B("Reset Rig Name", []() { RestoreRigName(); }, false,
                  "Restores your rig's original name label."),
                B("Become Goldentrophy", []() {
                    SetLocalRigName("goldentrophy");
                    SetPlayerColor(1.0f, 0.5f, 0.0f);
                }, false, "Changes your name to goldentrophy and your color to 777."),
                B("Become KyawthuiteVR", []() {
                    SetLocalRigName("kyawthuitevr");
                    SetPlayerColor(5.0f / 9.0f, 0.0f, 1.0f);
                }, false, "Changes your name to kyawthuitevr and your color to 509."),
                B("Become Speedcore", []() {
                    SetLocalRigName("speedcore");
                    SetPlayerColor(6.0f / 9.0f, 6.0f / 9.0f, 1.0f);
                }, false, "Changes your name to speedcore and your color to 669."),
                B("Become Dex", []() {
                    SetLocalRigName("dex");
                    SetPlayerColor(0.0f, 0.0f, 0.0f);
                }, false, "Changes your name to dex and your color to 000."),
                B("Become Seraphim", []() {
                    SetLocalRigName("seraphim");
                    SetPlayerColor(1.0f, 1.0f, 1.0f);
                }, false, "Changes your name to seraphim and your color to 999."),
                B("Orbit Orbs", []() { UpdateOrbitOrbs(4, 2.5f, 0.5f); }, true,
                  "Spawns four rainbow orbs orbiting your head.", nullptr, []() { ClearOrbitOrbs(); }),
                B("Orbit Orbs Deluxe", []() { UpdateOrbitOrbs(8, 4.0f, 0.9f); }, true,
                  "Spawns eight larger rainbow orbs orbiting you.", nullptr, []() { ClearOrbitOrbs(); }),
                B("Disco Color", []() {
                    if (frameCount % 12 == 0) SetPlayerColor(RandF(), RandF(), RandF());
                }, true, "Rapidly flashes random colors.", nullptr, []() { RestoreColor(); }),
                B("Pulse Color", []() {
                    float v = 0.7f + 0.3f * std::sin(time * 3.0f);
                    Color c = Color::HSVToRGB(std::fmod(time * 0.2f, 1.0f), 0.9f, v);
                    SetPlayerColor(c.r, c.g, c.b);
                }, true, "Smoothly pulses through rainbow colors.", nullptr, []() { RestoreColor(); }),
                B("Platform Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && time > platformGunDelay) {
                            platformGunDelay = time + 0.25f;
                            Vector3 p = g.pointer->GetTransform()->GetPosition();
                            SpawnGunPrimitive(p, Vector3(0.35f, 0.05f, 0.35f),
                                             {0.35f, 0.35f, 0.4f, 1.0f});
                        }
                    }
                }, true, "Hold grip and trigger to place platforms where you aim.", nullptr,
                  []() { ClearGunSpawns(); }),
                B("Cube Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && time > gunThingDelay) {
                            gunThingDelay = time + 0.12f;
                            Vector3 p = g.pointer->GetTransform()->GetPosition();
                            SpawnGunPrimitive(p, Vector3(0.15f, 0.15f, 0.15f),
                                             {RandF(), RandF(), RandF(), 1.0f});
                        }
                    }
                }, true, "Hold grip and trigger to fire colorful cubes.", nullptr,
                  []() { ClearGunSpawns(); }),
                B("Copy Color Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && time > gunThingDelay) {
                            Obj* target = RigFromRay(g);
                            if (target && !PlayerIsLocal(target)) {
                                gunThingDelay = time + 0.4f;
                                Color c = RigColor(target);
                                SetPlayerColor(c.r, c.g, c.b);
                            }
                        }
                    }
                }, true, "Hold grip and trigger to copy another player's color."),
                B("Copy Name Gun", []() {
                    if (rightGrab) {
                        GunResult g = RenderGun();
                        if (rightTrigger && time > gunThingDelay) {
                            Obj* target = RigFromRay(g);
                            if (target && !PlayerIsLocal(target)) {
                                gunThingDelay = time + 0.4f;
                                std::string n = RigName(target);
                                if (!n.empty()) SetLocalRigName(n);
                            }
                        }
                    }
                }, true, "Hold grip and trigger to copy another player's name."),
        };

        // ---------------- Advantage [5] ----------------
        buttons[5] = {
                Exit("Exit Advantage Mods"),
                B("Hand Noclip", []() {
                    SetF<bool>(gtPlayer, C_Player(), "leftHandHeld", true);
                    SetF<bool>(gtPlayer, C_Player(), "rightHandHeld", true);
                }, true, "Disables hand collisions.", nullptr, []() {
                    SetF<bool>(gtPlayer, C_Player(), "leftHandHeld", false);
                    SetF<bool>(gtPlayer, C_Player(), "rightHandHeld", false);
                }),
                B("72 FPS", []() { FpsCap(72.0f); }, true, "Caps your FPS at 72 frames per second."),
                B("60 FPS", []() { FpsCap(60.0f); }, true, "Caps your FPS at 60 frames per second."),
                B("45 FPS", []() { FpsCap(45.0f); }, true, "Caps your FPS at 45 frames per second."),
                B("32 FPS", []() { FpsCap(32.0f); }, true, "Caps your FPS at 32 frames per second."),
                B("20 FPS", []() { FpsCap(20.0f); }, true, "Caps your FPS at 20 frames per second."),
                B("13 FPS", []() { FpsCap(13.0f); }, true, "Caps your FPS at 13 frames per second."),
                B("8 FPS", []() { FpsCap(8.0f); }, true, "Caps your FPS at 8 frames per second."),
                B("No AFK Kick", []() {
                    Obj* pc = GetStaticF<Obj*>(C_NetCtl(), "instance");
                    if (pc) SetF<bool>(pc, C_NetCtl(), "noAfkKick", true);
                }, true, "Disables the game's AFK kick counter.", nullptr,
                  []() {
                      Obj* pc = GetStaticF<Obj*>(C_NetCtl(), "instance");
                      if (pc) SetF<bool>(pc, C_NetCtl(), "noAfkKick", baseNoAfkKick);
                  }),
        };

        // ---------------- Rig [6] ----------------
        auto headAxis = [](const char* name, const char* tip, int axis, float amount, bool add) {
            return B(name, [axis, amount, add]() { SetRigHeadOffset(axis, amount, add); }, true, tip, nullptr,
                     [axis]() { SetRigHeadOffset(axis, 0.0f, false); });
        };

        buttons[6] = {
                Exit("Exit Rig Mods"),
                B("fullbodytracking", []() { Fbt(); }, true, "turns on fbt"),
                B("Ghost", []() {
                    if (rightPrimary && !previousGhostKey)
                        SetBehaviourEnabled(localRig, !GetBehaviourEnabled(localRig));
                    previousGhostKey = rightPrimary;
                }, true, "Freezes your rig when pressing A."),
                B("Invisible", []() {
                    if (rightSecondary && !previousInvisKey)
                        SetBehaviourEnabled(localRig, !GetBehaviourEnabled(localRig));
                    if (!GetBehaviourEnabled(localRig))
                        TransformOf(localRig)->SetPosition(Vector3(0, -99999, 0));
                    previousInvisKey = rightSecondary;
                }, true, "Turns you invisible when pressing B."),
                B("Rig Gun", []() {
                      if (rightGrab) {
                          GunResult g = RenderGun();
                          if (rightTrigger) {
                              SetBehaviourEnabled(localRig, false);
                              TransformOf(localRig)->SetPosition(Vector3(0, 1, 0) + g.pointer->GetTransform()->GetPosition());
                          } else SetBehaviourEnabled(localRig, true);
                      }
                  }, true, "Moves your rig to wherever your hand desires.", nullptr,
                  []() { SetBehaviourEnabled(localRig, true); }),
                B("Grab Rig", []() {
                    if (rightGrab) {
                        SetBehaviourEnabled(localRig, false);
                        TransformOf(localRig)->SetPosition(rightHandT->GetPosition());
                        TransformOf(localRig)->SetRotation(rightHandT->GetRotation());
                    } else if (leftGrab) {
                        SetBehaviourEnabled(localRig, false);
                        TransformOf(localRig)->SetPosition(leftHandT->GetPosition());
                        TransformOf(localRig)->SetRotation(leftHandT->GetRotation());
                    } else SetBehaviourEnabled(localRig, true);
                }, true, "Lets you grab your rig", nullptr, []() { SetBehaviourEnabled(localRig, true); }),
                B("Spaz Rig", []() {
                    SetRigHeadOffset(0, RandF() * 360.0f, false);
                    SetRigHeadOffset(1, RandF() * 360.0f, false);
                    SetRigHeadOffset(2, RandF() * 360.0f, false);
                }, true, "Spazzes your rig out.", nullptr, []() {
                    SetRigHeadOffset(0, 0.0f, false);
                    SetRigHeadOffset(1, 0.0f, false);
                    SetRigHeadOffset(2, 0.0f, false);
                }),
                headAxis("Spin Head X", "Rotate head around the X axis.", 0, 15.0f, true),
                headAxis("Spin Head Y", "Rotate head around the Y axis.", 1, 15.0f, true),
                headAxis("Spin Head Z", "Rotate head around the Z axis.", 2, 15.0f, true),
                headAxis("Upside Down Head", "Flip your head upside down.", 2, 180.0f, false),
                headAxis("Broken Neck", "Tilt your head sideways.", 2, 90.0f, false),
                headAxis("Backwards Head", "Turn your head backwards.", 1, 180.0f, false),
                headAxis("Sideways Head", "Rotate your head sideways.", 1, 90.0f, false),
                B("Backflip", []() { TickBackflip(); }, true,
                  "Launches you backward in an arc and flips. Toggle on to flip.",
                  []() { StartBackflip(); }, []() { StopBackflip(); }),
                B("Head Bang", []() { HeadBangTick(); }, true, "Bobs your head to a beat.", nullptr,
                  []() { SetRigHeadOffset(0, 0.0f, false); }),
                B("Head Wobble", []() {
                    SetRigHeadOffset(0, std::sin(time * 8.0f) * 22.0f, false);
                }, true, "Wobbles your head forwards and backwards.", nullptr,
                  []() { SetRigHeadOffset(0, 0.0f, false); }),
                B("Head Roll", []() {
                    SetRigHeadOffset(2, std::sin(time * 7.0f) * 28.0f, false);
                }, true, "Rolls your head side to side.", nullptr,
                  []() { SetRigHeadOffset(2, 0.0f, false); }),
                B("Spinning Head", []() {
                    headSpinAngle = std::fmod(headSpinAngle + 90.0f * deltaTime, 360.0f);
                    SetRigHeadOffset(1, headSpinAngle, false);
                }, true, "Continuously spins your head around.", nullptr, []() {
                    headSpinAngle = 0.0f;
                    SetRigHeadOffset(1, 0.0f, false);
                }),
                B("Long Neck", []() { SetRigHeadPosOffset(1, 0.35f); }, true,
                  "Raises your head above your body slightly.", nullptr,
                  []() { SetRigHeadPosOffset(1, 0.0f); }),
                B("Stretched Neck", []() { SetRigHeadPosOffset(2, 0.35f); }, true,
                  "Pushes your head forwards slightly.", nullptr,
                  []() { SetRigHeadPosOffset(2, 0.0f); }),
                B("Freeze Rig", []() {
                    if (localRig && TransformOf(localRig))
                        TransformOf(localRig)->SetPosition(frozenRigPos);
                }, true, "Freezes your rig in place while enabled.",
                  []() {
                      if (localRig && TransformOf(localRig)) {
                          frozenRigPos = TransformOf(localRig)->GetPosition();
                          SetBehaviourEnabled(localRig, false);
                      }
                  }, []() { if (localRig) SetBehaviourEnabled(localRig, true); }),
                B("Show Own Name", []() { SetRigBool("showOwnName", true); }, true,
                  "Shows your own name tag above your head.", nullptr,
                  []() { SetRigBool("showOwnName", baseShowOwnName); }),
                B("Rig Cosmetics Hidden", []() { SetRigBool("cosmeticsHidden", true); }, true,
                  "Hides your equipped cosmetics.", nullptr,
                  []() { SetRigBool("cosmeticsHidden", baseCosmeticsHidden); }),
                B("Mute Rig", []() { SetRigBool("muted", true); }, true,
                  "Mutes your rig's local audio sources.", nullptr,
                  []() { SetRigBool("muted", baseMuted); }),
                B("Death Effect Hidden", []() { SetRigBool("deathHidden", true); }, true,
                  "Hides your death effect.", nullptr,
                  []() { SetRigBool("deathHidden", baseDeathHidden); }),
                B("Hidden Rig Skin", []() {
                      Obj* s = GetF<Obj*>(localRig, C_Rig(), "mainSkin");
                      if (s) ((Renderer*) s)->SetEnabled(false);
                  }, true, "Hides your rig's main skin renderer.", nullptr,
                  []() {
                      Obj* s = GetF<Obj*>(localRig, C_Rig(), "mainSkin");
                      if (s) ((Renderer*) s)->SetEnabled(baseSkinEnabled);
                  }),
        };

        // ---------------- Misc [7] ----------------
        buttons[7] = {
                Exit("Exit Misc Mods"),
                B("Connect to US", []() { ConnectToRegion("us"); }, false, "Connects you to the US region."),
                B("Connect to US West", []() { ConnectToRegion("usw"); }, false, "Connects you to the USW rwgion."),
                B("Connect to EU", []() { ConnectToRegion("eu"); }, false, "Connects you to the EU region."),
                joinBtn("1"),
                joinBtn("2"),
                joinBtn("3"),
                joinBtn("123"),
                joinBtn("666"),
                joinBtn("999"),
                joinBtn("1v1"),
                joinBtn("pbbv"),
                joinBtn("echo"),
                joinBtn("run"),
                joinBtn("hide"),
                joinBtn("help"),
                B("Join Random Room", []() { PhotonNetwork::JoinRandomRoom(); }, false,
                  "Joins a random room."),
                B("Reconnect", []() { PhotonNetwork::Reconnect(); }, false,
                  "Reconnects to the Photon server."),
                B("Leave Room", []() { PhotonNetwork::LeaveRoom(true); }, false,
                  "Leaves the current room."),
                B("Copy Room Code", []() {
                    std::string n = CurrentRoomName();
                    SendNotification(n.empty() ? "You are not in a room." : ("Room code: " + n), true);
                }, false, "Shows the current room code."),
        };

        // ---------------- Visual [8] ----------------
        auto hideLines = []() { HideLinePool(); };
        auto killEsp = []() { DestroyEspPool(); };

        buttons[8] = {
                Exit("Exit Visual Mods"),
                B("Tracers", []() { Tracers(0); }, true,
                  "Puts tracers on your right hand. Shows everyone.", nullptr, hideLines),
                B("Casual Tracers", []() { Tracers(1); }, true, "Puts tracers on your right hand. Shows everyone.",
                  nullptr, hideLines),
                B("Nearest Tracer", []() { Tracers(2); }, true,
                  "Puts tracers on your right hand. Shows only the nearest player to reduce lag.", nullptr, hideLines),
                B("Rainbow Tracers", []() { Tracers(3); }, true,
                  "Puts rainbow tracers on your right hand.", nullptr, hideLines),
                B("Casual Cube ESP", []() { Esp(PrimitiveType::Cube, Vector3(0.2f, 0.2f, 0.2f)); }, true,
                  "Puts cubes on everyone.", nullptr, killEsp),
                B("Casual Cuboid ESP", []() { Esp(PrimitiveType::Cube, Vector3(0.2f, 0.4f, 0.2f)); }, true,
                  "Puts cuboids on everyone.", nullptr, killEsp),
                B("Casual Sphere ESP", []() { Esp(PrimitiveType::Sphere, Vector3(0.2f, 0.2f, 0.2f)); }, true,
                  "Puts spheres on everyone.", nullptr, killEsp),
                B("Casual Capsule ESP", []() { Esp(PrimitiveType::Capsule, Vector3(0.2f, 0.2f, 0.2f)); }, true,
                  "Puts capsules on everyone.", nullptr, killEsp),
                B("Large Cube ESP", []() { Esp(PrimitiveType::Cube, Vector3(0.4f, 0.4f, 0.4f)); }, true,
                  "Puts large cubes on everyone.", nullptr, killEsp),
                B("Rainbow Cube ESP", []() { Esp(PrimitiveType::Cube, Vector3(0.2f, 0.2f, 0.2f), true); }, true,
                  "Puts rainbow cubes on everyone.", nullptr, killEsp),
                B("Rainbow Sphere ESP", []() { Esp(PrimitiveType::Sphere, Vector3(0.22f, 0.22f, 0.22f), true); }, true,
                  "Puts rainbow spheres on everyone.", nullptr, killEsp),
                B("Cylinder ESP", []() { Esp(PrimitiveType::Cylinder, Vector3(0.2f, 0.4f, 0.2f)); }, true,
                  "Puts cylinders on everyone.", nullptr, killEsp),
                B("Long Capsule ESP", []() { Esp(PrimitiveType::Capsule, Vector3(0.2f, 0.5f, 0.2f)); }, true,
                  "Puts tall capsules on everyone.", nullptr, killEsp),
                B("Flat Cube ESP", []() { Esp(PrimitiveType::Cube, Vector3(0.35f, 0.05f, 0.35f)); }, true,
                  "Puts flat markers on everyone.", nullptr, killEsp),
                B("Tiny Sphere ESP", []() { Esp(PrimitiveType::Sphere, Vector3(0.1f, 0.1f, 0.1f)); }, true,
                  "Puts tiny spheres on everyone.", nullptr, killEsp),
        };

        // ---------------- Overpowered [9] / Safety [10] ----------------
        buttons[9] = { Exit("Exit Overpowered Mods") };
        buttons[10] = { Exit("Exit Safety Mods") };

        // ---------------- Favorites [11] / Enabled [12] (generated lists) ----------------
        buttons[11] = { Exit("Exit Favorite Mods") };
        buttons[12] = { Exit("Exit Enabled Mods") };

        // ---------------- Speed [13] ----------------
        buttons[13] = {
                Exit("Exit Speed Mods"),
                speedRel("Speed Tiny Boost", 1.10f, 1.05f, "Tiny speed boost."),
                speedRel("Speed Small Boost", 1.20f, 1.10f, "Small speed boost."),
                speedRel("Speed Big Boost", 1.45f, 1.25f, "Big speed boost."),
                speedRel("Speed Huge Boost", 1.75f, 1.45f, "Huge speed boost."),
                speedRel("Mach Speed V1", 2.20f, 1.80f, "About two times normal speed."),
                speedRel("Mach Speed V2", 2.90f, 2.30f, "About three times normal speed."),
                speedRel("Mach Speed V3", 3.60f, 2.80f, "About three and a half times normal speed."),
                speedRel("Mach Speed V4", 7.20f, 5.00f, "About seven times normal speed."),
                speedRel("Ultra Speed", 11.0f, 7.0f, "Extremely fast speed boost."),
                speedRel("Insane Speed", 22.0f, 10.0f, "Insanely fast speed boost."),
                speedRel("Lightspeed", 44.0f, 15.0f, "Absurdly fast speed boost."),
                B("Jump Height 2x", []() { ApplySpeed(baseMaxJump, baseJumpMult * 2.0f); }, true,
                  "Doubles your jump power.", nullptr, []() { RestoreSpeed(); }),
                B("Jump Height 3x", []() { ApplySpeed(baseMaxJump, baseJumpMult * 3.0f); }, true,
                  "Triples your jump power.", nullptr, []() { RestoreSpeed(); }),
                B("Speed Multiplier 2x", []() { ApplySpeed(baseMaxJump * 2.0f, baseJumpMult); }, true,
                  "Doubles your movement speed values.", nullptr, []() { RestoreSpeed(); }),
                B("Speed Multiplier 5x", []() { ApplySpeed(baseMaxJump * 5.0f, baseJumpMult); }, true,
                  "Multiplies your movement speed values by five.", nullptr, []() { RestoreSpeed(); }),
                B("Reset Speed", []() { RestoreSpeed(); }, false,
                  "Restores your original speed values."),
        };

        // ---------------- Arm Mods [14] ----------------
        buttons[14] = {
                Exit("Exit Arm Mods"),
                armBtn("Long Arms Tiny Boost", 1.08f, "Tiny long arms boost (1.08x)."),
                armBtn("Long Arms Small Boost", 1.12f, "Small long arms boost (1.12x)."),
                armBtn("Long Arms Regular", 1.15f, "Regular long arms (1.15x)."),
                armBtn("Long Arms Big Boost", 1.20f, "Big long arms boost (1.2x)."),
                armBtn("Long Arms Huge Boost", 1.25f, "Huge long arms boost (1.25x)."),
                armBtn("Massive Long Arms", 1.50f, "Massive long arms (1.5x)."),
                armBtn("Goliath Arms V1", 1.75f, "Goliath arms V1 (1.75x)."),
                armBtn("Goliath Arms V2", 2.00f, "Goliath arms V2 (2x)."),
                armBtn("Short Arms V1", 0.90f, "Short arms V1 (0.9x)."),
                armBtn("Short Arms V2", 0.80f, "Short arms V2 (0.8x)."),
                armBtn("Tiny Arms", 0.60f, "Tiny arms (0.6x)."),
                armBtn("Stretchy Arms x3", 3.0f, "Arm reach is three times normal."),
                armBtn("Stretchy Arms x5", 5.0f, "Arm reach is five times normal."),
                armBtn("Stretchy Arms x10", 10.0f, "Arm reach is ten times normal."),
                B("Reset Arm Reach", []() { RestoreArm(); }, false, "Restores your original arm reach."),
                B("Sticky Hands", []() { SetPF("unStickDistance", baseUnStick * 10.0f); }, true,
                  "Makes your hands stick to surfaces much more easily.", nullptr,
                  []() { SetPF("unStickDistance", baseUnStick); }),
                B("Slippery Hands", []() { SetPF("unStickDistance", 0.0f); }, true,
                  "Makes your hands release surfaces more easily.", nullptr,
                  []() { SetPF("unStickDistance", baseUnStick); }),
                B("Deep Hand Press", []() {
                    SetPF("pressDepth", basePressDepth > 0.0f ? basePressDepth * 3.0f : 0.2f);
                }, true, "Increases how far your hands press into surfaces.", nullptr,
                  []() { SetPF("pressDepth", basePressDepth); }),
                B("Shallow Hand Press", []() { SetPF("pressDepth", 0.0f); }, true,
                  "Reduces hand press depth.", nullptr,
                  []() { SetPF("pressDepth", basePressDepth); }),
        };

        // ---------------- Physics Mods [15] ----------------
        buttons[15] = {
                Exit("Exit Physics Mods"),
                B("Velocity Limit x5", []() { SetPF("velocityLimit", baseVelLimit * 5.0f); }, true,
                  "Raises your velocity limit five times.", nullptr,
                  []() { SetPF("velocityLimit", baseVelLimit); }),
                B("Velocity Limit x20", []() { SetPF("velocityLimit", baseVelLimit * 20.0f); }, true,
                  "Raises your velocity limit twenty times.", nullptr,
                  []() { SetPF("velocityLimit", baseVelLimit); }),
                B("Slide Threshold Low", []() {
                    SetPF("slideJumpThreshold", baseSlideThreshold > 0.0f ? baseSlideThreshold * 0.5f : 0.2f);
                }, true, "Lets you start sliding with less speed.", nullptr,
                  []() { SetPF("slideJumpThreshold", baseSlideThreshold); }),
                B("Slide Threshold High", []() {
                    SetPF("slideJumpThreshold", baseSlideThreshold > 0.0f ? baseSlideThreshold * 2.0f : 8.0f);
                }, true, "Requires more speed before sliding.", nullptr,
                  []() { SetPF("slideJumpThreshold", baseSlideThreshold); }),
                B("No Slide Friction", []() {
                    SetPF("defaultSlideFactor", 0.0f);
                    SetPF("fullSlip", 0.0f);
                }, true, "Removes slide friction.", nullptr, []() {
                    SetPF("defaultSlideFactor", baseSlideFactor);
                    SetPF("fullSlip", baseFullSlip);
                }),
                B("Ice Slide", []() {
                    SetPF("defaultSlideFactor", 1.0f);
                    SetPF("fullSlip", 1.0f);
                }, true, "Makes your movement much more slippery.", nullptr, []() {
                    SetPF("defaultSlideFactor", baseSlideFactor);
                    SetPF("fullSlip", baseFullSlip);
                }),
                B("High Precision", []() {
                    SetPF("defaultPrecision", basePrecision > 0.0f ? basePrecision * 3.0f : 1.0f);
                }, true, "Increases your movement precision.", nullptr,
                  []() { SetPF("defaultPrecision", basePrecision); }),
                B("Slide Steering", []() { SetPF("slideSteer", 1.0f); }, true,
                  "Lets you steer perfectly while sliding.", nullptr,
                  []() { SetPF("slideSteer", baseSlideSteer); }),
                B("Zero Slide Steering", []() { SetPF("slideSteer", 0.0f); }, true,
                  "Disables steering while sliding.", nullptr,
                  []() { SetPF("slideSteer", baseSlideSteer); }),
                B("No Hand Smoothing", []() { SetPF("handVelocitySmoothingTime", 0.0f); }, true,
                  "Removes smoothing from hand velocity tracking.", nullptr,
                  []() { SetPF("handVelocitySmoothingTime", baseHandSmooth); }),
                B("Smooth Hands", []() {
                    SetPF("handVelocitySmoothingTime", baseHandSmooth > 0.0f ? baseHandSmooth * 5.0f : 1.0f);
                }, true, "Adds extra smoothing to hand velocity tracking.", nullptr,
                  []() { SetPF("handVelocitySmoothingTime", baseHandSmooth); }),
                B("Swim Speed x2", []() { SetPF("swimMultiplier", baseSwimMult * 2.0f); }, true,
                  "Doubles your swimming speed.", nullptr,
                  []() { SetPF("swimMultiplier", baseSwimMult); }),
                B("Swim Speed x5", []() { SetPF("swimMultiplier", baseSwimMult * 5.0f); }, true,
                  "Multiplies your swimming speed by five.", nullptr,
                  []() { SetPF("swimMultiplier", baseSwimMult); }),
                B("No Water Drag", []() {
                    SetPF("waterDrag", 0.0f);
                    SetPF("waterAngularDrag", 0.0f);
                }, true, "Removes water drag.", nullptr, []() {
                    SetPF("waterDrag", baseWaterDrag);
                    SetPF("waterAngularDrag", baseWaterAngularDrag);
                }),
                B("Float On Water", []() {
                    SetPF("buoyancy", baseBuoyancy > 0.0f ? baseBuoyancy * 3.0f : 10.0f);
                }, true, "Makes you float on water much more strongly.", nullptr,
                  []() { SetPF("buoyancy", baseBuoyancy); }),
                B("Fast Surface Stroke", []() {
                    SetPF("surfaceJumpStrokeSpeed",
                          baseStrokeSpeed > 0.0f ? baseStrokeSpeed * 2.0f : 10.0f);
                }, true, "Increases your surface swim stroke speed.", nullptr,
                  []() { SetPF("surfaceJumpStrokeSpeed", baseStrokeSpeed); }),
                B("High Surface Boost", []() {
                    SetPF("surfaceJumpBoost", baseStrokeBoost > 0.0f ? baseStrokeBoost * 2.0f : 2.0f);
                }, true, "Increases the boost from surface strokes.", nullptr,
                  []() { SetPF("surfaceJumpBoost", baseStrokeBoost); }),
                B("No Surface Cooldown", []() { SetPF("surfaceJumpCooldown", 0.0f); }, true,
                  "Removes the surface stroke cooldown.", nullptr,
                  []() { SetPF("surfaceJumpCooldown", baseStrokeCooldown); }),
                B("No Teleport Guard", []() { SetPF("teleportGuard", 0.0f); }, true,
                  "Disables the teleport guard movement limit.", nullptr,
                  []() { SetPF("teleportGuard", baseTeleportGuard); }),
                B("Silent Slides", []() { SetPF("slideMaxVolume", 0.0f); }, true,
                  "Silences your slide audio.", nullptr,
                  []() { SetPF("slideMaxVolume", baseSlideMaxVol); }),
                B("Loud Slides", []() {
                    SetPF("slideMaxVolume", baseSlideMaxVol > 0.0f ? baseSlideMaxVol * 10.0f : 10.0f);
                }, true, "Makes your slide audio extremely loud.", nullptr,
                  []() { SetPF("slideMaxVolume", baseSlideMaxVol); }),
        };

        // ---------------- Player Mods [16] ----------------
        buttons[16] = {
                Exit("Exit Player Mods"),
                sizeBtn("Player Size 0.5x", 0.5f, "Makes your player half size."),
                sizeBtn("Player Size 0.75x", 0.75f, "Makes your player 0.75x size."),
                sizeBtn("Player Size 1.25x", 1.25f, "Makes your player 1.25x size."),
                sizeBtn("Player Size 1.5x", 1.5f, "Makes your player 1.5x size."),
                sizeBtn("Player Size 2x", 2.0f, "Makes your player twice as big."),
                sizeBtn("Player Size 3x", 3.0f, "Makes your player three times as big."),
                B("Reset Player Size", []() { ResetPlayerSize(); }, false,
                  "Restores your original player size."),
                rigScaleBtn("Squashed Rig", 1.0f, 0.6f, 1.0f, "Squashes your rig vertically."),
                rigScaleBtn("Stretched Rig", 1.0f, 1.5f, 1.0f, "Stretches your rig vertically."),
                rigScaleBtn("Wide Rig", 1.5f, 1.0f, 1.5f, "Makes your rig wider."),
                rigScaleBtn("Paper Thin Rig", 1.0f, 1.0f, 0.2f, "Flattens your rig."),
                B("Reset Rig Scale", []() { ResetRigScale(); }, false,
                  "Restores your original rig scale."),
                B("Loud Hand Taps", []() { SetPMF("tapVolume", 99999.0f); }, true,
                  "Makes your hand taps extremely loud.", nullptr,
                  []() { SetPMF("tapVolume", baseTapVol > 0.0f ? baseTapVol : 0.1f); }),
                B("Silent Hand Taps", []() { SetPMF("tapVolume", 0.0f); }, true,
                  "Silences your hand taps.", nullptr,
                  []() { SetPMF("tapVolume", baseTapVol > 0.0f ? baseTapVol : 0.1f); }),
                B("Soft Hand Taps", []() {
                    SetPMF("tapVibrationStrength", 0.0f);
                    SetPMF("taggedVibrationStrength", 0.0f);
                }, true, "Removes all hand tap and tag vibration.", nullptr, []() {
                    SetPMF("tapVibrationStrength", baseTapVibStr);
                    SetPMF("taggedVibrationStrength", baseTaggedVibStr);
                }),
                B("Strong Hand Taps", []() {
                    SetPMF("tapVibrationStrength", baseTapVibStr > 0.0f ? baseTapVibStr * 5.0f : 5.0f);
                    SetPMF("taggedVibrationStrength", baseTaggedVibStr > 0.0f ? baseTaggedVibStr * 5.0f : 5.0f);
                }, true, "Multiplies hand tap and tag vibration strength.", nullptr, []() {
                    SetPMF("tapVibrationStrength", baseTapVibStr);
                    SetPMF("taggedVibrationStrength", baseTaggedVibStr);
                }),
                B("Fast Hand Taps", []() { SetPMF("tapDelay", 0.0f); }, true,
                  "Removes the delay between hand taps.", nullptr,
                  []() { SetPMF("tapDelay", baseTapDelay); }),
                B("Slow Hand Taps", []() {
                    SetPMF("tapDelay", baseTapDelay > 0.0f ? baseTapDelay * 5.0f : 1.0f);
                }, true, "Increases the delay between hand taps.", nullptr,
                  []() { SetPMF("tapDelay", baseTapDelay); }),
                B("Sensitive Hand Taps", []() { SetPMF("handTapMinVolume", 0.0f); }, true,
                  "Triggers hand taps at any speed.", nullptr,
                  []() { SetPMF("handTapMinVolume", baseTapMinVol); }),
                B("Long Tap Pulse", []() {
                    SetPMF("pulseLength", basePulseLength > 0.0f ? basePulseLength * 3.0f : 0.3f);
                }, true, "Makes tap haptic pulses longer.", nullptr,
                  []() { SetPMF("pulseLength", basePulseLength); }),
                B("No Tag Vibration", []() {
                    SetPMF("taggedVibrationTime", 0.0f);
                    SetPMF("taggedVibrationStrength", 0.0f);
                }, true, "Removes vibration when tagged.", nullptr, []() {
                    SetPMF("taggedVibrationTime", baseTaggedVibTime);
                    SetPMF("taggedVibrationStrength", baseTaggedVibStr);
                }),
                B("Disable Tutorial", []() {
                    if (playerMgr) SetF<bool>(playerMgr, C_PM(), "disableTutorial", true);
                }, true, "Disables tutorial prompts.", nullptr,
                  []() {
                      if (playerMgr) SetF<bool>(playerMgr, C_PM(), "disableTutorial", baseDisableTutorial);
                  }),
        };

        // ---------------- Color Mods [17] ----------------
        buttons[17] = {
                Exit("Exit Color Mods"),
                colorBtn("White", 1.0f, 1.0f, 1.0f, "Sets your color to white."),
                colorBtn("Black", 0.0f, 0.0f, 0.0f, "Sets your color to black."),
                colorBtn("Red", 1.0f, 0.1f, 0.1f, "Sets your color to red."),
                colorBtn("Orange", 1.0f, 0.5f, 0.0f, "Sets your color to orange."),
                colorBtn("Yellow", 1.0f, 0.9f, 0.1f, "Sets your color to yellow."),
                colorBtn("Lime", 0.6f, 1.0f, 0.1f, "Sets your color to lime."),
                colorBtn("Green", 0.1f, 0.8f, 0.2f, "Sets your color to green."),
                colorBtn("Cyan", 0.1f, 0.9f, 0.9f, "Sets your color to cyan."),
                colorBtn("Blue", 0.15f, 0.3f, 1.0f, "Sets your color to blue."),
                colorBtn("Purple", 0.55f, 0.15f, 0.95f, "Sets your color to purple."),
                colorBtn("Pink", 1.0f, 0.4f, 0.75f, "Sets your color to pink."),
                colorBtn("Gold", 1.0f, 0.75f, 0.2f, "Sets your color to gold."),
                colorBtn("Gray", 0.5f, 0.5f, 0.5f, "Sets your color to gray."),
                colorBtn("Brown", 0.45f, 0.28f, 0.15f, "Sets your color to brown."),
                B("Rainbow Pulse", []() {
                    float v = 0.6f + 0.4f * std::sin(time * 3.0f);
                    Color c = Color::HSVToRGB(std::fmod(time * 0.25f, 1.0f), 1.0f, v);
                    SetPlayerColor(c.r, c.g, c.b);
                }, true, "Pulses smoothly through rainbow colors.", nullptr, []() { RestoreColor(); }),
                B("Rainbow Cycle", []() {
                    Color c = Color::HSVToRGB(std::fmod(time * 0.8f, 1.0f), 1.0f, 1.0f);
                    SetPlayerColor(c.r, c.g, c.b);
                }, true, "Cycles quickly through rainbow colors.", nullptr, []() { RestoreColor(); }),
                B("Random Color Code", []() {
                    int r = rand() % 10, g = rand() % 10, b = rand() % 10;
                    SetPlayerColor((float) r / 9.0f, (float) g / 9.0f, (float) b / 9.0f);
                    SendNotification("<color=grey>[</color><color=green>COLOR</color><color=grey>]</color> Code " +
                                     std::to_string(r) + std::to_string(g) + std::to_string(b), false);
                }, false, "Sets a random 0-9 color code on your monkey."),
                B("Reset Color", []() { RestoreColor(); }, false,
                  "Restores your original color."),
        };

        // ---------------- World Mods [18] ----------------
        buttons[18] = {
                Exit("Exit World Mods"),
                B("Disable Wind", nullptr, true, "Disables wind force volumes in the world.",
                  []() {
                      GameObject* w = GameObject::Find(
                              "Environment Objects/LocalObjects_Prefab/Forest/Environment/Forest_ForceVolumes");
                      if (w) w->SetActive(false);
                  }, []() {
                      GameObject* w = GameObject::Find(
                              "Environment Objects/LocalObjects_Prefab/Forest/Environment/Forest_ForceVolumes");
                      if (w) w->SetActive(true);
                  }),
                B("Lights Off", nullptr, true, "Turns off all lights in the world.",
                  []() { SetAllLights(false); },
                  []() { SetAllLights(true); }),
                B("Low World Gravity", []() { ApplyWorldGravity(0.5f); }, true,
                  "Halves global gravity.", nullptr,
                  []() { ApplyWorldGravity(1.0f); }),
                B("High World Gravity", []() { ApplyWorldGravity(2.0f); }, true,
                  "Doubles global gravity.", nullptr,
                  []() { ApplyWorldGravity(1.0f); }),
                B("Zero World Gravity", []() { ApplyWorldGravity(0.0f); }, true,
                  "Removes global gravity.", nullptr,
                  []() { ApplyWorldGravity(1.0f); }),
                B("Reset World Gravity", []() { Physics::SetGravity(baseWorldGravity); }, false,
                  "Restores the original global gravity."),
                B("Clear Spawned Objects", []() {
                    ClearGunSpawns();
                    ClearOrbitOrbs();
                }, false, "Deletes platforms, cubes and orbs spawned by the menu."),
        };
    }

    static void EnsureInit() {
        if (initialised) return;
        BuildButtons();
        punchLastLeft.assign(16, Vector3(0, 0, 0));
        punchLastRight.assign(16, Vector3(0, 0, 0));
        initialised = true;
    }

    static int ModCount() {
        int n = 0;
        for (size_t c = 0; c < buttons.size(); c++) n += (c == 12) ? 1 : (int) buttons[c].size();
        return n;
    }

    static bool RefreshRefs() {
        playerMgr = GetStaticF<Obj*>(C_PM(), "bubb");
        gtPlayer = GetStaticF<Obj*>(C_Player(), "bwvt");
        if (!gtPlayer && playerMgr) gtPlayer = GetF<Obj*>(playerMgr, C_PM(), "bubc");
        if (!playerMgr || !gtPlayer) return false;

        localRig = GetF<Obj*>(playerMgr, C_PM(), "localRig");
        if (!localRig) localRig = GetF<Obj*>(playerMgr, C_PM(), "myRig");
        leftHandT = (Transform*) GetF<Obj*>(playerMgr, C_PM(), "leftHandTransform");
        rightHandT = (Transform*) GetF<Obj*>(playerMgr, C_PM(), "rightHandTransform");
        if (!leftHandT) leftHandT = (Transform*) GetF<Obj*>(gtPlayer, C_Player(), "leftHandTransform");
        if (!rightHandT) rightHandT = (Transform*) GetF<Obj*>(gtPlayer, C_Player(), "rightHandTransform");
        headT = TransformOf(GetF<Obj*>(playerMgr, C_PM(), "headCollider"));
        bodyT = TransformOf(GetF<Obj*>(playerMgr, C_PM(), "bodyCollider"));
        rb = (Rigidbody*) GetF<Obj*>(playerMgr, C_PM(), "playerBody");
        if (!rb) rb = (Rigidbody*) GetF<Obj*>(gtPlayer, C_Player(), "bwvu");

        Obj* camGo = GetF<Obj*>(playerMgr, C_PM(), "mainCamera");
        camT = camGo ? ((GameObject*) camGo)->GetTransform() : nullptr;
        if (!camT) {
            GameObject* cam = GameObject::Find("Main Camera");
            camT = cam ? cam->GetTransform() : nullptr;
        }

        return localRig && leftHandT && rightHandT && headT && bodyT && rb && camT;
    }

public:
    static void OnUpdate() {
        EnsureInit();
        static long dbgCalls = 0;
        dbgCalls++;
        if (!RefreshRefs()) {
            if (dbgCalls == 1 || dbgCalls % 3600 == 0)
                __android_log_print(ANDROID_LOG_INFO, "IIMenuPort",
                                    "IIMenu refs pending calls=%ld pm=%p player=%p", dbgCalls, (void*) playerMgr,
                                    (void*) gtPlayer);
            return;
        }
        CaptureBase();
        if (dbgCalls <= 2 || dbgCalls % 3600 == 0)
            __android_log_print(ANDROID_LOG_INFO, "IIMenuPort",
                                "IIMenu refs ok calls=%ld rig=%p rb=%p lh=%p rh=%p head=%p body=%p cam=%p menu=%p", dbgCalls,
                                (void*) localRig, (void*) rb, (void*) leftHandT, (void*) rightHandT, (void*) headT,
                                (void*) bodyT, (void*) camT, (void*) menu);

        leftPrimary = XRInput::GetBoolFeature(BoolFeature::PrimaryButton, Controller::Left);
        leftSecondary = XRInput::GetBoolFeature(BoolFeature::SecondaryButton, Controller::Left);
        rightPrimary = XRInput::GetBoolFeature(BoolFeature::PrimaryButton, Controller::Right);
        rightSecondary = XRInput::GetBoolFeature(BoolFeature::SecondaryButton, Controller::Right);
        leftGrab = XRInput::GetBoolFeature(BoolFeature::GripButton, Controller::Left);
        rightGrab = XRInput::GetBoolFeature(BoolFeature::GripButton, Controller::Right);
        leftTrigger = XRInput::GetFloatFeature(FloatFeature::Trigger, Controller::Left) > 0.5f;
        rightTrigger = XRInput::GetFloatFeature(FloatFeature::Trigger, Controller::Right) > 0.5f;

        deltaTime = Time::GetDeltaTime();
        time = Time::GetTime();
        frameCount++;

        SetupBoards(ModCount());

        HandleButtonTouches();

        if ((rightSecondary)) {
            if (!currentNotification.empty() && time > notifactionResetTime) ReloadMenu();

            if (!menu) RenderMenu();
            else RecenterMenu();
        } else if (menu) {
            GameObject::Destroy(menu);
            menu = nullptr;
            btnObjs.clear();
        }

        if (!menu) {
            if (reference) { GameObject::Destroy(reference); reference = nullptr; }
        } else if (!reference) {
            RenderReference();
        }

        GunHousekeeping();

        for (size_t c = 0; c < buttons.size(); c++) {
            if (c == 11 || c == 12) continue;
            for (auto& b : buttons[c]) {
                if (b.enabled && b.method) {
                    try { b.method(); } catch (...) {}
                }
            }
        }
    }
};