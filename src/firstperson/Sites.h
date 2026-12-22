/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Patch sites from Improved Camera SE NG; 1.7.104 checked against the game's own code.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace firstperson {

	enum : std::size_t
	{
		kSwitchPOV,
		kCamera,
		kFirstPerson,
		kCellGet3D,
		kSmoothAnimation,
		kEffectNode,
		kShaderEffect1,
		kShaderEffect2,
		kForceFirst,
		kForceThird,
		kRagdoll,
		kRagdollTask,
		kRagdollUpwards,
		kRagdollDeath,
		kKillActor,
		kFrustum,
		kNearIndoors,
		kHorse1,
		kHorse2,
		kFade,
		kSites
	};
	inline constexpr const char* siteNames[kSites]{ "SwitchPOV", "Camera", "FirstPerson", "CellGet3D", "SmoothAnimation", "EffectNode", "ShaderEffect1", "ShaderEffect2",
		"ForceFirst", "ForceThird", "Ragdoll", "RagdollTask", "RagdollUpwards", "RagdollDeath", "KillActor", "Frustum", "NearIndoors", "Horse1", "Horse2", "Fade" };

	struct Site {
		std::uint32_t id;  // Address library ID; 0 when this version has no such site
		std::uint32_t offset;
		std::array<std::uint8_t, 3> expected;
		std::uint8_t size;
	};
	struct Table {
		std::array<std::uint16_t, 4> version;
		std::array<Site, kSites> sites;
	};

	inline constexpr std::array<std::uint8_t, 3> call{ 0xE8 };              // call rel32
	inline constexpr std::array<std::uint8_t, 3> virt{ 0xFF };              // call [reg+disp32], register checked below
	inline constexpr std::array<std::uint8_t, 3> load{ 0x48, 0x8B, 0x0D };  // mov rcx, [rip+x]

	constexpr Table table(std::array<std::uint16_t, 4> version, bool ae, std::uint32_t cell, std::uint32_t smooth)
	{
		const auto pick = [ae](std::uint32_t se, std::uint32_t aeValue) { return ae ? aeValue : se; };
		return { version, { {
			{ pick(39401, 40476), pick(0x2AF, 0x294), call, 1 },
			{ pick(49852, 50784), 0x1A6, call, 1 },
			{ pick(39446, 40522), 0xD7, call, 1 },
			{ pick(18683, 19165), cell, virt, 1 },
			{ pick(40937, 41996), smooth, virt, 1 },
			{ pick(33361, 34142), 0x51, virt, 1 },
			{ pick(34111, 34913), 0xE1, call, 1 },
			{ pick(34111, 34913), pick(0x18A, 0x1F5), virt, 1 },
			{ pick(54947, 55564), 0, load, 3 },
			{ pick(54948, 55565), 0, load, 3 },
			{ pick(38858, 39895), pick(0x71, 0x5B), call, 1 },
			{ pick(38858, 39895), pick(0x41, 0x2E), call, 1 },
			{ pick(38858, 39895), pick(0x37D, 0x2C5), call, 1 },
			{ pick(36326, 37316), pick(0x85, 0x76), call, 1 },
			{ pick(39646, 40733), 0xEC, call, 1 },
			{ pick(69273, 70643), 0, {}, 0 },
			{ pick(100407, 107125), 0x14, { 0x0F, 0x85 }, 2 },
			{ pick(36602, 37610), pick(0x77, 0x78), { 0x77 }, 1 },
			{ pick(0, 37611), 0x7F, { 0x77 }, 1 },
			{ pick(49899, 50832), pick(0x431, 0x4DD), { 0xF3, 0x0F, 0x10 }, 3 },
		} } };
	}

	// The same versions as the stereo hooks in GameEventHandler.cpp.
	inline constexpr std::array tables{
		table({ 1, 5, 97, 0 }, false, 0x7C, 0x2EA),
		table({ 1, 6, 1170, 0 }, true, 0x7B, 0x2F4),
		table({ 1, 7, 104, 0 }, true, 0x7A, 0x303),
	};

	inline bool matches(const Site& site, const std::uint8_t* code)
	{
		for (std::size_t i = 0; i < site.size; ++i)
		{
			if (code[i] != site.expected[i])
				return false;
		}
		// call [reg+disp32]: 6 bytes, exactly what the replacement needs
		return site.expected != virt || (code[1] >= 0x90 && code[1] <= 0x97 && code[1] != 0x94);
	}
}
