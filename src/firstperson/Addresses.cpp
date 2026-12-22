/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * From Improved Camera SE NG (ArranzCNL and contributors), adapted for PhoneVR.
 */

#include "Addresses.h"

namespace Address {

	namespace Function {

		bool ShaderReferenceEffect_Sub_140584680(void* arg)
		{
			using func_t = decltype(&ShaderReferenceEffect_Sub_140584680);
			REL::Relocation<func_t> func{ REL::RelocationID(34131, 34933) };
			return func(arg);
		}

		std::int32_t GetEquippedItemTypeID(RE::Actor* actor, bool rightHand)
		{
			// The game compares the whole register, so the hand is passed as an integer.
			using func_t = std::int32_t(void*, std::int32_t, RE::Actor*, std::int32_t);
			REL::Relocation<func_t*> func{ REL::RelocationID(53876, 54685) };
			return func(nullptr, 0, actor, rightHand ? 1 : 0);
		}

		bool Ragdoll_IsTaskPoolRequired()
		{
			using func_t = decltype(&Ragdoll_IsTaskPoolRequired);
			REL::Relocation<func_t> func{ REL::RelocationID(38079, 39033) };
			return func();
		}

		RE::NiNode* Get3D(RE::TESObjectREFR* objectREFR)
		{
			using func_t = decltype(&Get3D);
			REL::Relocation<func_t> func{ REL::RelocationID(19308, 19735) };
			return func(objectREFR);
		}

		void ResetNodes(RE::ActorMagicCaster* magicCaster)
		{
			using func_t = decltype(&ResetNodes);
			REL::Relocation<func_t> func{ REL::RelocationID(33375, 34156) };
			return func(magicCaster);
		}
	}

	namespace Variable {

		float* NiNodeGlobalTime;
		
		float* fDefaultWorldFOV;
		
		float* fMinCurrentZoom;
		float* fSittingMaxLookingDown;
		float* fMountedMaxLookingUp;
		float* fMountedMaxLookingDown;
		float* fFlyingMaxLookingUp;
		float* fFlyingMaxLookingDown;
	}
}
