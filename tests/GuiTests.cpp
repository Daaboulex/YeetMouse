#include <ImGui/imgui.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "ConfigHelper.h"
#include "DriverBackend.h"
#include "DriverHelper.h"
#include "ImGuiExtensions.h"
#include "Profiles.h"
#include "ProfilesGui.h"

namespace ImGui {
    bool Toggle(const char *label, bool *value) {
        return Checkbox(label, value);
    }
}

namespace {
    void WriteText(const std::filesystem::path &path, const std::string &content) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path);
        assert(out.is_open());
        out << content;
    }

    struct Rect {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        bool valid = false;

        ImVec2 Center() const { return ImVec2((x0 + x1) * 0.5f, (y0 + y1) * 0.5f); }
    };

    struct DaemonGuard {
        pid_t pid = -1;
        explicit DaemonGuard(const std::string &sock) {
            pid = fork();
            assert(pid >= 0);
            if (pid == 0) {
                prctl(PR_SET_PDEATHSIG, SIGTERM);
                execlp(YEETMOUSED_BIN, "yeetmoused", "--socket", sock.c_str(), static_cast<char *>(nullptr));
                _exit(127);
            }
            for (int i = 0; i < 60; i++) {
                struct stat st {};
                if (stat(sock.c_str(), &st) == 0 && S_ISSOCK(st.st_mode))
                    return;
                usleep(50 * 1000);
            }
            assert(false && "yeetmoused failed to create socket");
        }
        ~DaemonGuard() {
            if (pid > 0) {
                kill(pid, SIGTERM);
                int status = 0;
                waitpid(pid, &status, 0);
            }
        }
    };
} // namespace

int main() {
    namespace fs = std::filesystem;
    fs::path scratch = fs::path(SCRATCH_DIR) / "gui_profile_test";
    fs::remove_all(scratch);
    fs::create_directories(scratch / "profiles");

    Profiles::Root = scratch;
    Profiles::DefaultPath = scratch / Profiles::DefaultFile;

    WriteText(Profiles::DefaultPath,
              "sens=0.5\naccel=1\nexponent=0.15\nmidpoint=0\nmotivity=0\npreScale=1\n"
              "accelMode=AccelMode_Power\nuseSmoothing=0\n");
    WriteText(scratch / "profiles" / "alpha.conf",
              "sens=0.6\naccel=1.2\nexponent=0.2\nmidpoint=0\nmotivity=0\n"
              "accelMode=AccelMode_Power\nuseSmoothing=0\n");
    WriteText(scratch / "profiles" / "jump.conf",
              "accelMode=AccelMode_Jump\naccel=2\nexponent=0\nmidpoint=9.75\nsens=0.4\nuseSmoothing=0\n");
    WriteText(scratch / "profiles" / "omega.conf",
              "sens=1\naccelMode=AccelMode_CustomCurve\n"
              "LUT_size=3\nLUT_data=5.0,1.0;20.0,2.0;50.0,2.0;\n"
              "CC_data_aggregate=5.000;1.000;40.000;1.000;1;20.000;2.000;1;50.000;2.000;\n");

    std::string sock = (scratch / "yeet.sock").string();
    std::optional<DaemonGuard> daemon;
    daemon.emplace(sock);
    setenv("YEETMOUSE_SOCKET", sock.c_str(), 1);
    Parameters def_params = Profiles::LoadDefaultFile(Profiles::DefaultPath);
    assert(def_params.SaveAll());
    Profiles::DriverLoad("alpha", Profiles::LoadProfileFile(Profiles::Root, "alpha"));
    Profiles::DriverLoad("jump", Profiles::LoadProfileFile(Profiles::Root, "jump"));
    Profiles::DriverLoad("omega", Profiles::LoadProfileFile(Profiles::Root, "omega"));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.DeltaTime = 1.0f / 60.0f;
    unsigned char *pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsAlpha8(&pixels, &width, &height);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(1)));

    Parameters current;
    int load_calls = 0;
    ProfilesGui::Load load = [&](const Parameters &p) {
        current = p;
        load_calls++;
    };

    ProfilesGui::Start(load);
    assert(ProfilesGui::EditingDefault());
    assert(current.accelMode == AccelMode_Power);

    Rect combo_rect;
    Rect modes_rect;
    auto run_frame = [&](bool click_pos, ImVec2 pos = {}) {
        io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
        io.AddMousePosEvent(pos.x, pos.y);
        io.AddMouseButtonEvent(0, click_pos);
        ImGui::NewFrame();
        ProfilesGui::Frame(current);

        if (ImGui::BeginMainMenuBar()) {
            ProfilesGui::DevicesMenu();
            ProfilesGui::ViewMenu();
            ImGui::EndMainMenuBar();
        }
        ImGui::SetNextWindowPos(ImVec2(0, 30));
        ImGui::SetNextWindowSize(ImVec2(1280, 680));
        ImGui::Begin("YeetMouseTest", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        if (ImGui::BeginChild("Modes", ImVec2(240, 500))) {
            ImVec2 mp = ImGui::GetCursorScreenPos();
            modes_rect = Rect{mp.x, mp.y, mp.x + 220.0f, mp.y + 200.0f, true};
            for (int m = 1; m < AccelMode_Count; m++)
                ProfilesGui::ModeProfiles(static_cast<AccelMode>(m), load);
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (ImGui::BeginChild("Params", ImVec2(400, 500))) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            combo_rect = Rect{p.x, p.y, p.x + 180.0f, p.y + 20.0f, true};
            ProfilesGui::ProfilePicker(current, load);
            ProfilesGui::ModeExtras(current);
            ProfilesGui::RawAccelFeatures(current);
        }
        ImGui::EndChild();
        ProfilesGui::StatusBar("");
        ProfilesGui::Popups(current, load);
        ImGui::End();
        ImGui::Render();
    };

    // Warm up frames.
    run_frame(false);
    run_frame(false);

    // Verify DevicesMenu opens & assigns a profile safely without iterator invalidation.
    auto click_at = [&](ImVec2 pt) {
        run_frame(false, pt);
        run_frame(true, pt);
        run_frame(false, pt);
    };

    // Scan y in the Modes panel until clicking hits jump, omega, and alpha cleanly:
    bool switched_jump = false, switched_omega = false, switched_alpha = false;
    for (float y = modes_rect.y0; y < modes_rect.y0 + 180.0f; y += 4.0f) {
        click_at(ImVec2(modes_rect.x0 + 60.0f, y));
        if (current.accelMode == AccelMode_Jump)
            switched_jump = true;
        else if (current.accelMode == AccelMode_CustomCurve)
            switched_omega = true;
        else if (current.accelMode == AccelMode_Power && std::fabs(current.sens - 0.6f) < 1e-4f)
            switched_alpha = true;
    }
    assert(switched_jump && "Expected clicking ModeProfiles to load jump profile cleanly");
    assert(switched_omega && "Expected clicking ModeProfiles to load omega profile cleanly");
    assert(switched_alpha && "Expected clicking ModeProfiles to load alpha profile cleanly");

    // Also test ProfilePicker dropdown combo (view.names iteration mid-refresh):
    bool switched_via_picker = false;
    if (combo_rect.valid) {
        ImVec2 c = combo_rect.Center();
        for (int idx = 0; idx < 4; idx++) {
            click_at(c);
            click_at(ImVec2(c.x, c.y + 24.0f + idx * 20.0f));
            if (current.accelMode == AccelMode_Jump)
                switched_via_picker = true;
        }
    }
    assert(switched_via_picker && "Expected ProfilePicker combo to switch to jump profile cleanly");
    (void) switched_jump;
    (void) switched_omega;
    (void) switched_alpha;
    (void) switched_via_picker;

    // Verify unified backend detection and immediate SyncEditedState on switch/edit/apply/save/reset:
    assert(Profiles::Backend::Active().GetKind() == Profiles::Backend::Kind::Userspace);
    assert(std::string(Profiles::Backend::Describe().status_label) == "Userspace daemon active");
    assert(ProfilesGui::Applied() && ProfilesGui::Saved());
    assert(ProfilesGui::Live().has_value() && std::fabs(ProfilesGui::Live()->sens - current.sens) < 1e-4f);

    Parameters modified = current;
    modified.sens = 0.75f;
    current = modified;
    usleep(120 * 1000);
    run_frame(false);
    assert(!ProfilesGui::Applied() && !ProfilesGui::Saved());

    ProfilesGui::ApplyEdited(current);
    assert(ProfilesGui::Applied() && !ProfilesGui::Saved());

    ProfilesGui::SaveEdited(current);
    assert(ProfilesGui::Applied() && ProfilesGui::Saved());

    ProfilesGui::ResetEdited(load);
    assert(ProfilesGui::Applied() && ProfilesGui::Saved());

    // Draft preservation on profile switch: no "Unsaved changes" modal, draft restored on return.
    current.sens = 0.85f;
    usleep(120 * 1000);
    run_frame(false);
    assert(!ProfilesGui::Saved());
    std::string before_switch = current.accelMode == AccelMode_Jump ? "jump" : "alpha";
    assert(before_switch == "jump");
    for (float y = modes_rect.y0; y < modes_rect.y0 + 180.0f && current.accelMode != AccelMode_Power; y += 4.0f)
        click_at(ImVec2(modes_rect.x0 + 60.0f, y));
    assert(current.accelMode == AccelMode_Power && "Expected switching away from dirty jump without modal");
    assert(!ImGui::IsPopupOpen("Unsaved changes", ImGuiPopupFlags_AnyPopupId));
    for (float y = modes_rect.y0; y < modes_rect.y0 + 180.0f && current.accelMode != AccelMode_Jump; y += 4.0f)
        click_at(ImVec2(modes_rect.x0 + 60.0f, y));
    assert(current.accelMode == AccelMode_Jump && std::fabs(current.sens - 0.85f) < 1e-4f);
    ProfilesGui::ResetEdited(load);
    assert(ProfilesGui::Saved());

    // Non-blocking toast: Message() never opens a blocking YeetMouse##Message modal.
    ProfilesGui::Message("Imported 1 profile and 0 devices");
    run_frame(false);
    assert(!ImGui::IsPopupOpen("YeetMouse##Message", ImGuiPopupFlags_AnyPopupId));

    // Verify Offline untouched saved file stays clean (Saved() == true) and edited file turns dirty.
    Profiles::Backend::SetSelection(Profiles::Backend::Selection::Userspace);
    setenv("YEETMOUSE_SOCKET", (scratch / "missing.sock").c_str(), 1);
    daemon.reset();
    usleep(1100 * 1000);
    run_frame(false);
    assert(!ProfilesGui::Unavailable().empty());
    assert(ProfilesGui::Saved());
    current.sens = 0.91f;
    usleep(120 * 1000);
    run_frame(false);
    assert(!ProfilesGui::Saved());

    ImGui::DestroyContext();
    fs::remove_all(scratch);
    printf("YeetMouseGuiTests: all headless profile load/switch checks passed (loads=%d)\n", load_calls);
    return 0;
}
