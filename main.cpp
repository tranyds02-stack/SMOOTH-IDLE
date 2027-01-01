#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <cmath>
#include <fstream>
#include <string>
#include <SKSEMenuFramework.h>

namespace
{
	// Data/SKSE/Plugins/IdleCam.ini, doc lai moi 2 giay
	float threshold = 20.0f;  // dau thap hon bao nhieu thi bat dau ha
	float percent = 100.0f;   // ha bao nhieu % so voi do thap cua dau
	float speed = 5.0f;       // cang lon chuyen cang nhanh

	float minHeight = 50.0f;  // camera khong xuong thap hon muc nay (tinh tu chan)

	bool followUpDown = true;  // true: camera nhun theo dau; false: giu yen mot do cao
	bool followSide = false;   // camera dich theo dau sang trai/phai, truoc/sau
	bool english = false;      // ngon ngu menu: false = tieng Viet
	float sideX = 0.0f;        // do dich ngang hien tai
	float sideY = 0.0f;
	float sidePercent = 100.0f;  // dich ngang bao nhieu % so voi dau
	float groundHeight = 30.0f;  // dau thap hon muc nay thi bam xuong nguc (0 = tat)
	float lastShift = 0.0f;      // de ghi log
	unsigned cameraCalls = 0;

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
			if (key == "MinHeight") minHeight = value;
			if (key == "FollowUpDown") followUpDown = value != 0.0f;
			if (key == "FollowSide") followSide = value != 0.0f;
			if (key == "English") english = value != 0.0f;
			if (key == "SidePercent") sidePercent = value;
			if (key == "GroundHeight") groundHeight = value;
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

	void SaveIni()
	{
		std::ofstream file("Data/SKSE/Plugins/IdleCam.ini", std::ios::trunc);
		file << "Threshold=" << threshold << "\nPercent=" << percent
		     << "\nSpeed=" << speed << "\nMinHeight=" << minHeight
		     << "\nFollowUpDown=" << (followUpDown ? 1 : 0) << "\nFollowSide=" << (followSide ? 1 : 0)
		     << "\nEnglish=" << (english ? 1 : 0)
		     << "\nSidePercent=" << sidePercent << "\nGroundHeight=" << groundHeight << '\n';
	}

	// chu thich khi re chuot vao o vua ve
	void Tip(const char* vi, const char* en)
	{
		if (ImGuiMCP::IsItemHovered()) ImGuiMCP::SetTooltip("%s", english ? en : vi);
	}

	// trang cai dat trong SKSE Menu Framework
	void __stdcall RenderMenu()
	{
		bool changed = ImGuiMCP::Checkbox("English", &english);
		Tip("Đổi menu sang tiếng Anh.",
		    "Switch the menu to English.");
		const auto t = [](const char* vi, const char* en) { return english ? en : vi; };
		changed |= ImGuiMCP::Checkbox(t("Nhún theo đầu lên/xuống", "Follow head up/down"), &followUpDown);
		Tip("Bật: camera đi theo từng cử động đầu.\nTắt: giữ yên độ cao, chỉ đổi khi đầu thay đổi nhiều.",
		    "On: camera follows every head movement.\nOff: holds height until the head moves a lot.");
		changed |= ImGuiMCP::Checkbox(t("Theo đầu trái/phải", "Follow head sideways"), &followSide);
		Tip("Camera dịch sang trái/phải theo đầu khi idle.",
		    "Camera shifts left/right with the head while idle.");
		changed |= ImGuiMCP::SliderFloat(t("Ngưỡng đầu", "Head threshold"), &threshold, 0.0f, 80.0f, "%.0f");
		Tip("Đầu phải thấp xuống hơn mức này thì camera mới hạ.",
		    "The head must drop more than this before the camera lowers.");
		changed |= ImGuiMCP::SliderFloat(t("Mức hạ (%)", "Lowering amount (%)"), &percent, 0.0f, 150.0f, "%.0f");
		Tip("Camera hạ bao nhiêu so với độ thấp của đầu.",
		    "How much the camera lowers compared with the head.");
		changed |= ImGuiMCP::SliderFloat(t("Tốc độ chuyển", "Transition speed"), &speed, 1.0f, 15.0f, "%.1f");
		Tip("Số càng lớn camera chuyển càng nhanh.",
		    "Higher values move the camera faster.");
		changed |= ImGuiMCP::SliderFloat(t("Độ cao tối thiểu", "Minimum height"), &minHeight, 0.0f, 120.0f, "%.0f");
		Tip("Camera không xuống thấp hơn mức này so với chân.\nTăng lên nếu camera chui xuống đất.",
		    "Lowest camera height above the feet.\nRaise it if the camera clips into the ground.");
		changed |= ImGuiMCP::SliderFloat(t("Mức dịch trái/phải (%)", "Sideways amount (%)"), &sidePercent, 0.0f, 200.0f, "%.0f");
		Tip("Camera dịch ngang nhiều hay ít so với đầu.",
		    "How far the camera shifts compared with the head.");
		changed |= ImGuiMCP::SliderFloat(t("Ngưỡng chạm đất", "Ground height"), &groundHeight, 0.0f, 60.0f, "%.0f");
		Tip("Đầu thấp hơn mức này (tính từ chân) thì camera bám theo ngực thay vì đầu. 0 = tắt.",
		    "When the head is lower than this above the feet, follow the chest instead. 0 = off.");
		if (ImGuiMCP::Button(t("Mặc định", "Reset to default"))) {
			threshold = 20.0f;
			percent = 100.0f;
			speed = 5.0f;
			minHeight = 50.0f;
			followUpDown = true;
			followSide = false;
			sidePercent = 100.0f;
			groundHeight = 30.0f;
			changed = true;
		}
		Tip("Trả mọi thông số về ban đầu.",
		    "Restore all default values.");
		if (changed) SaveIni();
	}

	// SmoothCam chi bam theo do cao, nen dich ngang phai lam sau khi camera cap nhat
	struct CameraHook
	{
		static void thunk(RE::PlayerCamera* camera)
		{
			func(camera);
			++cameraCalls;
			lastShift = 0.0f;
			if (std::abs(sideX) < 0.1f && std::abs(sideY) < 0.1f) return;
			const auto root = camera->cameraRoot.get();
			const auto state = camera->currentState.get();
			if (!root || !state || state->id == RE::CameraState::kFirstPerson ||
				state->id == RE::CameraState::kFree) return;
			// cot 0 cua ma tran xoay la huong "ben phai" cua camera
			const float rx = root->world.rotate.entry[0][0];
			const float ry = root->world.rotate.entry[1][0];
			const float shift = (sideX * rx + sideY * ry) * sidePercent / 100.0f;
			lastShift = shift;
			root->local.translate.x += shift * rx;
			root->local.translate.y += shift * ry;
			RE::NiUpdateData data{};
			root->Update(data);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void OnMessage(SKSE::MessagingInterface::Message* message)
	{
		if (message->type == SKSE::MessagingInterface::kPostLoad && SKSEMenuFramework::IsInstalled()) {
			SKSEMenuFramework::SetSection("Idle Camera");
			SKSEMenuFramework::AddSectionItem("Settings", RenderMenu);
			Log("da them menu");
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

			// dau sat dat thi bam xuong nguc; cong 10 khi quay lai de khoi nhap nhay
			static bool onGround = false;
			const float headHeight = head->world.translate.z - root->world.translate.z;
			onGround = headHeight < groundHeight + (onGround ? 10.0f : 0.0f) && groundHeight > 0.0f;
			const auto chest = root->GetObjectByName("NPC Spine2 [Spn2]");
			const auto focus = onGround && chest ? chest : head;

			const float drop = cam->world.translate.z - focus->world.translate.z;
			float goal = (idle && drop > threshold) ? drop * percent / 100.0f : 0.0f;

			// tat "nhun": chi doi do cao khi thay doi lon (vd tu ngoi sang nam)
			static float held = 0.0f;
			if (followUpDown || goal == 0.0f || std::abs(goal - held) > 15.0f) held = goal;
			goal = held;

			// dich ngang theo vi tri dau so voi tam nhan vat
			const bool side = followSide && idle;
			const float k = std::min(1.0f, speed * delta);
			sideX += ((side ? head->world.translate.x - root->world.translate.x : 0.0f) - sideX) * k;
			sideY += ((side ? head->world.translate.y - root->world.translate.y : 0.0f) - sideY) * k;
			current += (goal - current) * std::min(1.0f, speed * delta);

			const float floorZ = std::min(cam->world.translate.z,
				root->world.translate.z + minHeight * root->world.scale);
			const float z = std::max(cam->world.translate.z - current, floorZ);
			const float scale = root->world.scale > 0.0f ? root->world.scale : 1.0f;
			target->local.translate = { 0.0f, 0.0f, (z - root->world.translate.z) / scale };
			target->world.translate = { root->world.translate.x, root->world.translate.y, z };

			if (doLog) {
				Log("drop=" + std::to_string(drop) + " ha=" + std::to_string(current) +
				    " move=" + std::to_string(moved) + " sneak=" + std::to_string(sneak) +
				    " combat=" + std::to_string(combat) + " drawn=" + std::to_string(drawn) + " side=" + std::to_string(lastShift) +
				    " camCalls=" + std::to_string(cameraCalls) + " dau=" + std::to_string(headHeight) +
				    " chamDat=" + std::to_string(onGround));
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
	REL::Relocation<std::uintptr_t> cameraVtbl{ RE::VTABLE_PlayerCamera[0] };
	CameraHook::func = cameraVtbl.write_vfunc(0x2, CameraHook::thunk);
	Log("IdleCam v7 da nap");
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
