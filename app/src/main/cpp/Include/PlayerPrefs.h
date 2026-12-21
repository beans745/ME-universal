#pragma once
#include <BNMIncludes.hpp>

namespace UnityEngine {
	class PlayerPrefs : public BNM::IL2CPP::Il2CppObject
	{
		public:
		static BNM::Class StaticClass() {
			return BNM::Class("UnityEngine", "PlayerPrefs", BNM::Image("UnityEngine.CoreModule.dll"));
		}
		
		
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> static T TrySetInt(BNM::Structures::Mono::String* key, int $value) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, int))BNM::GetExternMethod("UnityEngine::PlayerPrefs::TrySetInt");
			return (T)__bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> static T TrySetFloat(BNM::Structures::Mono::String* key, float $value) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, float))BNM::GetExternMethod("UnityEngine::PlayerPrefs::TrySetFloat");
			return (T)__bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.Boolean */
		template <typename T = bool> static T TrySetSetString(BNM::Structures::Mono::String* key, BNM::Structures::Mono::String* $value) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, BNM::Structures::Mono::String*))BNM::GetExternMethod("UnityEngine::PlayerPrefs::TrySetSetString");
			return (T)__bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T SetInt(BNM::Structures::Mono::String* key, int $value) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SetInt", 2);
			return __bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.Int32 */
		template <typename T = int> static T GetInt(BNM::Structures::Mono::String* key, int defaultValue) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, int))BNM::GetExternMethod("UnityEngine::PlayerPrefs::GetInt");
			return (T)__bnm__method__(key, defaultValue);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T SetFloat(BNM::Structures::Mono::String* key, float $value) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SetFloat", 2);
			return __bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.Single */
		template <typename T = float> static T GetFloat(BNM::Structures::Mono::String* key, float defaultValue) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, float))BNM::GetExternMethod("UnityEngine::PlayerPrefs::GetFloat");
			return (T)__bnm__method__(key, defaultValue);
		}
		/* @brief Orig Type: System.Single */
		template <typename T = float> static T GetFloat_1(BNM::Structures::Mono::String* key) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetFloat", 1);
			return __bnm__method__(key);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T SetString(BNM::Structures::Mono::String* key, BNM::Structures::Mono::String* $value) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("SetString", 2);
			return __bnm__method__(key, $value);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> static T GetString(BNM::Structures::Mono::String* key, BNM::Structures::Mono::String* defaultValue) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*, BNM::Structures::Mono::String*))BNM::GetExternMethod("UnityEngine::PlayerPrefs::GetString");
			return (T)__bnm__method__(key, defaultValue);
		}
		/* @brief Orig Type: System.String */
		template <typename T = BNM::Structures::Mono::String*> static T GetString_1(BNM::Structures::Mono::String* key) {
			static BNM::Method<T> __bnm__method__ = StaticClass().GetMethod("GetString", 1);
			return __bnm__method__(key);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T DeleteKey(BNM::Structures::Mono::String* key) {
			static auto __bnm__method__ = (T(*)(BNM::Structures::Mono::String*))BNM::GetExternMethod("UnityEngine::PlayerPrefs::DeleteKey");
			return (T)__bnm__method__(key);
		}
		/* @brief Orig Type: System.Void */
		template <typename T = void> static T Save() {
			static auto __bnm__method__ = (T(*)())BNM::GetExternMethod("UnityEngine::PlayerPrefs::Save");
			return (T)__bnm__method__();
		}
		
	};
}
