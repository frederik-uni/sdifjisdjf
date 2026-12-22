/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * From Improved Camera SE NG (ArranzCNL and contributors), adapted for PhoneVR.
 */

#include "EventsSkyrim.h"

#include "Port.h"
#include "ImprovedCameraSE.h"

namespace Events {

	static inline RE::hkbClipGenerator* ClipGeneratorNode(RE::hkbNode* a_node)
	{
		if (a_node && a_node->GetClassType())
		{
			if (strcmp(a_node->GetClassType()->name, "hkbClipGenerator") == 0)
				return skyrim_cast<RE::hkbClipGenerator*>(a_node);
		}
		return nullptr;
	}

	void Observer::Register()
	{
		RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(Observer::Get());
	}

	void Observer::WatchPlayer()
	{
		auto player = RE::PlayerCharacter::GetSingleton();
		if (player)
		{
			player->RemoveAnimationGraphEventSink(Observer::Get());
			player->AddAnimationGraphEventSink(Observer::Get());
		}
	}

	EventResult Observer::ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		if (!a_event)
			return EventResult::kContinue;

		const char* menuName = a_event->menuName.c_str();

		// AnimationGraphEventSink registration. Only reliable way I could think of.
		if (strcmp(menuName, "Fader Menu") == 0 && !a_event->opening)
		{
			WatchPlayer();
		}
		// Fix RaceSex Menu
		if (strcmp(menuName, "RaceSex Menu") == 0 && !a_event->opening)
		{
			// Fix weapon missing if it was drawn
			auto playerState = RE::PlayerCharacter::GetSingleton()->AsActorState();
			if (playerState->IsWeaponDrawn())
				playerState->actorState2.weaponState = RE::WEAPON_STATE::kWantToSheathe;
			// Fix first person body being hidden
			auto camera = RE::PlayerCamera::GetSingleton();
			if (camera->IsInFirstPerson())
			{
				auto firstperson3D = RE::PlayerCharacter::GetSingleton()->Get3D(1);
				if (firstperson3D)
					firstperson3D->GetFlags().reset(RE::NiAVObject::Flag::kHidden);
			}
		}
		// Fix displaying body in console
		if (strcmp(menuName, "Console") == 0)
		{
			auto camera = RE::PlayerCamera::GetSingleton();

			if (camera->IsInFirstPerson())
			{
				auto pluginConfig = Port::GetConfig();
				auto bodyConsole = pluginConfig->General().bEnableBodyConsole;
				auto thirdperson3D = RE::PlayerCharacter::GetSingleton()->Get3D(0);

				if (!thirdperson3D)
					return RE::BSEventNotifyControl::kContinue;

				auto thirdpersonNode = thirdperson3D->AsNode();

				if (a_event->opening && !bodyConsole)
					thirdpersonNode->GetFlags().set(RE::NiAVObject::Flag::kHidden);
				else
					thirdpersonNode->GetFlags().reset(RE::NiAVObject::Flag::kHidden);
			}
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	EventResult Observer::ProcessEvent(const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>*)
	{
		if (!a_event)
			return EventResult::kContinue;

		RE::BSAnimationGraphManagerPtr graphMgr;

		if (a_event->holder->GetAnimationGraphManager(graphMgr) && graphMgr)
		{
			std::int32_t activeGraph = 0;  //graphMgr->GetRuntimeData().activeGraph; // 0 is third person, 1 is first person.

			RE::BShkbAnimationGraphPtr project = graphMgr->graphs[activeGraph];
			auto behaviourGraph = project ? graphMgr->graphs[activeGraph]->behaviorGraph : nullptr;

			if (!behaviourGraph)
				return EventResult::kContinue;

			if (!behaviourGraph->activeNodes)
				return EventResult::kContinue;

			const auto& activeNodes = *behaviourGraph->activeNodes;
			std::int32_t index = 0;

			if (!activeNodes.empty())
			{
				for (const auto& nodeInfo : activeNodes)
				{
					auto nodeClone = nodeInfo.nodeClone;

					if (nodeClone && nodeClone->GetClassType())
					{
						auto clipGenerator = ClipGeneratorNode(nodeClone);

						if (clipGenerator)
						{
							std::string animationFile = clipGenerator->animationName.c_str();
							if (index == 0)
							{
								std::lock_guard guard(m_Lock);
								if (strcmp(m_PreviousAnimation.c_str(), m_CurrentAnimation.c_str()) != 0)
									m_PreviousAnimation = m_CurrentAnimation;

								m_CurrentAnimation = animationFile;
							}
						}
					}
					index++;
				}
			}
		}
		return EventResult::kContinue;
	}

	bool Observer::IsCurrentAnimation(const std::string& animation)
	{
		std::lock_guard guard(m_Lock);
		if (m_CurrentAnimation.find(animation) != std::string::npos)
			return true;

		return false;
	}

	bool Observer::IsPreviousAnimation(const std::string& animation)
	{
		std::lock_guard guard(m_Lock);
		if (m_PreviousAnimation.find(animation) != std::string::npos)
			return true;

		return false;
	}

}
