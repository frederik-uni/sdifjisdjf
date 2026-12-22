/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * From Improved Camera SE NG (ArranzCNL and contributors), adapted for PhoneVR.
 */

#pragma once

namespace Address {

	namespace Function {

		extern bool ShaderReferenceEffect_Sub_140584680(void* arg);  // 1.6.640
		extern std::int32_t GetEquippedItemTypeID(RE::Actor* actor, bool rightHand = false);
		extern bool Ragdoll_IsTaskPoolRequired();
		extern RE::NiNode* Get3D(RE::TESObjectREFR* objectREFR);
		extern void ResetNodes(RE::ActorMagicCaster* magicCaster);
	}

	namespace Variable {

		extern float* NiNodeGlobalTime;
		extern float* fDefaultWorldFOV;
		extern float* fMinCurrentZoom;
		extern float* fSittingMaxLookingDown;
		extern float* fMountedMaxLookingUp;
		extern float* fMountedMaxLookingDown;
		extern float* fFlyingMaxLookingUp;
		extern float* fFlyingMaxLookingDown;
	}

}
