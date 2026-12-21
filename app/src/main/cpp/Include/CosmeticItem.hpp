#pragma once
#include "BNMIncludes.hpp"
#include <string>

namespace GlobalNamespace {
    class CosmeticItemClass{
    public:
        struct CosmeticItem {
            // Original Type: System:String | Offset 0x10 | RVA 0xffffff89497eb010
            Mono::String itemName;
            // Original Type: System:String | Offset 0x18 | RVA 0xffffff89497eb018
            std::string itemSlot;
            // Original Type: UnityEngine:Sprite | Offset 0x20 | RVA 0xffffff89497eb020
            BNM::IL2CPP::Il2CppObject* itemPicture;
            // Original Type: System:String | Offset 0x28 | RVA 0xffffff89497eb028
            std::string displayName;
            // Original Type: System:Int32 | Offset 0x30 | RVA 0xffffff89497eb030
            int cost;
            // Original Type: System:String[] | Offset 0x38 | RVA 0xffffff89497eb038
            ::BNM::Structures::Mono::Array<std::string>* bundledItems;
            // Original Type: System:Boolean | Offset 0x40 | RVA 0xffffff89497eb040
            bool canTryOn;
        };
    };
}
