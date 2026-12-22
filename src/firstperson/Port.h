/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Replaces the plugin, menu and profile classes of Improved Camera SE NG.
 */

#pragma once

#include "Settings.h"

// The ported files keep upstream's style; the plugin itself builds with /W4 /WX.
#ifdef _MSC_VER
	#pragma warning(disable: 4100 4189 4244 4245 4305 4389 4456 4457 4458 4459 4702 4706 4996 4505 5054)
#endif

namespace ImprovedCamera {

	class ImprovedCameraSE;
}

namespace Port {

	// Only what matters with a headset; everything else keeps upstream's meaning.
	struct Headset {
		bool bSteadyCamera;  // Follow the body instead of the animated head when turning the camera
	};

	class Config {

	public:
		const Settings::General& General() const { return m_General; }
		const Settings::Hide& Hide() const { return m_Hide; }
		const Settings::Fixes& Fixes() const { return m_Fixes; }
		const Settings::RestrictAngles& RestrictAngles() const { return m_RestrictAngles; }
		const Settings::Events& Events() const { return m_Events; }
		const Settings::FOV& FOV() const { return m_FOV; }
		const Settings::NearDistance& NearDistance() const { return m_NearDistance; }
		const Settings::Headbob& Headbob() const { return m_Headbob; }
		const Settings::Camera& Camera() const { return m_Camera; }
		const Port::Headset& Headset() const { return m_Headset; }

		// Unknown keys are ignored; missing, malformed or out-of-range values keep the default.
		void Load(std::istream& file);

	private:
		Settings::General m_General{};
		Settings::Hide m_Hide{};
		Settings::Fixes m_Fixes{};
		Settings::RestrictAngles m_RestrictAngles{};
		Settings::Events m_Events{};
		Settings::FOV m_FOV{};
		Settings::NearDistance m_NearDistance{};
		Settings::Headbob m_Headbob{};
		Settings::Camera m_Camera{};
		Port::Headset m_Headset{};
	};

	const Config* GetConfig();
	// Degrees the headset looks up (positive) or down on top of the game camera.
	float HeadPitch();
	// Quaternion w, x, y, z in device axes: X right, Y up, Z back. The view direction is -Z.
	inline float PitchOf(const std::array<float, 4>& q)
	{
		return std::asin(std::clamp(2.0f * (q[0] * q[1] - q[2] * q[3]), -1.0f, 1.0f)) * (180.0f / 3.14159265f);
	}
	ImprovedCamera::ImprovedCameraSE* GetCamera();
}
