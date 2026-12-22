/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "Port.h"

namespace Port {

	struct Flag { std::string_view section, key; bool* value; bool initial; };
	struct Number { std::string_view section, key; float* value; float initial, low, high; };

	static std::string_view Trim(std::string_view text)
	{
		const auto first = text.find_first_not_of(" \t\r");
		if (first == std::string_view::npos)
			return {};
		return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
	}

	// Defaults are upstream's profile, except for headset use: the head stays hidden, animations that
	// throw the view around stay in third person, and the phone's own field of view is kept.
	void Config::Load(std::istream& file)
	{
		const Flag flags[] = {
		{ "General", "bEnableBody", &m_General.bEnableBody, true },
		{ "General", "bEnableBodyConsole", &m_General.bEnableBodyConsole, true },
		{ "General", "bEnableShadows", &m_General.bEnableShadows, true },
		{ "General", "bAdjustPlayerScale", &m_General.bAdjustPlayerScale, true },
		{ "General", "bEnableHead", &m_General.bEnableHead, false },
		{ "General", "bEnableHeadCombat", &m_General.bEnableHeadCombat, false },
		{ "General", "bEnableHeadHorse", &m_General.bEnableHeadHorse, false },
		{ "General", "bEnableHeadDragon", &m_General.bEnableHeadDragon, false },
		{ "General", "bEnableHeadVampireLord", &m_General.bEnableHeadVampireLord, false },
		{ "General", "bEnableHeadWerewolf", &m_General.bEnableHeadWerewolf, false },
		{ "General", "bEnableHeadScripted", &m_General.bEnableHeadScripted, false },
		{ "General", "bEnableThirdPersonArms", &m_General.bEnableThirdPersonArms, false },
		{ "General", "bEnableThirdPersonTorch", &m_General.bEnableThirdPersonTorch, false },
		{ "General", "bEnableThirdPersonTorchBlock", &m_General.bEnableThirdPersonTorchBlock, false },
		{ "General", "bEnableThirdPersonShield", &m_General.bEnableThirdPersonShield, false },
		{ "General", "bEnableThirdPersonShieldBlock", &m_General.bEnableThirdPersonShieldBlock, false },
		{ "General", "bEnableThirdPersonBow", &m_General.bEnableThirdPersonBow, false },
		{ "General", "bEnableThirdPersonBowAim", &m_General.bEnableThirdPersonBowAim, false },
		{ "General", "bEnableThirdPersonCrossbow", &m_General.bEnableThirdPersonCrossbow, false },
		{ "General", "bEnableThirdPersonCrossbowAim", &m_General.bEnableThirdPersonCrossbowAim, false },
		{ "Hide", "b2HWeapon", &m_Hide.b2HWeapon, false },
		{ "Hide", "bBow", &m_Hide.bBow, false },
		{ "Hide", "bQuiver", &m_Hide.bQuiver, false },
		{ "Fixes", "bFirstPersonOverhaul", &m_Fixes.bFirstPersonOverhaul, false },
		{ "Fixes", "bOverrideVanillaArmsOnMovement", &m_Fixes.bOverrideVanillaArmsOnMovement, false },
		{ "Events", "bFirstPerson", &m_Events.bFirstPerson, true },
		{ "Events", "bFirstPersonCombat", &m_Events.bFirstPersonCombat, true },
		{ "Events", "bFurniture", &m_Events.bFurniture, true },
		{ "Events", "bCrafting", &m_Events.bCrafting, true },
		{ "Events", "bKillmove", &m_Events.bKillmove, false },
		{ "Events", "bRagdoll", &m_Events.bRagdoll, false },
		{ "Events", "bDeath", &m_Events.bDeath, false },
		{ "Events", "bCannibal", &m_Events.bCannibal, false },
		{ "Events", "bHorse", &m_Events.bHorse, true },
		{ "Events", "bHorseCombat", &m_Events.bHorseCombat, true },
		{ "Events", "bHorseTransition", &m_Events.bHorseTransition, true },
		{ "Events", "bDragon", &m_Events.bDragon, true },
		{ "Events", "bDragonCombat", &m_Events.bDragonCombat, true },
		{ "Events", "bDragonTransition", &m_Events.bDragonTransition, true },
		{ "Events", "bVampireLord", &m_Events.bVampireLord, true },
		{ "Events", "bWerewolf", &m_Events.bWerewolf, true },
		{ "Events", "bTransform", &m_Events.bTransform, false },
		{ "Events", "bNecroLich", &m_Events.bNecroLich, true },
		{ "Events", "bScripted", &m_Events.bScripted, true },
		{ "Events", "bThirdPerson", &m_Events.bThirdPerson, true },
		{ "FOV", "bEnableOverride", &m_FOV.bEnableOverride, false },
		{ "NearDistance", "bEnableOverride", &m_NearDistance.bEnableOverride, true },
		{ "Headbob", "bIdle", &m_Headbob.bIdle, false },
		{ "Headbob", "bWalk", &m_Headbob.bWalk, false },
		{ "Headbob", "bRun", &m_Headbob.bRun, false },
		{ "Headbob", "bSprint", &m_Headbob.bSprint, false },
		{ "Headbob", "bCombat", &m_Headbob.bCombat, false },
		{ "Headbob", "bSneak", &m_Headbob.bSneak, false },
		{ "Headbob", "bSneakRoll", &m_Headbob.bSneakRoll, false },
		{ "Headset", "bSteadyCamera", &m_Headset.bSteadyCamera, true },
		};
		const Number numbers[] = {
		{ "General", "fBodyHeightOffset", &m_General.fBodyHeightOffset, 0.0f, -50.0f, 50.0f },
		{ "RestrictAngles", "fSitting", &m_RestrictAngles.fSitting, 80.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fSittingMaxLookingUp", &m_RestrictAngles.fSittingMaxLookingUp, 45.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fSittingMaxLookingDown", &m_RestrictAngles.fSittingMaxLookingDown, 70.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fMounted", &m_RestrictAngles.fMounted, 70.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fMountedMaxLookingUp", &m_RestrictAngles.fMountedMaxLookingUp, 60.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fMountedMaxLookingDown", &m_RestrictAngles.fMountedMaxLookingDown, 60.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fFlying", &m_RestrictAngles.fFlying, 70.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fFlyingMaxLookingUp", &m_RestrictAngles.fFlyingMaxLookingUp, 70.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fFlyingMaxLookingDown", &m_RestrictAngles.fFlyingMaxLookingDown, 70.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fVampireLord", &m_RestrictAngles.fVampireLord, 80.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fWerewolf", &m_RestrictAngles.fWerewolf, 80.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fNecroLich", &m_RestrictAngles.fNecroLich, 80.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fScripted", &m_RestrictAngles.fScripted, 65.0f, 0.0f, 180.0f },
		{ "RestrictAngles", "fScriptedPitch", &m_RestrictAngles.fScriptedPitch, 65.0f, 0.0f, 180.0f },
		{ "FOV", "fFirstPerson", &m_FOV.fFirstPerson, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fFirstPersonHands", &m_FOV.fFirstPersonHands, 65.0f, 20.0f, 160.0f },
		{ "FOV", "fFirstPersonCombat", &m_FOV.fFirstPersonCombat, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fFurniture", &m_FOV.fFurniture, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fCrafting", &m_FOV.fCrafting, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fKillmove", &m_FOV.fKillmove, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fRagdoll", &m_FOV.fRagdoll, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fDeath", &m_FOV.fDeath, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fCannibal", &m_FOV.fCannibal, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fHorse", &m_FOV.fHorse, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fHorseCombat", &m_FOV.fHorseCombat, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fHorseTransition", &m_FOV.fHorseTransition, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fDragon", &m_FOV.fDragon, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fDragonCombat", &m_FOV.fDragonCombat, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fDragonTransition", &m_FOV.fDragonTransition, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fVampireLord", &m_FOV.fVampireLord, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fWerewolf", &m_FOV.fWerewolf, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fNecroLich", &m_FOV.fNecroLich, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fScripted", &m_FOV.fScripted, 80.0f, 20.0f, 160.0f },
		{ "FOV", "fThirdPerson", &m_FOV.fThirdPerson, 80.0f, 20.0f, 160.0f },
		{ "NearDistance", "fFirstPersonDefault", &m_NearDistance.fFirstPersonDefault, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fPitchThreshold", &m_NearDistance.fPitchThreshold, -40.0f, -180.0f, 0.0f },
		{ "NearDistance", "fFirstPerson", &m_NearDistance.fFirstPerson, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fFirstPersonCombat", &m_NearDistance.fFirstPersonCombat, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fSitting", &m_NearDistance.fSitting, 10.0f, 1.0f, 50.0f },
		{ "NearDistance", "fFurniture", &m_NearDistance.fFurniture, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fCrafting", &m_NearDistance.fCrafting, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fKillmove", &m_NearDistance.fKillmove, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fRagdoll", &m_NearDistance.fRagdoll, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fDeath", &m_NearDistance.fDeath, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fCannibal", &m_NearDistance.fCannibal, 4.0f, 1.0f, 50.0f },
		{ "NearDistance", "fHorse", &m_NearDistance.fHorse, 13.0f, 1.0f, 50.0f },
		{ "NearDistance", "fHorseCombat", &m_NearDistance.fHorseCombat, 6.0f, 1.0f, 50.0f },
		{ "NearDistance", "fHorseTransition", &m_NearDistance.fHorseTransition, 2.0f, 1.0f, 50.0f },
		{ "NearDistance", "fDragon", &m_NearDistance.fDragon, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fDragonCombat", &m_NearDistance.fDragonCombat, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fDragonTransition", &m_NearDistance.fDragonTransition, 2.0f, 1.0f, 50.0f },
		{ "NearDistance", "fVampireLord", &m_NearDistance.fVampireLord, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fWerewolf", &m_NearDistance.fWerewolf, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fNecroLich", &m_NearDistance.fNecroLich, 15.0f, 1.0f, 50.0f },
		{ "NearDistance", "fScripted", &m_NearDistance.fScripted, 2.0f, 1.0f, 50.0f },
		{ "NearDistance", "fThirdPerson", &m_NearDistance.fThirdPerson, 15.0f, 1.0f, 50.0f },
		{ "Headbob", "fRotationIdle", &m_Headbob.fRotationIdle, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationWalk", &m_Headbob.fRotationWalk, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationRun", &m_Headbob.fRotationRun, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationSprint", &m_Headbob.fRotationSprint, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationCombat", &m_Headbob.fRotationCombat, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationSneak", &m_Headbob.fRotationSneak, 0.0f, 0.0f, 1.0f },
		{ "Headbob", "fRotationSneakRoll", &m_Headbob.fRotationSneakRoll, 0.0f, 0.0f, 1.0f },
		{ "Camera", "fFirstPersonPosX", &m_Camera.fFirstPersonPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fFirstPersonPosY", &m_Camera.fFirstPersonPosY, 8.0f, -200.0f, 200.0f },
		{ "Camera", "fFirstPersonPosZ", &m_Camera.fFirstPersonPosZ, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fFirstPersonCombatPosX", &m_Camera.fFirstPersonCombatPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fFirstPersonCombatPosY", &m_Camera.fFirstPersonCombatPosY, 8.0f, -200.0f, 200.0f },
		{ "Camera", "fFirstPersonCombatPosZ", &m_Camera.fFirstPersonCombatPosZ, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fHorsePosX", &m_Camera.fHorsePosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fHorsePosY", &m_Camera.fHorsePosY, 19.0f, -200.0f, 200.0f },
		{ "Camera", "fHorsePosZ", &m_Camera.fHorsePosZ, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fHorseCombatPosX", &m_Camera.fHorseCombatPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fHorseCombatPosY", &m_Camera.fHorseCombatPosY, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fHorseCombatPosZ", &m_Camera.fHorseCombatPosZ, 8.0f, -200.0f, 200.0f },
		{ "Camera", "fDragonPosX", &m_Camera.fDragonPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fDragonPosY", &m_Camera.fDragonPosY, 19.0f, -200.0f, 200.0f },
		{ "Camera", "fDragonPosZ", &m_Camera.fDragonPosZ, 5.0f, -200.0f, 200.0f },
		{ "Camera", "fVampireLordPosX", &m_Camera.fVampireLordPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fVampireLordPosY", &m_Camera.fVampireLordPosY, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fVampireLordPosZ", &m_Camera.fVampireLordPosZ, 8.0f, -200.0f, 200.0f },
		{ "Camera", "fWerewolfPosX", &m_Camera.fWerewolfPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fWerewolfPosY", &m_Camera.fWerewolfPosY, 8.0f, -200.0f, 200.0f },
		{ "Camera", "fWerewolfPosZ", &m_Camera.fWerewolfPosZ, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fNecroLichPosX", &m_Camera.fNecroLichPosX, 2.0f, -200.0f, 200.0f },
		{ "Camera", "fNecroLichPosY", &m_Camera.fNecroLichPosY, 27.0f, -200.0f, 200.0f },
		{ "Camera", "fNecroLichPosZ", &m_Camera.fNecroLichPosZ, 15.0f, -200.0f, 200.0f },
		{ "Camera", "fScriptedPosX", &m_Camera.fScriptedPosX, 0.0f, -200.0f, 200.0f },
		{ "Camera", "fScriptedPosY", &m_Camera.fScriptedPosY, 13.0f, -200.0f, 200.0f },
		{ "Camera", "fScriptedPosZ", &m_Camera.fScriptedPosZ, 0.0f, -200.0f, 200.0f },
		};
		for (const auto& flag : flags)
			*flag.value = flag.initial;
		for (const auto& number : numbers)
			*number.value = number.initial;

		std::string line, section;
		while (std::getline(file, line))
		{
			const auto text = Trim(line);
			if (text.empty() || text.front() == ';' || text.front() == '#')
				continue;
			if (text.front() == '[')
			{
				const auto end = text.find(']');
				section = end == std::string_view::npos ? std::string{} : std::string(Trim(text.substr(1, end - 1)));
				continue;
			}
			const auto equals = text.find('=');
			if (equals == std::string_view::npos)
				continue;
			const auto key = Trim(text.substr(0, equals));
			const auto value = Trim(text.substr(equals + 1));

			for (const auto& flag : flags)
			{
				if (flag.section == section && flag.key == key && (value == "0" || value == "1"))
					*flag.value = value == "1";
			}
			for (const auto& number : numbers)
			{
				if (number.section != section || number.key != key)
					continue;
				float parsed = 0.0f;
				const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
				if (error == std::errc{} && end == value.data() + value.size() && parsed >= number.low && parsed <= number.high)
					*number.value = parsed;
			}
		}
	}
}
