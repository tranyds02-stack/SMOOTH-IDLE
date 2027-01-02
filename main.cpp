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

	bool followHeight = true;  // false: camera khong len/xuong chut nao
	bool followUpDown = true;  // true: camera nhun theo dau; false: giu yen mot do cao
	bool followSide = true;    // camera dich theo dau sang trai/phai, truoc/sau
	bool english = false;      // ngon ngu menu: false = tieng Viet
	float sideX = 0.0f;        // do dich ngang hien tai
	float sideY = 0.0f;
	float sidePercent = 100.0f;  // dich ngang bao nhieu % so voi dau
	float groundHeight = 30.0f;  // dau thap hon muc nay thi bam xuong nguc (0 = tat)
	float lastShift = 0.0f;      // de ghi log
	unsigned cameraCalls = 0;
	bool gameLoaded = false;     // da load save / game moi
	int cinemaMode = -1;         // -1: tu nhan CINEMACAM, 0: tat, 1: bat
	float heightShift = 0.0f;    // che do CINEMACAM: ha thang camera bay nhieu

	// che do CINEMACAM: no tu dat camera nen plugin phai tu ha, khong nho SmoothCam
	bool Direct()
	{
		return cinemaMode < 0 ? GetModuleHandleA("Cinemacam.dll") != nullptr : cinemaMode != 0;
	}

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
			if (key == "FollowHeight") followHeight = value != 0.0f;
			if (key == "FollowUpDown") followUpDown = value != 0.0f;
			if (key == "FollowSide") followSide = value != 0.0f;
			if (key == "English") english = value != 0.0f;
			if (key == "SidePercent") sidePercent = value;
			if (key == "GroundHeight") groundHeight = value;
			if (key == "CinemacamMode") cinemaMode = static_cast<int>(value);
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
		     << "\nFollowHeight=" << (followHeight ? 1 : 0) << "\nFollowUpDown=" << (followUpDown ? 1 : 0) << "\nFollowSide=" << (followSide ? 1 : 0)
		     << "\nEnglish=" << (english ? 1 : 0)
		     << "\nSidePercent=" << sidePercent << "\nGroundHeight=" << groundHeight
		     << "\nCinemacamMode=" << cinemaMode << '\n';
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
		changed |= ImGuiMCP::Checkbox(t("Camera lên/xuống theo đầu", "Camera height follows head"), &followHeight);
		Tip("Tắt: camera giữ độ cao bình thường, không hạ khi ngồi/nằm.",
		    "Off: camera keeps its normal height, also when sitting or lying.");
		changed |= ImGuiMCP::Checkbox(t("Bám từng cử động lên/xuống", "Track every up/down movement"), &followUpDown);
		Tip("Bật: camera đi theo từng cử động đầu.\nTắt: giữ yên độ cao, chỉ đổi khi đầu thay đổi nhiều.",
		    "On: camera follows every head movement.\nOff: holds height until the head moves a lot.");
		changed |= ImGuiMCP::Checkbox(t("Bám theo đầu 360°", "Follow head 360°"), &followSide);
		Tip("Camera lấy đầu làm tâm khi idle, xoay quanh vẫn hướng theo đầu.",
		    "Camera centres on the head while idle, also while orbiting.");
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
		changed |= ImGuiMCP::SliderFloat(t("Mức bám đầu (%)", "Head follow amount (%)"), &sidePercent, 0.0f, 200.0f, "%.0f");
		Tip("100 = tâm camera đúng ở đầu, 0 = đứng ở giữa người.",
		    "100 = pivot on the head, 0 = pivot on the body centre.");
		changed |= ImGuiMCP::SliderFloat(t("Ngưỡng chạm đất", "Ground height"), &groundHeight, 0.0f, 60.0f, "%.0f");
		Tip("Đầu thấp hơn mức này (tính từ chân) thì camera bám theo ngực thay vì đầu. 0 = tắt.",
		    "When the head is lower than this above the feet, follow the chest instead. 0 = off.");
		bool cinema = Direct();
		if (ImGuiMCP::Checkbox(t("Chế độ CINEMACAM", "CINEMACAM mode"), &cinema)) {
			cinemaMode = cinema ? 1 : 0;
			changed = true;
		}
		Tip("Bật khi dùng camera của CINEMACAM, tắt khi dùng SmoothCam.",
		    "On when CINEMACAM drives the camera, off when SmoothCam does.");
		if (ImGuiMCP::Button(t("Mặc định", "Reset to default"))) {
			threshold = 20.0f;
			percent = 100.0f;
			speed = 5.0f;
			minHeight = 50.0f;
			followHeight = true;
			followUpDown = true;
			followSide = true;
			sidePercent = 100.0f;
			groundHeight = 30.0f;
			cinemaMode = -1;
			changed = true;
		}
		Tip("Trả mọi thông số về ban đầu.",
		    "Restore all default values.");
		if (changed) SaveIni();
	}

	void OnMessage(SKSE::MessagingInterface::Message* message)
	{
		if (message->type == SKSE::MessagingInterface::kPostLoadGame ||
			message->type == SKSE::MessagingInterface::kNewGame) {
			gameLoaded = true;
		}
		if (message->type == SKSE::MessagingInterface::kPostLoad && SKSEMenuFramework::IsInstalled()) {
			SKSEMenuFramework::SetSection("Idle Camera");
			SKSEMenuFramework::AddSectionItem("Settings", RenderMenu);
			Log("da them menu");
		}
	}

	// Boc ben ngoai lenh goi cap nhat camera cua game, nen chay sau ca SmoothCam va
	// CINEMACAM, roi dich camera da dat xong.
	struct CameraHook
	{
		static inline REL::Relocation<void (*)(RE::PlayerCamera*)> original;
		static inline RE::NiPointer<RE::NiNode> movedRoot;
		static inline RE::NiPoint3 base;
		static inline RE::NiPoint3 applied;

		static void thunk(RE::PlayerCamera* camera)
		{
			Undo();  // tra lai phan dich cua khung truoc de khong bi cong don
			original(camera);
			Apply(camera);
		}

		static void Undo()
		{
			if (movedRoot && movedRoot->local.translate.GetSquaredDistance(applied) < 0.0001f) {
				movedRoot->local.translate = base;
				RE::NiUpdateData data{};
				movedRoot->Update(data);
			}
			movedRoot.reset();
		}

		static void Apply(RE::PlayerCamera* camera)
		{
			++cameraCalls;
			lastShift = 0.0f;
			const auto root = camera ? camera->cameraRoot.get() : nullptr;
			const auto state = camera ? camera->currentState.get() : nullptr;
			if (!root || !state) return;
			if (state->id != RE::CameraState::kThirdPerson && state->id != RE::CameraState::kFurniture &&
				state->id != RE::CameraState::kAnimated) return;

			RE::NiPoint3 shift{ sideX * sidePercent / 100.0f, sideY * sidePercent / 100.0f,
				Direct() ? -heightShift : 0.0f };
			if (shift.SqrLength() < 0.01f) return;
			lastShift = shift.Length();

			auto localShift = shift;
			if (root->parent) localShift = root->parent->world.rotate.Transpose() * shift;
			base = root->local.translate;
			applied = base + localShift;
			root->local.translate = applied;
			movedRoot.reset(root);
			RE::NiUpdateData data{};
			root->Update(data);
		}

		// goi sau khi load save, luc SmoothCam / CINEMACAM da gan hook xong
		static void Install()
		{
			static bool done = false;
			if (done) return;
			done = true;
			REL::Relocation<std::uintptr_t> site{ RELOCATION_ID(49852, 50784), 0x1A6 };
			if (*reinterpret_cast<std::uint8_t*>(site.address()) != 0xE8) {
				Log("khong gan duoc hook camera");
				return;
			}
			original = SKSE::GetTrampoline().write_call<5>(site.address(), thunk);
			Log(std::string("da gan hook camera, cinemacam=") + std::to_string(Direct()));
		}
	};

	struct UpdateHook
	{
		static void thunk(RE::PlayerCharacter* player, float delta)
		{
			func(player, delta);
			if (gameLoaded) CameraHook::Install();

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
			float goal = (followHeight && idle && drop > threshold) ? drop * percent / 100.0f : 0.0f;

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
			// CINEMACAM: node giu nguyen do cao, phan ha lam trong CameraHook
			const bool direct = Direct();
			heightShift = direct ? cam->world.translate.z - z : 0.0f;
			const float nodeZ = direct ? cam->world.translate.z : z;
			target->local.translate = { 0.0f, 0.0f, (nodeZ - root->world.translate.z) / scale };
			target->world.translate = { root->world.translate.x, root->world.translate.y, nodeZ };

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
	SKSE::AllocTrampoline(64);
	REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
	UpdateHook::func = vtbl.write_vfunc(0xAD, UpdateHook::thunk);
	Log("IdleCam v10 da nap");
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
