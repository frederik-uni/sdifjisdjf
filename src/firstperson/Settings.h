/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * From Improved Camera SE NG (ArranzCNL and contributors), adapted for PhoneVR.
 */

#pragma once

namespace Settings {

	struct General {
		bool bEnableBody;
		bool bEnableBodyConsole;
		bool bEnableShadows;
		bool bAdjustPlayerScale;
		float fBodyHeightOffset;
		bool bEnableHead;
		bool bEnableHeadCombat;
		bool bEnableHeadHorse;
		bool bEnableHeadDragon;
		bool bEnableHeadVampireLord;
		bool bEnableHeadWerewolf;
		bool bEnableHeadScripted;
		bool bEnableThirdPersonArms;
		bool bEnableThirdPersonTorch;
		bool bEnableThirdPersonTorchBlock;
		bool bEnableThirdPersonShield;
		bool bEnableThirdPersonShieldBlock;
		bool bEnableThirdPersonBow;
		bool bEnableThirdPersonBowAim;
		bool bEnableThirdPersonCrossbow;
		bool bEnableThirdPersonCrossbowAim;
	};
	struct Hide {
		bool b2HWeapon;
		bool bBow;
		bool bQuiver;
	};
	struct Fixes {
		bool bFirstPersonOverhaul;
		bool bOverrideVanillaArmsOnMovement;
	};
	struct RestrictAngles {
		float fSitting;
		float fSittingMaxLookingUp;
		float fSittingMaxLookingDown;
		float fMounted;
		float fMountedMaxLookingUp;
		float fMountedMaxLookingDown;
		float fFlying;
		float fFlyingMaxLookingUp;
		float fFlyingMaxLookingDown;
		float fVampireLord;
		float fWerewolf;
		float fNecroLich;
		float fScripted;
		float fScriptedPitch;
	};
	struct Events {
		bool bFirstPerson;
		bool bFirstPersonCombat;
		bool bFurniture;
		bool bCrafting;
		bool bKillmove;
		bool bRagdoll;
		bool bDeath;
		bool bCannibal;
		bool bHorse;
		bool bHorseCombat;
		bool bHorseTransition;
		bool bDragon;
		bool bDragonCombat;
		bool bDragonTransition;
		bool bVampireLord;
		bool bWerewolf;
		bool bTransform;
		bool bNecroLich;
		bool bScripted;
		bool bThirdPerson;
	};
	struct FOV {
		bool bEnableOverride;
		float fFirstPerson;
		float fFirstPersonHands;
		float fFirstPersonCombat;
		float fFurniture;
		float fCrafting;
		float fKillmove;
		float fRagdoll;
		float fDeath;
		float fCannibal;
		float fHorse;
		float fHorseCombat;
		float fHorseTransition;
		float fDragon;
		float fDragonCombat;
		float fDragonTransition;
		float fVampireLord;
		float fWerewolf;
		float fNecroLich;
		float fScripted;
		float fThirdPerson;
	};
	struct NearDistance {
		bool bEnableOverride;
		float fFirstPersonDefault;
		float fPitchThreshold;
		float fFirstPerson;
		float fFirstPersonCombat;
		float fSitting;
		float fFurniture;
		float fCrafting;
		float fKillmove;
		float fRagdoll;
		float fDeath;
		float fCannibal;
		float fHorse;
		float fHorseCombat;
		float fHorseTransition;
		float fDragon;
		float fDragonCombat;
		float fDragonTransition;
		float fVampireLord;
		float fWerewolf;
		float fNecroLich;
		float fScripted;
		float fThirdPerson;
	};
	struct Headbob {
		bool bIdle;
		bool bWalk;
		bool bRun;
		bool bSprint;
		bool bCombat;
		bool bSneak;
		bool bSneakRoll;
		float fRotationIdle;
		float fRotationWalk;
		float fRotationRun;
		float fRotationSprint;
		float fRotationCombat;
		float fRotationSneak;
		float fRotationSneakRoll;
	};
	struct Camera {
		float fFirstPersonPosX;
		float fFirstPersonPosY;
		float fFirstPersonPosZ;
		float fFirstPersonCombatPosX;
		float fFirstPersonCombatPosY;
		float fFirstPersonCombatPosZ;
		float fHorsePosX;
		float fHorsePosY;
		float fHorsePosZ;
		float fHorseCombatPosX;
		float fHorseCombatPosY;
		float fHorseCombatPosZ;
		float fDragonPosX;
		float fDragonPosY;
		float fDragonPosZ;
		float fVampireLordPosX;
		float fVampireLordPosY;
		float fVampireLordPosZ;
		float fWerewolfPosX;
		float fWerewolfPosY;
		float fWerewolfPosZ;
		float fNecroLichPosX;
		float fNecroLichPosY;
		float fNecroLichPosZ;
		float fScriptedPosX;
		float fScriptedPosY;
		float fScriptedPosZ;
	};
}
