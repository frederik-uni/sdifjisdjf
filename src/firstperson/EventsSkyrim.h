/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * From Improved Camera SE NG (ArranzCNL and contributors), adapted for PhoneVR.
 */

#pragma once

namespace Events {

	using EventResult = RE::BSEventNotifyControl;

	class Observer : public RE::BSTEventSink<RE::MenuOpenCloseEvent>, public RE::BSTEventSink<RE::BSAnimationGraphEvent> {

	public:
		Observer() = default;
		virtual ~Observer() = default;

		Observer(const Observer&) = delete;
		Observer& operator=(const Observer&) = delete;
		Observer(Observer&&) = delete;
		Observer& operator=(Observer&&) = delete;

		static Observer* Get()
		{
			static Observer s_Instance;
			return &s_Instance;
		};

	public:
		static void Register();     // Once, after data load
		static void WatchPlayer();  // After each load; animation events belong to the current model
		bool IsCurrentAnimation(const std::string& animation);
		bool IsPreviousAnimation(const std::string& animation);

		virtual EventResult ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_eventSource) override;
		virtual EventResult ProcessEvent(const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>* a_eventSource) override;

	private:
		std::string m_CurrentAnimation{};
		std::string m_PreviousAnimation{};
		std::mutex m_Lock;  // Animation events arrive on job threads
	};

}
