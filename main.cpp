#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>

namespace
{
	// Data/SKSE/Plugins/IdleCam.ini, doc lai moi 2 giay
	float threshold = 20.0f;  // dau thap hon bao nhieu thi bat dau ha
	float percent = 100.0f;   // ha bao nhieu % so voi do thap cua dau
	float speed = 5.0f;       // cang lon chuyen cang nhanh

	void LoadIni()
	{
		std::ifstream file("Data/SKSE/Plugins/IdleCam.ini");
		std::string line;
		while (std::getline(file, line)) {
			const auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			const auto key = line.substr(0, eq);
			const float value = std::strtof(line.c_str() + eq + 1, nullptr);
			if (key == "Threshold") threshold = value;
			if (key == "Percent") percent = value;
			if (key == "Speed") speed = value;
		}
	}

	struct UpdateHook
	{
		static void thunk(RE::PlayerCharacter* player, float delta)
		{
			func(player, delta);

			static float timer = 2.0f;
			if ((timer += delta) >= 2.0f) {
				timer = 0.0f;
				LoadIni();
			}

			const auto root = player->Get3D(false);
			if (!root || delta <= 0.0f) return;
			const auto cam = root->GetObjectByName("Camera3rd [Cam3]");
			const auto head = root->GetObjectByName("NPC Head [Head]");
			if (!cam || !head || !cam->parent) return;

			static RE::NiAVObject* lastRoot = nullptr;
			static float rest = 0.0f;
			static float current = 0.0f;
			static RE::NiPoint3 lastPos;
			if (root != lastRoot) {  // doi skeleton / load game
				lastRoot = root;
				rest = cam->local.translate.z;
				current = 0.0f;
				lastPos = player->GetPosition();
			}

			const auto pos = player->GetPosition();
			const float moved = std::hypot(pos.x - lastPos.x, pos.y - lastPos.y) / delta;
			lastPos = pos;

			const bool idle = moved < 5.0f && !player->IsSneaking() && !player->IsInCombat() &&
			                  !player->AsActorState()->IsWeaponDrawn();

			const float scale = cam->parent->world.scale;
			float target = 0.0f;
			if (idle && scale > 0.0f) {
				const float drop = cam->parent->world.translate.z + rest * scale - head->world.translate.z;
				if (drop > threshold) target = drop * percent / 100.0f;
			}

			const float previous = current;
			current += (target - current) * std::min(1.0f, speed * delta);
			if (current < 0.1f && target == 0.0f) current = 0.0f;
			if (current == 0.0f && previous == 0.0f) return;

			cam->local.translate.z = rest - (scale > 0.0f ? current / scale : 0.0f);
			cam->world.translate.z = cam->parent->world.translate.z + cam->local.translate.z * scale;
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	SKSE::Init(skse);
	REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
	UpdateHook::func = vtbl.write_vfunc(0xAD, UpdateHook::thunk);
	return true;
}
