/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Hooks from Improved Camera SE NG (ArranzCNL and contributors), rewritten for PhoneVR:
 * addresses for game version 1.7.104, and every patch site is checked before the first write.
 */

#include "Install.h"

#include "Addresses.h"
#include "EventsSkyrim.h"
#include "Helper.h"
#include "ImprovedCameraSE.h"
#include "NativePhone.h"
#include "Sites.h"

#include <detours/detours.h>

namespace {

	std::unique_ptr<Port::Config> config;
	std::unique_ptr<ImprovedCamera::ImprovedCameraSE> ic;
	std::uintptr_t fadeSite = 0;  // 0 when third person fading is left alone

	struct UpdateSwitchPOV {
		static void thunk(RE::PlayerCharacter* player, void* arg2)
		{
			func(player, arg2);
			ic->UpdateSwitchPOV();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	// Skip the player's fade while the camera sits inside the model, and restore it otherwise.
	void UpdateFade()
	{
		static bool skipped = false;
		const bool skip = ic->IsFirstPerson();
		if (!fadeSite || skip == skipped)
			return;

		static constexpr std::uint8_t original[]{ 0xF3, 0x0F }, jump[]{ 0xEB, 0x58 };
		if (REL::safe_write(fadeSite, skip ? jump : original, 2, skip ? original : jump, 2))
			skipped = skip;
		else
			fadeSite = 0;  // Something else patched it
	}

	struct UpdateCamera {
		static void thunk(RE::TESCamera* camera)
		{
			func(camera);
			if (!camera->currentState)
				return;

			static std::uint8_t previous = 255, current = 255;
			const auto id = static_cast<std::uint8_t>(camera->currentState->id);
			if (current != id)
			{
				previous = current;
				current = id;
			}
			ic->UpdateCamera(current, previous, 0.0f);
			UpdateFade();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct UpdateFirstPerson {
		static void thunk(RE::NiAVObject* object, RE::NiUpdateData* data)
		{
			func(object, data);
			ic->UpdateFirstPerson();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	// Fixes the body being hidden indoors.
	struct CellGet3D {
		static RE::NiNode* thunk(RE::TESObjectREFR* object) { return Address::Function::Get3D(object); }
	};

	struct SmoothAnimationTransitions {
		static bool thunk(RE::Actor* actor) { return actor && ic->SmoothAnimationTransitions(); }
	};

	// Fixes first person magic with third person arms.
	struct GetEffectNode {
		static bool thunk(void*)
		{
			if (!RE::PlayerCamera::GetSingleton()->IsInFirstPerson())
				return true;
			return RE::PlayerCharacter::GetSingleton()->AsActorState()->IsWeaponDrawn() && config->General().bEnableThirdPersonArms;
		}
	};

	struct HeadTracking {
		static void thunk(void* arg1, void* arg2, void* arg3)
		{
			if (ic->UpdateHeadTracking())
				func(arg1, arg2, arg3);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct TogglePOV {
		static void thunk(RE::TogglePOVHandler* handler, RE::ButtonEvent* button, RE::PlayerControlsData* data)
		{
			if (handler->pressRegistered && button->Value() == 0.0f && button->HeldDuration() < 0.3f)
				ic->TogglePOV();
			func(handler, button, data);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void ForceFirstPerson()
	{
		RE::PlayerCamera::GetSingleton()->ForceFirstPerson();
		ic->ForceFirstPerson();
	}

	void ForceThirdPerson()
	{
		RE::PlayerCamera::GetSingleton()->ForceThirdPerson();
		ic->ForceThirdPerson();
	}

	bool ShaderEffect1(void* effect, RE::Actor* actor) { return ic->ShaderReferenceEffectFix1(effect, actor); }
	void ShaderEffect2(void* effect, RE::Actor* actor) { ic->ShaderReferenceEffectFix2(effect, actor); }

	struct Ragdoll {
		static void* thunk(void* pool, RE::Actor* actor, float a3, float a4, float a5, float a6)
		{
			ic->Ragdoll(actor);
			return func(pool, actor, a3, a4, a5, a6);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	bool RagdollTaskRequired(RE::Actor* actor)
	{
		return Address::Function::Ragdoll_IsTaskPoolRequired() || ic->Ragdoll_IsTaskPoolRequired(actor);
	}

	struct RagdollUpwards {
		static void thunk(RE::NiAVObject* object, RE::NiUpdateData* data)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (player && player->Get3D() == object)
				ic->Ragdoll_UpdateObjectUpwards(player);
			func(object, data);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct RagdollDeath {
		static void* thunk(void* pool, RE::Actor* actor, float a3, void* a4, std::uint8_t a5, std::uint8_t a6)
		{
			ic->Ragdoll(actor);
			return func(pool, actor, a3, a4, a5, a6);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct KillActor {
		static void* thunk(RE::Actor* actor, void* a2, float a3, std::uint8_t a4, std::uint8_t a5)
		{
			ic->Ragdoll_UpdateObjectUpwards(actor);
			return func(actor, a2, a3, a4, a5);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	using CameraFrustum = void (*)(RE::NiCamera*, float, float, float, std::uint32_t, std::uint32_t, std::uint8_t, std::uint8_t, float);
	CameraFrustum originalFrustum = nullptr;

	void UpdateFrustum(RE::NiCamera* camera, float fov, float nearPlane, float farPlane, std::uint32_t width, std::uint32_t height, std::uint8_t a7, std::uint8_t a8, float fov2)
	{
		originalFrustum(camera, fov, ic->UpdateNearDistance(nearPlane), farPlane, width, height, a7, a8, fov2);
	}

	template <class T, std::size_t N>
	void Call(std::uintptr_t address)
	{
		const auto original = SKSE::GetTrampoline().write_call<N>(address, T::thunk);
		if constexpr (requires { T::func; })
			T::func = original;
	}

	// The game keeps the actor in rbx at these calls; pass it on in the wanted argument register.
	template <std::size_t N, class F>
	void CallWithRbx(std::uintptr_t address, std::uint8_t registers, F function)
	{
		std::array<std::uint8_t, 17> code{ 0x48, 0x89, registers, 0xFF, 0x25, 0, 0, 0, 0 };  // mov r, rbx; jmp [rip]
		const auto target = reinterpret_cast<std::uintptr_t>(function);
		std::memcpy(code.data() + 9, &target, sizeof(target));

		auto& trampoline = SKSE::GetTrampoline();
		void* stub = trampoline.allocate(code.size());
		std::memcpy(stub, code.data(), code.size());
		trampoline.write_call<N>(address, reinterpret_cast<std::uintptr_t>(stub));
	}

	template <class F>
	void ReplaceFunction(const firstperson::Site& site, std::uintptr_t address, F function)
	{
		std::array<std::uint8_t, 12> code{ 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0 };  // mov rax, target; jmp rax
		const auto target = reinterpret_cast<std::uintptr_t>(function);
		std::memcpy(code.data() + 2, &target, sizeof(target));
		(void)REL::safe_write(address, code.data(), code.size(), site.expected.data(), site.size);
	}

	const firstperson::Table* FindTable()
	{
		const auto version = REL::Module::get().version();
		for (const auto& table : firstperson::tables)
		{
			if (version == REL::Version(table.version[0], table.version[1], table.version[2], table.version[3]))
				return &table;
		}
		return nullptr;
	}
}

namespace Port {

	const Config* GetConfig() { return config.get(); }
	ImprovedCamera::ImprovedCameraSE* GetCamera() { return ic.get(); }

	float HeadPitch() { return PitchOf(nativephone::headPose()); }
}

namespace firstperson {

	void install()
	{
		const std::filesystem::path folder = "Data/SKSE/Plugins";
		std::error_code error;
		if (ic || !std::filesystem::exists(folder / "PhoneVR-first-person.enable", error))
			return;
		if (std::filesystem::exists(folder / "ImprovedCameraSE.dll", error))
		{
			logger::warn("First-person body: off, ImprovedCameraSE.dll is installed and does the same");
			return;
		}

		const auto* table = FindTable();
		if (!table)
		{
			logger::warn("First-person body: off, unknown game version");
			return;
		}

		std::array<std::uintptr_t, kSites> at{};
		for (std::size_t i = 0; i < kSites; ++i)
		{
			const auto& site = table->sites[i];
			if (!site.id)
				continue;
			at[i] = REL::ID(site.id).address() + site.offset;
			if (!matches(site, reinterpret_cast<const std::uint8_t*>(at[i])))
			{
				if (i == kFade)
				{
					at[i] = 0;  // Display Tweaks patches this too; not needed then
					continue;
				}
				logger::warn("First-person body: off, unexpected game code at {}", siteNames[i]);
				return;
			}
		}

		originalFrustum = reinterpret_cast<CameraFrustum>(at[kFrustum]);
		DetourTransactionBegin();
		DetourUpdateThread(GetCurrentThread());
		DetourAttach(&reinterpret_cast<PVOID&>(originalFrustum), reinterpret_cast<PVOID>(UpdateFrustum));

		config = std::make_unique<Port::Config>();
		std::ifstream file(folder / "PhoneVR-first-person.ini");
		config->Load(file);

		using namespace Address::Variable;
		fDefaultWorldFOV = reinterpret_cast<float*>(REL::RelocationID(512129, 388785).address());
		fMinCurrentZoom = reinterpret_cast<float*>(REL::RelocationID(509882, 382633).address());
		fSittingMaxLookingDown = reinterpret_cast<float*>(REL::RelocationID(503108, 371032).address());
		fMountedMaxLookingUp = reinterpret_cast<float*>(REL::RelocationID(509846, 382579).address());
		fMountedMaxLookingDown = reinterpret_cast<float*>(REL::RelocationID(503104, 371026).address());
		fFlyingMaxLookingUp = reinterpret_cast<float*>(REL::RelocationID(508527, 380228).address());
		fFlyingMaxLookingDown = reinterpret_cast<float*>(REL::RelocationID(503106, 371029).address());
		ic = std::make_unique<ImprovedCamera::ImprovedCameraSE>();

		if (DetourTransactionCommit() != NO_ERROR)
		{
			logger::error("First-person body: off, the camera hook failed");
			ic.reset();
			config.reset();
			return;
		}

		SKSE::AllocTrampoline(512);
		Call<UpdateSwitchPOV, 5>(at[kSwitchPOV]);
		Call<UpdateCamera, 5>(at[kCamera]);
		Call<UpdateFirstPerson, 5>(at[kFirstPerson]);
		Call<CellGet3D, 6>(at[kCellGet3D]);
		Call<SmoothAnimationTransitions, 6>(at[kSmoothAnimation]);
		Call<GetEffectNode, 6>(at[kEffectNode]);
		CallWithRbx<5>(at[kShaderEffect1], 0xDA, ShaderEffect1);  // rdx
		CallWithRbx<6>(at[kShaderEffect2], 0xDA, ShaderEffect2);  // rdx
		Call<Ragdoll, 5>(at[kRagdoll]);
		CallWithRbx<5>(at[kRagdollTask], 0xD9, RagdollTaskRequired);  // rcx
		Call<RagdollUpwards, 5>(at[kRagdollUpwards]);
		Call<RagdollDeath, 5>(at[kRagdollDeath]);
		Call<KillActor, 5>(at[kKillActor]);
		ReplaceFunction(table->sites[kForceFirst], at[kForceFirst], ForceFirstPerson);
		ReplaceFunction(table->sites[kForceThird], at[kForceThird], ForceThirdPerson);

		HeadTracking::func = REL::Relocation<std::uintptr_t>(RE::VTABLE_BSLookAtModifier[0]).write_vfunc(23, HeadTracking::thunk);
		TogglePOV::func = REL::Relocation<std::uintptr_t>(RE::VTABLE_TogglePOVHandler[0]).write_vfunc(4, TogglePOV::thunk);

		static constexpr std::uint8_t nop[]{ 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 }, nop2[]{ 0x66, 0x90 };
		const auto patch = [&](std::size_t i, const std::uint8_t* bytes, std::size_t size) {
			const auto& site = table->sites[i];
			if (at[i])
				(void)REL::safe_write(at[i], bytes, size, site.expected.data(), site.size);
		};
		patch(kNearIndoors, nop, sizeof(nop));  // The game resets the near distance indoors
		patch(kHorse1, nop2, sizeof(nop2));     // Allows looking down on a horse
		patch(kHorse2, nop2, sizeof(nop2));
		fadeSite = at[kFade];
		logger::info("First-person body: on");
	}

	void onDataLoaded()
	{
		if (!ic)
			return;
		ic->DetectMods();
		Events::Observer::Register();
	}

	void onGameLoaded()
	{
		if (!ic)
			return;
		Events::Observer::WatchPlayer();
		ic->ResetState();
	}
}
