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

	// Data/SKSE/Plugins/IdleCam.log
	void Log(const std::string& text)
	{
		static bool first = true;
		std::ofstream file("Data/SKSE/Plugins/IdleCam.log", first ? std::ios::trunc : std::ios::app);
		first = false;
		file << text << '\n';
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

			static float logTimer = 0.0f;
			const bool doLog = (logTimer += delta) >= 2.0f;
			if (doLog) logTimer = 0.0f;

			const auto root = player->Get3D(false);
			const auto rootNode = root ? root->AsNode() : nullptr;
			if (!rootNode || delta <= 0.0f) return;
			const auto cam = root->GetObjectByName("Camera3rd [Cam3]");
			const auto head = root->GetObjectByName("NPC Head [Head]");
			if (!cam || !head) {
				if (doLog) Log("khong tim thay xuong Cam3 hoac Head");
				return;
			}

			// node rieng de SmoothCam bam theo, animation khong ghi de duoc
			auto target = root->GetObjectByName("IdleCamTarget");
			if (!target) {
				const auto node = RE::NiNode::Create(0);
				if (!node) return;
				node->name = "IdleCamTarget";
				rootNode->AttachChild(node, true);
				target = node;
				Log("da tao node IdleCamTarget");
			}

			static float current = 0.0f;
			static RE::NiPoint3 lastPos;
			const auto pos = player->GetPosition();
			const float moved = std::hypot(pos.x - lastPos.x, pos.y - lastPos.y) / delta;
			lastPos = pos;

			const bool sneak = player->IsSneaking();
			const bool combat = player->IsInCombat();
			const bool drawn = player->AsActorState()->IsWeaponDrawn();
			const bool idle = moved < 5.0f && !sneak && !combat && !drawn;

			const float drop = cam->world.translate.z - head->world.translate.z;
			const float goal = (idle && drop > threshold) ? drop * percent / 100.0f : 0.0f;
			current += (goal - current) * std::min(1.0f, speed * delta);

			const float z = cam->world.translate.z - current;
			const float scale = root->world.scale > 0.0f ? root->world.scale : 1.0f;
			target->local.translate = { 0.0f, 0.0f, (z - root->world.translate.z) / scale };
			target->world.translate = { root->world.translate.x, root->world.translate.y, z };

			if (doLog) {
				Log("drop=" + std::to_string(drop) + " ha=" + std::to_string(current) +
				    " move=" + std::to_string(moved) + " sneak=" + std::to_string(sneak) +
				    " combat=" + std::to_string(combat) + " drawn=" + std::to_string(drawn));
			}
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	SKSE::Init(skse);
	REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
	UpdateHook::func = vtbl.write_vfunc(0xAD, UpdateHook::thunk);
	Log("IdleCam v2 da nap");
	return true;
}
