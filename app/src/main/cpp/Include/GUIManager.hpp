#pragma once

// Made by cycy recoded by nova to work like colossals guicreator

#include <BNMResolve.hpp>

using namespace BNM;
using namespace BNM::Structures;
using namespace BNM::Structures::Unity;
using namespace BNM::IL2CPP;

#define O(str) BNM_OBFUSCATE(str)

struct GUIManager {
private:
    bool _initialized;
    GameObject* menuInstance;
    Text* menuText;

public:
    GUIManager() : _initialized(false), menuInstance(nullptr), menuText(nullptr) {
        BNM_LOG_INFO("loaded");
    }

    std::vector<std::pair<GameObject*, Text*>> guis;

    std::pair<GameObject*, Text*> CreateTextGUI(const std::string& text, const std::string& name, TextAnchor alignment, const Vector3& loctrans) {
        BNM_LOG_INFO("did gui create");

        menuInstance = (GameObject*)GameObject::GetClass().CreateNewObjectParameters(CreateMonoString(name.c_str()));

        Canvas* canvas = (Canvas*)menuInstance->AddComponent(Canvas::GetType());
        canvas->SetRenderMode(RenderMode::WorldSpace);
        canvas->SetWorldCamera(Camera::GetMain());

        menuInstance->AddComponent(CanvasScaler::GetType());
        menuInstance->AddComponent(GraphicRaycaster::GetType());

        RectTransform* menuTransform = (RectTransform*)menuInstance->GetComponent(RectTransform::GetType());
        menuTransform->SetSizeDelta(Vector2(5.f, 5.f));
        menuTransform->SetLocalScale(Vector3(0.65f, 0.65f, 0.65f));

        GameObject* textObj = (GameObject*)GameObject::GetClass().CreateNewObjectParameters(CreateMonoString(O("[Menu Text]")));
        textObj->GetTransform()->SetParent(menuInstance->GetTransform(), false);

        menuText = (Text*)textObj->AddComponent(Text::GetType());
        menuText->SetFontSize(10);
        menuText->SetText(text.c_str());
        menuText->SetAlignment(alignment);

        Font* fontToUse = nullptr;
        GameObject* fontObj;
        if (GameObject::Find("COC Text")->GetComponent(Text::GetType())) {
            fontObj = GameObject::Find("COC Text"); // For updates when coc text was just Text
        } else {
            fontObj = GameObject::Find("Environment Objects/LocalObjects_Prefab/TreeRoom/TreeRoomInteractables/UI/-- PhysicalComputer UI --/keyboard/Buttons/Text/u"); // For updates when coc text got changed to TextMeshPro
        }
        if (fontObj && fontObj->Alive()) {
            Text* refText = (Text*)fontObj->GetComponent(Text::GetType());
            if (refText && refText->Alive()) {
                fontToUse = refText->GetFont();
            }
        }

        if (fontToUse == nullptr || !fontToUse->Alive()) {
            fontToUse = (Font*)Resources::GetBuiltinResource(Font::GetType(), "Arial.ttf"); // Fallback font incase the other 2 arent there for some reason
        }

        menuText->SetFont(fontToUse);

        Material* guiMat = (Material*)Material::GetClass().CreateNewObjectParameters(
                Shader::Find(O("GUI/Text Shader"))
        );
        menuText->SetMaterial(guiMat);

        RectTransform* textTransform = (RectTransform*)textObj->GetComponent(RectTransform::GetType());
        textTransform->SetSizeDelta(Vector2(260.f, 180.f));
        textTransform->SetLocalScale(Vector3(0.01f, 0.01f, 1.f));
        textTransform->SetLocalPosition(loctrans);

        Transform* camTransform = Camera::GetMain()->GetTransform();
        menuInstance->GetTransform()->SetParent(camTransform, false);
        menuInstance->GetTransform()->SetLocalPosition(Vector3::zero);
        menuInstance->GetTransform()->SetLocalRotation(camTransform->GetLocalRotation());

        BNM_LOG_INFO("loaded");
        guis.push_back({menuInstance, menuText});
        return { menuInstance, menuText };
    }

    void Destroy() {
        if (!_initialized) return;
        _initialized = false;

        if (menuInstance) {
            GameObject::Destroy(menuInstance);
            menuInstance = nullptr;
            menuText = nullptr;
        }
    }

    void SetText(const std::string& tex) {
        if (menuText && menuText->Alive())
            menuText->SetText(tex);
    }

    void SetDock(TextAnchor dockPos) {
        if (menuText && menuText->Alive())
            menuText->SetAlignment((TextAnchor)dockPos);
    }
};
