#pragma once
#include <BNMIncludes.hpp>

namespace GorillaNetworking {
	class CosmeticsController : public BNM::UnityEngine::MonoBehaviour
	{
		public:
		static BNM::Class StaticClass() {
			return BNM::Class("GorillaNetworking", "CosmeticsController", BNM::Image("Assembly-CSharp.dll"));
		}
		
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> static T maximumTransferrableItems() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("maximumTransferrableItems");
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		static void set_maximumTransferrableItems(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("maximumTransferrableItems");
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController */
		template <typename T = GorillaNetworking::CosmeticsController*> static T instance() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("instance");
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController */
		static void set_instance(GorillaNetworking::CosmeticsController* value) {
			static BNM::Field<GorillaNetworking::CosmeticsController*> __bnm__field__ = StaticClass().GetField("instance");
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T allCosmetics() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("allCosmetics");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_allCosmetics(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("allCosmetics");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.Dictionary`2<System.String,GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T allCosmeticsDict() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("allCosmeticsDict");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.Dictionary`2<System.String,GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_allCosmeticsDict(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("allCosmeticsDict");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.Dictionary`2<System.String,System.String> */
		template <typename T = void* /*GENERICTYPE*/> T allCosmeticsItemIDsfromDisplayNamesDict() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("allCosmeticsItemIDsfromDisplayNamesDict");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.Dictionary`2<System.String,System.String> */
		void set_allCosmeticsItemIDsfromDisplayNamesDict(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("allCosmeticsItemIDsfromDisplayNamesDict");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T nullItem() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("nullItem");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		void set_nullItem(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("nullItem");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T catalog() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("catalog");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_catalog(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("catalog");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.GorillaComputer */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T computer() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("computer");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.GorillaComputer */
		void set_computer(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("computer");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T tempStringArray() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("tempStringArray");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String[] */
		void set_tempStringArray(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("tempStringArray");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T tempItem() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("tempItem");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		void set_tempItem(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("tempItem");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<PlayFab.ClientModels.CatalogItem> */
		template <typename T = void* /*GENERICTYPE*/> T catalogItems() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("catalogItems");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<PlayFab.ClientModels.CatalogItem> */
		void set_catalogItems(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("catalogItems");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T tryTwice() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("tryTwice");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_tryTwice(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("tryTwice");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T tryOnSet() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("tryOnSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		void set_tryOnSet(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("tryOnSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: FittingRoomButton[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T fittingRoomButtons() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("fittingRoomButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: FittingRoomButton[] */
		void set_fittingRoomButtons(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("fittingRoomButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: CosmeticStand[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T cosmeticStands() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("cosmeticStands");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: CosmeticStand[] */
		void set_cosmeticStands(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("cosmeticStands");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T currentCart() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentCart");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_currentCart(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("currentCart");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/PurchaseItemStages */
		template <typename T = int> T currentPurchaseItemStage() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentPurchaseItemStage");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/PurchaseItemStages */
		void set_currentPurchaseItemStage(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("currentPurchaseItemStage");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: CheckoutCartButton[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T checkoutCartButtons() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("checkoutCartButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: CheckoutCartButton[] */
		void set_checkoutCartButtons(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("checkoutCartButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: PurchaseItemButton */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T leftPurchaseButton() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("leftPurchaseButton");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: PurchaseItemButton */
		void set_leftPurchaseButton(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("leftPurchaseButton");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: PurchaseItemButton */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T rightPurchaseButton() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("rightPurchaseButton");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: PurchaseItemButton */
		void set_rightPurchaseButton(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("rightPurchaseButton");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T purchaseText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("purchaseText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_purchaseText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("purchaseText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T itemToBuy() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("itemToBuy");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		void set_itemToBuy(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("itemToBuy");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: HeadModel */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T checkoutHeadModel() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("checkoutHeadModel");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: HeadModel */
		void set_checkoutHeadModel(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("checkoutHeadModel");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<System.String> */
		template <typename T = void* /*GENERICTYPE*/> T playerIDList() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("playerIDList");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<System.String> */
		void set_playerIDList(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("playerIDList");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T foundCosmetic() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("foundCosmetic");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_foundCosmetic(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("foundCosmetic");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T attempts() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("attempts");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_attempts(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("attempts");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T finalLine() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("finalLine");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_finalLine(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("finalLine");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T purchaseLocked() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("purchaseLocked");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_purchaseLocked(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("purchaseLocked");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T isLastHandTouchedLeft() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("isLastHandTouchedLeft");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_isLastHandTouchedLeft(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("isLastHandTouchedLeft");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T cachedSet() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("cachedSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		void set_cachedSet(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("cachedSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/Wardrobe[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T wardrobes() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("wardrobes");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/Wardrobe[] */
		void set_wardrobes(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("wardrobes");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T unlockedCosmetics() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("unlockedCosmetics");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_unlockedCosmetics(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("unlockedCosmetics");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T unlockedHats() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("unlockedHats");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_unlockedHats(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("unlockedHats");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T unlockedFaces() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("unlockedFaces");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_unlockedFaces(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("unlockedFaces");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T unlockedBadges() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("unlockedBadges");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_unlockedBadges(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("unlockedBadges");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		template <typename T = void* /*GENERICTYPE*/> T unlockedHoldable() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("unlockedHoldable");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem> */
		void set_unlockedHoldable(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("unlockedHoldable");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T cosmeticsPages() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("cosmeticsPages");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32[] */
		void set_cosmeticsPages(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("cosmeticsPages");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem>[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T itemLists() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("itemLists");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticItem>[] */
		void set_itemLists(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("itemLists");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T wardrobeType() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("wardrobeType");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_wardrobeType(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("wardrobeType");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T currentWornSet() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentWornSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticSet */
		void set_currentWornSet(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("currentWornSet");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T concatStringCosmeticsAllowed() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("concatStringCosmeticsAllowed");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_concatStringCosmeticsAllowed(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("concatStringCosmeticsAllowed");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T atmText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("atmText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_atmText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("atmText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T currentAtmString() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentAtmString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_currentAtmString(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("currentAtmString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T infoText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("infoText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_infoText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("infoText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T earlyAccessText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("earlyAccessText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_earlyAccessText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("earlyAccessText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T purchaseButtonText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("purchaseButtonText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text[] */
		void set_purchaseButtonText(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("purchaseButtonText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T dailyText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("dailyText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_dailyText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("dailyText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/ATMStages */
		template <typename T = int> T currentATMStage() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentATMStage");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/ATMStages */
		void set_currentATMStage(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("currentATMStage");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T atmButtonsText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("atmButtonsText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_atmButtonsText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("atmButtonsText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T currencyBalance() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currencyBalance");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_currencyBalance(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("currencyBalance");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T currencyName() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currencyName");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_currencyName(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("currencyName");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: PurchaseCurrencyButton[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T purchaseCurrencyButtons() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("purchaseCurrencyButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: PurchaseCurrencyButton[] */
		void set_purchaseCurrencyButtons(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("purchaseCurrencyButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T currencyBoardText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currencyBoardText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_currencyBoardText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("currencyBoardText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: UnityEngine.UI.Text */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T currencyBoxText() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currencyBoxText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: UnityEngine.UI.Text */
		void set_currencyBoxText(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("currencyBoxText");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T startingCurrencyBoxTextString() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("startingCurrencyBoxTextString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_startingCurrencyBoxTextString(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("startingCurrencyBoxTextString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T successfulCurrencyPurchaseTextString() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("successfulCurrencyPurchaseTextString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_successfulCurrencyPurchaseTextString(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("successfulCurrencyPurchaseTextString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T numShinyRocksToBuy() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("numShinyRocksToBuy");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_numShinyRocksToBuy(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("numShinyRocksToBuy");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Single */
		template <typename T = float> T shinyRocksCost() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("shinyRocksCost");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Single */
		void set_shinyRocksCost(float value) {
			static BNM::Field<float> __bnm__field__ = StaticClass().GetField("shinyRocksCost");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T itemToPurchase() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("itemToPurchase");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_itemToPurchase(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("itemToPurchase");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T confirmedDidntPlayInBeta() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("confirmedDidntPlayInBeta");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_confirmedDidntPlayInBeta(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("confirmedDidntPlayInBeta");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T playedInBeta() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("playedInBeta");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_playedInBeta(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("playedInBeta");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T gotMyDaily() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("gotMyDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_gotMyDaily(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("gotMyDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T checkedDaily() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("checkedDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_checkedDaily(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("checkedDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T currentPurchaseID() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentPurchaseID");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_currentPurchaseID(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("currentPurchaseID");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T hasPrice() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("hasPrice");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_hasPrice(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("hasPrice");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T searchIndex() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("searchIndex");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_searchIndex(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("searchIndex");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T iterator() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("iterator");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_iterator(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("iterator");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T cosmeticItemVar() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("cosmeticItemVar");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		void set_cosmeticItemVar(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("cosmeticItemVar");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: EarlyAccessButton[] */
		template <typename T = BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> T earlyAccessButtons() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("earlyAccessButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: EarlyAccessButton[] */
		void set_earlyAccessButtons(BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>* value) {
			static BNM::Field<BNM::Structures::Mono::Array<BNM::IL2CPP::Il2CppObject*>*> __bnm__field__ = StaticClass().GetField("earlyAccessButtons");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T buyingBundle() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("buyingBundle");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Boolean */
		void set_buyingBundle(bool value) {
			static BNM::Field<bool> __bnm__field__ = StaticClass().GetField("buyingBundle");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.DateTime */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T currentTime() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("currentTime");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.DateTime */
		void set_currentTime(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("currentTime");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T lastDailyLogin() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("lastDailyLogin");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_lastDailyLogin(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("lastDailyLogin");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: PlayFab.ClientModels.UserDataRecord */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T userDataRecord() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("userDataRecord");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: PlayFab.ClientModels.UserDataRecord */
		void set_userDataRecord(BNM::IL2CPP::Il2CppObject* value) {
			static BNM::Field<BNM::IL2CPP::Il2CppObject*> __bnm__field__ = StaticClass().GetField("userDataRecord");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> T secondsUntilTomorrow() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("secondsUntilTomorrow");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Int32 */
		void set_secondsUntilTomorrow(int value) {
			static BNM::Field<int> __bnm__field__ = StaticClass().GetField("secondsUntilTomorrow");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.Single */
		template <typename T = float> T secondsToWaitToCheckDaily() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("secondsToWaitToCheckDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.Single */
		void set_secondsToWaitToCheckDaily(float value) {
			static BNM::Field<float> __bnm__field__ = StaticClass().GetField("secondsToWaitToCheckDaily");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T returnString() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("returnString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: System.String */
		void set_returnString(BNM::Structures::Mono::String* value) {
			static BNM::Field<BNM::Structures::Mono::String*> __bnm__field__ = StaticClass().GetField("returnString");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		/* @brief Orig Type: Steamworks.Callback`1<Steamworks.MicroTxnAuthorizationResponse_t> */
		template <typename T = void* /*GENERICTYPE*/> T m_MicroTxnAuthorizationResponse() {
			static BNM::Field<T> __bnm__field__ = StaticClass().GetField("m_MicroTxnAuthorizationResponse");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			return __bnm__field__();
		}
		/* @param value Orig Type: Steamworks.Callback`1<Steamworks.MicroTxnAuthorizationResponse_t> */
		void set_m_MicroTxnAuthorizationResponse(void* /*GENERICTYPE*/ value) {
			static BNM::Field<void* /*GENERICTYPE*/> __bnm__field__ = StaticClass().GetField("m_MicroTxnAuthorizationResponse");
			__bnm__field__.SetInstance((BNM::IL2CPP::Il2CppObject*)this);
			__bnm__field__.Set(value);
		}
		
		/* @brief Orig Type: System.Void */
		template <typename T = void> T Awake() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("Awake", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T Update() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("Update", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticSlots */
		template <typename T = int> T CategoryToNonTransferrableSlot(int category) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("CategoryToNonTransferrableSlot", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](category);
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticSlots */
		template <typename T = int> T DropPositionToCosmeticSlot(int pos) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("DropPositionToCosmeticSlot", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pos);
		}
		/* @brief Orig Type: BodyDockPositions/DropPositions */
		template <typename T = int> static T CosmeticSlotToDropPosition(int slot) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("CosmeticSlotToDropPosition", 1);
			return __bnm__method__(slot);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SaveItemPreference(int slot, int slotIdx, BNM::IL2CPP::Il2CppObject* newItem) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SaveItemPreference", 3);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](slot, slotIdx, newItem);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SaveCurrentItemPreferences() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SaveCurrentItemPreferences", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T ApplyCosmeticToSet(BNM::IL2CPP::Il2CppObject* set, BNM::IL2CPP::Il2CppObject* newItem, int slotIdx, int slot, bool applyToPlayerPrefs, void* /*GENERICTYPE*/ appliedSlots) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("ApplyCosmeticToSet", 6);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](set, newItem, slotIdx, slot, applyToPlayerPrefs, appliedSlots);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PrivApplyCosmeticItemToSet(BNM::IL2CPP::Il2CppObject* set, BNM::IL2CPP::Il2CppObject* newItem, bool isLeftHand, bool applyToPlayerPrefs, void* /*GENERICTYPE*/ appliedSlots) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PrivApplyCosmeticItemToSet", 5);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](set, newItem, isLeftHand, applyToPlayerPrefs, appliedSlots);
		}
		/* @brief Orig Type: System.Collections.Generic.List`1<GorillaNetworking.CosmeticsController/CosmeticSlots> */
		template <typename T = void* /*GENERICTYPE*/> T ApplyCosmeticItemToSet(BNM::IL2CPP::Il2CppObject* set, BNM::IL2CPP::Il2CppObject* newItem, bool isLeftHand, bool applyToPlayerPrefs) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("ApplyCosmeticItemToSet", 4);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](set, newItem, isLeftHand, applyToPlayerPrefs);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T RemoveCosmeticItemFromSet(BNM::IL2CPP::Il2CppObject* set, BNM::Structures::Mono::String* itemName, bool applyToPlayerPrefs) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("RemoveCosmeticItemFromSet", 3);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](set, itemName, applyToPlayerPrefs);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressFittingRoomButton(BNM::IL2CPP::Il2CppObject* pressedFittingRoomButton, bool isLeftHand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressFittingRoomButton", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pressedFittingRoomButton, isLeftHand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressCosmeticStandButton(BNM::IL2CPP::Il2CppObject* pressedStand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressCosmeticStandButton", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pressedStand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressWardrobeItemButton(BNM::IL2CPP::Il2CppObject* cosmeticItem, bool isLeftHand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressWardrobeItemButton", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](cosmeticItem, isLeftHand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressWardrobeFunctionButton(BNM::Structures::Mono::String* function) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressWardrobeFunctionButton", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](function);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T ClearCheckout() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("ClearCheckout", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressCheckoutCartButton(BNM::IL2CPP::Il2CppObject* pressedCheckoutCartButton, bool isLeftHand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressCheckoutCartButton", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pressedCheckoutCartButton, isLeftHand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressPurchaseItemButton(BNM::IL2CPP::Il2CppObject* pressedPurchaseItemButton, bool isLeftHand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressPurchaseItemButton", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pressedPurchaseItemButton, isLeftHand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressEarlyAccessButton() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressEarlyAccessButton", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T ProcessPurchaseItemState(BNM::Structures::Mono::String* buttonSide, bool isLeftHand) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("ProcessPurchaseItemState", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](buttonSide, isLeftHand);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T FormattedPurchaseText(BNM::Structures::Mono::String* finalLineVar) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("FormattedPurchaseText", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](finalLineVar);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PurchaseItem() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PurchaseItem", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T UnlockItem(BNM::Structures::Mono::String* itemIdToUnlock) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("UnlockItem", 1);
			return __bnm__method__(itemIdToUnlock);
		}
		/* @brief Orig Type: System.Collections.IEnumerator */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T CheckIfMyCosmeticsUpdated(BNM::Structures::Mono::String* itemToBuyID) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("CheckIfMyCosmeticsUpdated", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](itemToBuyID);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T UpdateWardrobeModelsAndButtons() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("UpdateWardrobeModelsAndButtons", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T UpdateShoppingCart() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("UpdateShoppingCart", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: GorillaNetworking.CosmeticsController/CosmeticItem */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T GetItemFromDict(BNM::Structures::Mono::String* itemID) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetItemFromDict", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](itemID);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T GetItemNameFromDisplayName(BNM::Structures::Mono::String* displayName) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetItemNameFromDisplayName", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](displayName);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T AnyMatch(BNM::IL2CPP::Il2CppObject* set, BNM::IL2CPP::Il2CppObject* item) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("AnyMatch", 2);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](set, item);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T Initialize() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("Initialize", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetLastDailyLogin() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetLastDailyLogin", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Collections.IEnumerator */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T CheckCanGetDaily() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("CheckCanGetDaily", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Collections.IEnumerator */
		template <typename T = BNM::IL2CPP::Il2CppObject*> T GetMyDaily() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetMyDaily", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetUserCosmeticsAllowed() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetUserCosmeticsAllowed", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SteamPurchase() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SteamPurchase", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T ProcessATMState(BNM::Structures::Mono::String* currencyButton) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("ProcessATMState", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](currencyButton);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SwitchToStage(int newStage) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SwitchToStage", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](newStage);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PressCurrencyPurchaseButton(BNM::Structures::Mono::String* currencyPurchaseSize) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("PressCurrencyPurchaseButton", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](currencyPurchaseSize);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T OnMicroTxnAuthorizationResponse(BNM::IL2CPP::Il2CppObject* pCallback) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("OnMicroTxnAuthorizationResponse", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](pCallback);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T UpdateCurrencyBoard() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("UpdateCurrencyBoard", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetCurrencyBalance() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetCurrencyBalance", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> T GetItemDisplayName(BNM::IL2CPP::Il2CppObject* item) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetItemDisplayName", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](item);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T LeaveSystemMenu() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("LeaveSystemMenu", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T AlreadyOwnAllBundleButtons() {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("AlreadyOwnAllBundleButtons", 0);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]();
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> T ProcessPurchaseItemStateb__103_0(BNM::IL2CPP::Il2CppObject* x) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<ProcessPurchaseItemState>b__103_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](x);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PurchaseItemb__105_0(BNM::IL2CPP::Il2CppObject* result) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<PurchaseItem>b__105_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](result);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T PurchaseItemb__105_1(BNM::IL2CPP::Il2CppObject* $p0$) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<PurchaseItem>b__105_1", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]($p0$);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetLastDailyLoginb__114_0(BNM::IL2CPP::Il2CppObject* result) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetLastDailyLogin>b__114_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](result);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetLastDailyLoginb__114_1(BNM::IL2CPP::Il2CppObject* error) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetLastDailyLogin>b__114_1", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](error);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetMyDailyb__116_0(BNM::IL2CPP::Il2CppObject* $p0$) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetMyDaily>b__116_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]($p0$);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetUserCosmeticsAllowedb__117_0(BNM::IL2CPP::Il2CppObject* result) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetUserCosmeticsAllowed>b__117_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](result);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetUserCosmeticsAllowedb__117_3(BNM::IL2CPP::Il2CppObject* error) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetUserCosmeticsAllowed>b__117_3", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](error);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetUserCosmeticsAllowedb__117_1(BNM::IL2CPP::Il2CppObject* error) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetUserCosmeticsAllowed>b__117_1", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](error);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SteamPurchaseb__118_0(BNM::IL2CPP::Il2CppObject* result) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<SteamPurchase>b__118_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](result);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SteamPurchaseb__118_2(BNM::IL2CPP::Il2CppObject* $p0$) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<SteamPurchase>b__118_2", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]($p0$);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T SteamPurchaseb__118_3(BNM::IL2CPP::Il2CppObject* error) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<SteamPurchase>b__118_3", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](error);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T OnMicroTxnAuthorizationResponseb__122_0(BNM::IL2CPP::Il2CppObject* $p0$) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<OnMicroTxnAuthorizationResponse>b__122_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]($p0$);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T OnMicroTxnAuthorizationResponseb__122_1(BNM::IL2CPP::Il2CppObject* $p0$) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<OnMicroTxnAuthorizationResponse>b__122_1", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this]($p0$);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> T GetCurrencyBalanceb__124_0(BNM::IL2CPP::Il2CppObject* result) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("<GetCurrencyBalance>b__124_0", 1);
			return __bnm__method__[(BNM::IL2CPP::Il2CppObject*)this](result);
		}
		
	};
}
