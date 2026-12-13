#include "ProfilesGui.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>

#include <ImGui/imgui.h>

#include "ConfigHelper.h"
#include "DriverBackend.h"
#include "ImGuiExtensions.h"
#include "Profiles.h"
#include "RawAccel.h"

namespace ProfilesGui {
    namespace {
        using Clock = std::chrono::steady_clock;

        struct View {
            Clock::time_point read;
            std::optional<Profiles::LiveStatus> status;
            std::string problem;
            int problem_code = 0;
            std::vector<std::string> names;
            std::map<std::string, Parameters> files;
            std::map<std::string, std::string> broken;
            std::optional<Parameters> defaults;
            std::string defaults_problem;
            std::optional<Parameters> parameters;
            std::vector<Profiles::DeviceLine> lines;
            std::string lines_problem;
            std::vector<Profiles::ConnectedMouse> touchpads;
        };

        View view;
        bool view_read = false;
        struct Toast {
            std::string text;
            bool error = true;
            Clock::time_point shown;
        };
        std::optional<Toast> toast;
        std::string editing_profile;
        std::map<std::string, Parameters> applied;
        std::map<std::string, Parameters> drafts;
        std::optional<Parameters> last_edited;
        std::optional<Parameters> live;
        std::string live_text;
        unsigned live_version = 0;
        Clock::time_point edited_checked;
        bool edited_applied = false;
        bool edited_saved = false;
        bool edited_dirty = false;
        std::optional<RawAccel::Settings> import_settings;
        bool open_import = false;
        bool open_new_profile = false;
        bool open_device_settings = false;
        bool confirm_delete = false;
        bool show_raw_accel = false;
        bool confirm_overwrite = false;
        std::string hover_hint;
        std::string save_as_problem;
        Profiles::DeviceLine device_settings;
        std::string device_settings_title;
        char profile_name[YEETMOUSE_NAME_LEN] = {};
        char vertical_table[MAX_LUT_TEXT_LEN] = {};

        const ImVec4 Warning = ImVec4(1, 0.45f, 0.45f, 1);
        const ImVec4 Notice = ImVec4(1, 0.75f, 0.3f, 1);
        const ImVec4 Good = ImVec4(0.45f, 0.85f, 0.5f, 1);
        const ImVec4 Muted = ImVec4(0.65f, 0.65f, 0.65f, 1);
        const ImVec4 Accent = ImVec4(0.4f, 0.7f, 1, 1);

        void WrappedTooltip(const std::string &text) {
            if (!text.empty() && ImGui::BeginItemTooltip()) {
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
                ImGui::TextUnformatted(text.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
        }

        void SetMenuHintV(const char *fmt, va_list args) {
            if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort))
                return;
            char buf[512];
            std::vsnprintf(buf, sizeof(buf), fmt, args);
            hover_hint = buf;
        }

        const char *ShortProblem() {
            static std::string text;
            text = Profiles::Backend::ShortProblem(view.problem_code);
            return text.c_str();
        }

        void Refresh(bool force) {
            Clock::time_point now = Clock::now();
            if (view_read && !force && now - view.read < std::chrono::seconds(1))
                return;
            View next;
            next.read = now;
            try {
                next.status = Profiles::DriverStatus();
            } catch (const Profiles::Refused &refused) {
                next.problem = refused.what();
                next.problem_code = refused.code;
            }
            try {
                next.names = Profiles::ProfileNames(Profiles::Root);
            } catch (const Profiles::Refused &refused) {
                next.lines_problem = refused.what();
            }
            for (const std::string &name : next.names) {
                try {
                    next.files.emplace(name, Profiles::LoadProfileFile(Profiles::Root, name));
                } catch (const Profiles::Refused &refused) {
                    next.broken.emplace(name, refused.what());
                }
            }
            try {
                next.defaults = Profiles::LoadDefaultFile(Profiles::DefaultPath);
            } catch (const Profiles::Refused &refused) {
                next.defaults_problem = refused.what();
            }
            try {
                next.lines = Profiles::LoadDevicesFile(Profiles::Root);
            } catch (const Profiles::Refused &refused) {
                next.lines_problem = refused.what();
            }
            try {
                for (const Profiles::ConnectedMouse &mouse : Profiles::ConnectedMice())
                    if (mouse.touchpad)
                        next.touchpads.push_back(mouse);
            } catch (const Profiles::Refused &refused) {
                next.lines_problem = refused.what();
            }
            if (next.status) {
                Parameters params;
                static char lut_data[MAX_LUT_TEXT_LEN];
                if (DriverHelper::ParseAllParameters(params, lut_data))
                    next.parameters = params;
            }
            view = std::move(next);
            view_read = true;
            edited_checked = {};
        }

        std::string TargetName() {
            return EditingDefault() ? "default" : editing_profile;
        }

        const Parameters *SavedFile() {
            if (EditingDefault())
                return view.defaults ? &*view.defaults : nullptr;
            auto found = view.files.find(editing_profile);
            return found != view.files.end() ? &found->second : nullptr;
        }

        bool IsLive(const Parameters &params) {
            if (!view.status)
                return false;
            if (EditingDefault()) {
                Profiles::LiveStatus status = *view.status;
                status.defaultRefused.reset();
                return Profiles::DefaultIsLive(status, params);
            }
            auto found = view.status->profiles.find(editing_profile);
            std::optional<uint64_t> digest = Profiles::ProfileDigest(params, editing_profile);
            return found != view.status->profiles.end() && digest && *digest == found->second;
        }

        std::string Canonical(Parameters params) {
            if (!params.useAnisotropy)
                params.ratioYX = 1;
            return EditingDefault() ? ConfigHelper::ExportPlainText(params, false) : Profiles::WriteProfile(params);
        }

        bool Slider(const char *id, float *value, float min, float max, const char *format, const char *tip,
                    bool logarithmic = false) {
            bool change = ImGui::SliderFloat(id, value, min, max, format,
                                             logarithmic ? ImGuiSliderFlags_Logarithmic : ImGuiSliderFlags_None);
            ImGui::SetItemTooltip("%s", tip);
            return change;
        }

        bool SensCap(const char *id, float *value) {
            return Slider(id, value, 0, 10, "Sens Cap %0.2f", "The curve's own top sensitivity; 0 is off");
        }

        bool VerticalCurve(CurveParameters &curve) {
            struct Field {
                const char *label;
                float min, max;
                bool logarithmic;
            };
            struct Labels {
                Field accel, exponent, midpoint, motivity;
            };
            static const Labels labels[AccelMode_Count] = {
                {},
                {{"Acceleration %0.4f", 0.0001f, 1, true}, {}, {"Output Limit %0.2f", 0.1f, 10, false}, {}},
                {{"Acceleration %0.3f", 0.001f, 50, true},
                 {"Exponent %0.2f", 0.01f, 5, false},
                 {"Output Offset %0.2f", 0, 50, false},
                 {"Output Limit %0.2f", 0.1f, 10, false}},
                {{"Acceleration %0.4f", 0.0001f, 10, true},
                 {"Exponent %0.2f", 1.01f, 10, false},
                 {"Output Limit %0.2f", 0.1f, 10, false},
                 {}},
                {{"Acceleration %0.2f", 0.01f, 10, false}, {}, {"Midpoint %0.2f", 0.1f, 50, false}, {}},
                {{"SyncSpeed %0.2f", 0.01f, 100, true},
                 {"Gamma %0.2f", 0.01f, 20, true},
                 {"Smoothness %0.2f", 0, 20, true},
                 {"Motivity %0.2f", 1.01f, 50, true}},
                {{"Decay Rate %0.3f", 0.001f, 5, false},
                 {"Limit %0.2f", 0.01f, 10, false},
                 {"Midpoint %0.2f", 0, 50, false},
                 {}},
                {{"Acceleration %0.2f", 0, 10, false},
                 {"Smoothness %0.2f", 0, 1, false},
                 {"Midpoint %0.2f", 0.1f, 100, true},
                 {}},
                {},
                {},
            };
            const auto field = [&curve](const char *id, float *value, const Field &f) {
                return Slider(id, value, f.min, f.max, f.label, CurveTip(f.label, curve.accelMode), f.logarithmic);
            };
            bool change = false;
            int mode = curve.accelMode;
            std::string preview = AccelMode2String(curve.accelMode);
            if (ImGui::BeginCombo("##VerticalMode", ("Vertical: " + preview).c_str())) {
                for (int i = AccelMode_Current; i < AccelMode_CustomCurve; i++) {
                    if (ImGui::Selectable(AccelMode2String(static_cast<AccelMode>(i)).c_str(), i == mode)) {
                        curve.accelMode = static_cast<AccelMode>(i);
                        change = true;
                    }
                    ImGui::SetItemTooltip("Use this curve for vertical movement");
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Curve for vertical movement");

            const Labels &label = labels[curve.accelMode];
            if (label.accel.label)
                change |= field("##VerticalAccel", &curve.accel, label.accel);
            if (label.exponent.label)
                change |= field("##VerticalExponent", &curve.exponent, label.exponent);
            bool capped_midpoint = curve.accelMode == AccelMode_Linear || curve.accelMode == AccelMode_Classic;
            if (label.midpoint.label && (!capped_midpoint || curve.useSmoothing))
                change |= field("##VerticalMidpoint", &curve.midpoint, label.midpoint);
            bool capped_motivity = curve.accelMode == AccelMode_Power;
            if (label.motivity.label && (!capped_motivity || curve.useSmoothing))
                change |= field("##VerticalMotivity", &curve.motivity, label.motivity);
            if (curve.accelMode != AccelMode_Current && curve.accelMode != AccelMode_Motivity &&
                curve.accelMode != AccelMode_Lut) {
                change |= ImGui::Toggle("Smoothing / gain", &curve.useSmoothing);
                ImGui::SetItemTooltip("Smooth cap or gain for this curve");
            }
            if (curve.accelMode == AccelMode_Classic)
                change |= Slider("##VerticalInputOffset", &curve.inputOffset, 0, 50, "Input Offset %0.2f",
                                 "Speed below which sensitivity stays 1");
            if ((curve.accelMode == AccelMode_Classic || curve.accelMode == AccelMode_Power) && !curve.useSmoothing)
                change |= SensCap("##VerticalLegacyCap", &curve.legacyCap);
            if (curve.accelMode == AccelMode_Lut) {
                change |= ImGui::Toggle("Values are velocities##Vertical", &curve.lutVelocity);
                ImGui::SetItemTooltip("Values are output speeds, not sensitivities");
                ImGui::InputTextWithHint("##VerticalTable", "x1,y1;x2,y2;x3,y3...", vertical_table,
                                         sizeof(vertical_table), ImGuiInputTextFlags_AutoSelectAll);
                ImGui::SetItemTooltip("Points as speed,value pairs");
                if (ImGui::Button("Use this table", {-1, 0})) {
                    curve.lutSize = static_cast<int>(DriverHelper::ParseUserLutData(
                        vertical_table, curve.lutDataX, curve.lutDataY, std::size(curve.lutDataX)));
                    change = true;
                }
                ImGui::SetItemTooltip("Load the points above");
                ImGui::Text("%d points", curve.lutSize);
            }
            return change;
        }

        Parameters WithDeviceSettings(Parameters curve, const Parameters &device) {
            curve.preScale = device.preScale;
            curve.minTime = device.minTime;
            curve.maxTime = device.maxTime;
            curve.fixedTime = device.fixedTime;
            return curve;
        }

        void SaveText(const std::string &title, const std::string &text) {
            auto path = ConfigHelper::ChooseFile(title, true);
            if (!path)
                return;
            try {
                Profiles::SaveFile(*path, text);
            } catch (const Profiles::Refused &refused) {
                Message(refused.what());
            }
        }

        const Profiles::DeviceLine *FileLine(uint16_t vendor, uint16_t product, const std::string &uniq = "") {
            if (!uniq.empty()) {
                for (const Profiles::DeviceLine &line : view.lines)
                    if (line.uniq == uniq)
                        return &line;
            }
            for (const Profiles::DeviceLine &line : view.lines)
                if (line.vendor == vendor && line.product == product && (uniq.empty() || line.uniq.empty()))
                    return &line;
            return nullptr;
        }

        const Profiles::DeviceLine *FileLineForMouse(const Profiles::LiveMouse &mouse) {
            return FileLine(mouse.vendor, mouse.product, mouse.uniq);
        }

        Parameters DeviceSettingsFor(const std::string &profile) {
            Parameters settings = view.defaults.value_or(Parameters{});
            const Profiles::DeviceLine *chosen = nullptr;
            if (view.status)
                for (const Profiles::LiveMouse &mouse : view.status->mice)
                    if (!chosen && !mouse.claimed && mouse.profile == profile && mouse.line)
                        chosen = FileLine(mouse.line->first, mouse.line->second);
            for (const Profiles::DeviceLine &line : view.lines)
                if (!chosen && line.profile == profile)
                    chosen = &line;
            if (chosen && !chosen->disabled()) {
                settings.preScale = static_cast<float>(chosen->preScale);
                settings.minTime = static_cast<float>(chosen->minTime);
                settings.maxTime = static_cast<float>(chosen->maxTime);
                settings.fixedTime = chosen->fixedTime;
            }
            return settings;
        }

        Parameters Shown(Parameters params) {
            if (!EditingDefault())
                params.preScale = DeviceSettingsFor(editing_profile).preScale;
            return params;
        }

        std::string DefaultRefusalReason() {
            Refresh(true);
            if (view.status && view.status->defaultRefused)
                return "the driver refused it: " + *view.status->defaultRefused;
            return view.status ? Profiles::Backend::Active().WriteFailureDetail("Default config") : view.problem;
        }

        void SyncEditedState(const Parameters &edited) {
            const Parameters *file = SavedFile();
            bool offline = !view.status;
            edited_applied = !offline && IsLive(edited);
            edited_saved = !offline && file && IsLive(*file);
            bool matches_file = file && Canonical(edited) == Canonical(*file);
            if (matches_file)
                drafts.erase(TargetName());
            edited_dirty = !matches_file || (!offline && !edited_saved);

            std::optional<Parameters> found;
            auto cached = applied.find(TargetName());
            if (edited_applied)
                found = edited;
            else if (cached != applied.end() && IsLive(cached->second))
                found = cached->second;
            else if (file && edited_saved)
                found = *file;
            else if (EditingDefault() && view.parameters && IsLive(*view.parameters))
                found = view.parameters;
            std::string text = found ? Canonical(Shown(*found)) : std::string();
            if (text != live_text) {
                live_text = text;
                live = found ? std::optional<Parameters>(Shown(*found)) : std::nullopt;
                live_version++;
            }
            edited_checked = Clock::now();
        }

        void MakeLive(const Parameters &params) {
            if (EditingDefault()) {
                Parameters copy = params;
                if (!copy.SaveAll()) {
                    auto problem = Profiles::Backend::Active().ConsumeProblem();
                    throw Profiles::Refused(problem ? *problem : DefaultRefusalReason());
                }
            } else {
                Profiles::DriverLoad(editing_profile, params);
            }
            applied[TargetName()] = params;
        }

        void SwitchTo(const std::string &target, const Load &load) {
            editing_profile = target;
            Refresh(true);
            const Parameters *file = SavedFile();
            auto draft = drafts.find(TargetName());
            auto cached = applied.find(TargetName());
            Parameters next_edited;
            if (draft != drafts.end())
                next_edited = Shown(draft->second);
            else if (cached != applied.end() && IsLive(cached->second))
                next_edited = Shown(cached->second);
            else if (file)
                next_edited = Shown(*file);
            else if (EditingDefault() && view.parameters)
                next_edited = *view.parameters;
            else
                throw Profiles::Refused(EditingDefault() ? view.defaults_problem
                                                         : "profile \"" + target + "\" cannot be read");
            last_edited = next_edited;
            load(next_edited);
            SyncEditedState(next_edited);
        }

        void RequestSwitch(const std::string &target, const Load &load) {
            if (last_edited) {
                const Parameters *file = SavedFile();
                if (!file || Canonical(*last_edited) != Canonical(*file))
                    drafts[TargetName()] = *last_edited;
                else
                    drafts.erase(TargetName());
            }
            try {
                SwitchTo(target, load);
            } catch (const Profiles::Refused &refused) {
                Message(refused.what());
            }
        }

        void SaveIntoTarget(const Parameters &edited, const std::string &target, const Load &load) {
            try {
                Profiles::SetupLock lock(Profiles::Root);
                std::optional<std::string> refusal =
                    target.empty() ? Profiles::DefaultRefusal(edited) : Profiles::DriverRefusal(edited, target);
                if (refusal)
                    throw Profiles::Refused(*refusal);
                if (target.empty())
                    Profiles::SaveFile(Profiles::DefaultPath, ConfigHelper::ExportPlainText(edited, false));
                else
                    Profiles::SaveProfile(Profiles::Root, target, edited);
                drafts.erase(TargetName());
                drafts.erase(target.empty() ? "default" : target);
                editing_profile = target;
                try {
                    MakeLive(edited);
                } catch (const Profiles::Refused &refused) {
                    Message(std::string("Saved, but the driver did not take it: ") + refused.what());
                }
                SwitchTo(target, load);
            } catch (const Profiles::Refused &refused) {
                Message(std::string("Not saved: ") + refused.what());
            }
        }

        void SaveToOtherItems(const Parameters &edited, const Load &load, bool can_save,
                              const std::string &save_block, bool inline_existing = false) {
            ImGui::BeginDisabled(!can_save);
            if (ImGui::MenuItem("Save as new profile...")) {
                profile_name[0] = '\0';
                save_as_problem.clear();
                confirm_overwrite = false;
                open_new_profile = true;
            }
            ImGui::EndDisabled();
            HoverHint("%s", !can_save && !save_block.empty()
                                ? save_block.c_str()
                                : "Save these settings under a new profile name");
            bool has_other_targets =
                !EditingDefault() || std::any_of(view.names.begin(), view.names.end(),
                                                 [&](const std::string &n) { return n != editing_profile; });
            auto overwrite_items = [&]() {
                if (!EditingDefault()) {
                    if (ImGui::MenuItem("Default"))
                        SaveIntoTarget(edited, "", load);
                    HoverHint("Overwrite Default with the current editor settings");
                }
                for (const std::string &name : view.names) {
                    if (name == editing_profile)
                        continue;
                    if (ImGui::MenuItem(name.c_str()))
                        SaveIntoTarget(edited, name, load);
                    HoverHint("Overwrite \"%s\" with the current editor settings", name.c_str());
                }
            };
            if (inline_existing) {
                ImGui::SeparatorText("Overwrite another");
                if (!has_other_targets) {
                    ImGui::TextDisabled("No other profile exists yet");
                } else {
                    ImGui::BeginDisabled(!can_save);
                    overwrite_items();
                    ImGui::EndDisabled();
                }
                return;
            }
            ImGui::BeginDisabled(!can_save || !has_other_targets);
            if (ImGui::BeginMenu("Save into another")) {
                overwrite_items();
                ImGui::EndMenu();
            }
            ImGui::EndDisabled();
            HoverHint("%s", !can_save && !save_block.empty() ? save_block.c_str()
                            : !has_other_targets
                                ? "No other profile exists yet"
                                : "Save the current editor settings into Default or another profile");
        }

        std::string TargetLabel(const std::string &target) {
            std::string label = target.empty() ? "Default" : target;
            if (!target.empty() && view.broken.count(target))
                label += " (unreadable)";
            if (drafts.count(target.empty() ? "default" : target))
                label += "*";
            std::vector<std::string> users =
                view.status ? Profiles::MiceUsing(*view.status, target) : std::vector<std::string>{};
            for (std::size_t i = 0; i < users.size(); i++)
                label += (i ? ", " : ": ") + users[i];
            return label;
        }

        void ApplyDevices(const std::vector<Profiles::DeviceLine> &lines) {
            try {
                Profiles::DriverApplyDevices(Profiles::Root, lines);
            } catch (const Profiles::Refused &refused) {
                Message(std::string("devices.conf is saved, but the driver did not take it: ") + refused.what());
            }
        }

        void Assign(uint16_t vendor, uint16_t product, const std::string &profile,
                    const std::vector<std::string> &settings, const std::string &uniq = "",
                    const std::string &name = "") {
            if (!view.defaults) {
                Message(view.defaults_problem);
                return;
            }
            try {
                Profiles::SetupLock lock(Profiles::Root);
                ApplyDevices(
                    Profiles::AssignDevice(Profiles::Root, *view.defaults, vendor, product, profile, settings, uniq, name));
            } catch (const Profiles::Refused &refused) {
                Message(refused.what());
            }
            Refresh(true);
        }

        void Forget(uint16_t vendor, uint16_t product, const std::string &uniq = "") {
            try {
                Profiles::SetupLock lock(Profiles::Root);
                ApplyDevices(Profiles::ForgetDevice(Profiles::Root, vendor, product, uniq));
            } catch (const Profiles::Refused &refused) {
                Message(refused.what());
            }
            Refresh(true);
        }

        std::vector<std::string> LineSettings(const Profiles::DeviceLine &line) {
            return {"preScale=" + DriverHelper::FormatDriverNumber(line.preScale),
                    "minTime=" + DriverHelper::FormatDriverNumber(line.minTime),
                    "maxTime=" + DriverHelper::FormatDriverNumber(line.maxTime),
                    std::string("fixedTime=") + (line.fixedTime ? "1" : "0")};
        }

        void AssignConnectedMice(const std::string &profile) {
            if (!view.defaults) {
                Message(view.defaults_problem);
                return;
            }
            if (!view.status)
                return;
            try {
                Profiles::SetupLock lock(Profiles::Root);
                std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
                for (const Profiles::LiveMouse &mouse : view.status->mice) {
                    if (mouse.disabled || mouse.claimed)
                        continue;
                    const Profiles::DeviceLine *own = FileLineForMouse(mouse);
                    lines = Profiles::AssignDevice(
                        Profiles::Root, *view.defaults, mouse.vendor, mouse.product, profile,
                        own && !own->disabled() ? LineSettings(*own) : std::vector<std::string>{}, mouse.uniq,
                        mouse.name);
                }
                ApplyDevices(lines);
            } catch (const Profiles::Refused &refused) {
                Message(refused.what());
            }
            Refresh(true);
        }

        void TouchpadMenu(const Profiles::ConnectedMouse &mouse, const std::string &id) {
            static std::map<std::string, std::pair<bool, std::optional<double>>> known;
            bool open = ImGui::BeginMenu((mouse.name + " (" + id + "): touchpad").c_str());
            HoverHint("Apply a curve to this touchpad via KWin");
            if (!open)
                return;
            if (ImGui::IsWindowAppearing() || !known.count(mouse.event))
                known[mouse.event] = {Profiles::KWinTakesTouchpadCurves(mouse.event),
                                      Profiles::TouchpadResolution(mouse.vendor, mouse.product)};
            const auto &[kwin, resolution] = known[mouse.event];
            if (!kwin) {
                ImGui::TextDisabled("Touchpad curves unsupported by KWin");
                HoverHint("Requires KWin 6.9 or custom acceleration patch (MR 6937)");
            } else {
                if (!resolution) {
                    ImGui::TextDisabled("Touchpad resolution unavailable");
                    HoverHint("Recorded by yeetmouse.service at boot");
                } else {
                    for (const auto &[name, params] : view.files) {
                        if (ImGui::MenuItem((name + " curve").c_str())) {
                            try {
                                Profiles::SetTouchpadCurve(mouse.event,
                                                           Profiles::SampleCurve(params, *resolution));
                            } catch (const Profiles::Refused &refused) {
                                Message(refused.what());
                            }
                        }
                        HoverHint("Apply this profile's curve to the touchpad via KWin");
                    }
                }
                ImGui::Separator();
                for (bool adaptive : {true, false}) {
                    if (ImGui::MenuItem(adaptive ? "KWin adaptive" : "KWin flat")) {
                        try {
                            Profiles::UseKWinTouchpadProfile(mouse.event, adaptive);
                        } catch (const Profiles::Refused &refused) {
                            Message(refused.what());
                        }
                    }
                    HoverHint(adaptive ? "Restore KWin adaptive acceleration"
                                       : "Restore KWin flat (unaccelerated) profile");
                }
            }
            ImGui::EndMenu();
        }
    }

    const char *CurveTip(const char *label, int mode) {
        struct Tip {
            int mode;
            const char *prefix, *tip;
        };
        static const Tip tips[] = {
            {AccelMode_Motivity, "Acceleration", "Peak sensitivity multiplier"},
            {AccelMode_Jump, "Acceleration", "Sensitivity above midpoint"},
            {AccelMode_Natural, "Midpoint", "Speed where rise begins"},
            {AccelMode_Count, "Acceleration", "Curve slope against speed"},
            {AccelMode_Count, "Exponent", "Curve steepness"},
            {AccelMode_Count, "Output Offset", "Baseline sensitivity offset"},
            {AccelMode_Count, "Output Limit", "Upper sensitivity limit"},
            {AccelMode_Count, "Midpoint", "Center speed of transition"},
            {AccelMode_Count, "Motivity", "Upper sensitivity ratio; inverse is the floor"},
            {AccelMode_Count, "SyncSpeed", "Speed where sensitivity equals 1"},
            {AccelMode_Count, "Gamma", "Transition sharpness"},
            {AccelMode_Count, "Smoothness", "Transition width"},
            {AccelMode_Count, "Decay Rate", "How quickly the curve levels off"},
            {AccelMode_Count, "Limit", "Maximum sensitivity multiplier"},
        };
        for (const Tip &t : tips)
            if ((t.mode == AccelMode_Count || t.mode == mode) && std::string(label).rfind(t.prefix, 0) == 0)
                return t.tip;
        return "";
    }

    void Message(const std::string &text) {
        bool info = text.rfind("Imported ", 0) == 0;
        toast = Toast{text, !info, Clock::now()};
    }

    bool EditingDefault() {
        return editing_profile.empty();
    }

    std::string CurrentTarget() {
        return editing_profile.empty() ? "Default" : "\"" + editing_profile + "\"";
    }

    void Start(const Load &load) {
        Refresh(true);
        try {
            SwitchTo(view.status ? Profiles::LaunchTarget(*view.status) : std::string(), load);
        } catch (const Profiles::Refused &refused) {
            Message(refused.what());
            try {
                SwitchTo("", load);
            } catch (const Profiles::Refused &again) {
                Message(again.what());
            }
        }
    }

    void Frame(const Parameters &edited) {
        last_edited = edited;
        hover_hint.clear();
        Refresh(false);
        Clock::time_point now = Clock::now();
        if (now - edited_checked < std::chrono::milliseconds(100))
            return;
        SyncEditedState(edited);
    }

    const std::optional<Parameters> &Live() {
        return live;
    }

    unsigned LiveVersion() {
        return live_version;
    }

    std::string Unavailable() {
        return view.status ? std::string() : view.problem;
    }

    std::optional<std::string> Refusal(const Parameters &edited) {
        static std::string checked;
        static std::optional<std::string> result;
        std::string text = Canonical(edited) + TargetName();
        if (text != checked) {
            checked = text;
            result = EditingDefault() ? Profiles::DefaultRefusal(edited) : Profiles::DriverRefusal(edited, editing_profile);
        }
        return result;
    }

    bool Applied() {
        return edited_applied;
    }

    bool Saved() {
        return !edited_dirty;
    }

    void ApplyEdited(const Parameters &edited) {
        try {
            Profiles::SetupLock lock(Profiles::Root);
            MakeLive(edited);
        } catch (const Profiles::Refused &refused) {
            Message(std::string("Not applied: ") + refused.what());
        }
        Refresh(true);
        SyncEditedState(edited);
    }

    void SaveEdited(const Parameters &edited) {
        try {
            Profiles::SetupLock lock(Profiles::Root);
            if (auto refusal = Refusal(edited))
                throw Profiles::Refused(*refusal);
            if (EditingDefault())
                Profiles::SaveFile(Profiles::DefaultPath, ConfigHelper::ExportPlainText(edited, false));
            else
                Profiles::SaveProfile(Profiles::Root, editing_profile, edited);
            drafts.erase(TargetName());
            try {
                MakeLive(edited);
            } catch (const Profiles::Refused &refused) {
                Message(std::string("Saved, but the driver did not take it: ") + refused.what());
            }
        } catch (const Profiles::Refused &refused) {
            Message(std::string("Not saved: ") + refused.what());
        }
        Refresh(true);
        SyncEditedState(edited);
    }

    void ResetEdited(const Load &load) {
        const Parameters *file = SavedFile();
        if (!file) {
            Message(EditingDefault() ? view.defaults_problem : "this profile's file cannot be read");
            return;
        }
        Parameters saved = *file;
        drafts.erase(TargetName());
        try {
            Profiles::SetupLock lock(Profiles::Root);
            if (!IsLive(saved))
                MakeLive(saved);
        } catch (const Profiles::Refused &refused) {
            Message(std::string("The saved version is back on screen, but the driver did not take it: ") +
                    refused.what());
        }
        Parameters shown = Shown(saved);
        last_edited = shown;
        load(shown);
        Refresh(true);
        SyncEditedState(shown);
    }

    void HoverHint(const char *fmt, ...) {
        va_list args;
        va_start(args, fmt);
        SetMenuHintV(fmt, args);
        va_end(args);
    }

    void OpenSaveMenu() {
        ImGui::OpenPopup("SaveMenu");
    }

    void SaveMenu(const Parameters &edited, const Load &load, float anchor_left_x, float anchor_right_x,
                  float anchor_top_y) {
        float split_w = std::max(160.0f, anchor_right_x - anchor_left_x);
        ImGui::SetNextWindowPos(ImVec2(anchor_right_x, anchor_top_y - 4.0f), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(split_w, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
        bool open = ImGui::BeginPopup("SaveMenu");
        ImGui::PopStyleVar();
        if (!open)
            return;
        SaveToOtherItems(edited, load, true, "", true);
        ImGui::EndPopup();
    }

    void StatusBar(const std::string &edit_problem) {
        ImGui::AlignTextToFramePadding();
        /* The window has no scrollbar, so text that cannot fit is elided
         * instead of clipped: the full sentence stays in the tooltip. */
        auto item = [](const ImVec4 &color, const std::string &text, const std::string &tip) {
            float avail = ImGui::GetContentRegionAvail().x - 24;
            std::string shown = text;

            if (avail > 40 && ImGui::CalcTextSize(text.c_str()).x > avail) {
                std::size_t keep = text.size();

                while (keep > 1 && ImGui::CalcTextSize((text.substr(0, keep) + "…").c_str()).x > avail)
                    keep--;
                shown = text.substr(0, keep) + "…";
            }
            ImGui::TextColored(color, "%s", shown.c_str());
            WrappedTooltip(tip);
            ImGui::SameLine(0, 24);
        };
        if (!hover_hint.empty()) {
            item(Accent, hover_hint, "");
        } else {
            if (!view.status) {
                item(Warning, ShortProblem(), view.problem);
            } else {
                const Profiles::Backend::Info backend = Profiles::Backend::Describe();
                item(Good, backend.status_label, backend.status_tip);
                std::string active_label = "Editing: " + TargetLabel(editing_profile);
                item(Muted, active_label, "Profile open in the editor");
                if (!view.status->claims.empty())
                    item(Notice, "Override: " + view.status->claims.back(),
                         "Forces this profile while the process runs");
                if (view.status->defaultRefused)
                    item(Warning, "Default rejected",
                         *view.status->defaultRefused + "; keeping previous default");
            }
            if (!edit_problem.empty())
                item(Warning, edit_problem, "Fix this before applying or saving");
        }
        ImGui::NewLine();
    }

    void ViewMenu() {
        if (!ImGui::BeginMenu("View"))
            return;
        ImGui::Checkbox("Raw Accel options", &show_raw_accel);
        HoverHint("Show extra Raw Accel timing, smoothing, and cap options");
        ImGui::EndMenu();
    }

    void RawAccelImports(const Load &load) {
        if (ImGui::MenuItem("Raw Accel profile...")) {
            if (auto path = ConfigHelper::ChooseFile("Select a Raw Accel settings.json", false)) {
                try {
                    std::ifstream stream(*path);
                    RawAccel::Settings settings = RawAccel::Read(stream);
                    if (settings.devices.empty() && settings.profiles.size() == 1)
                        load(RawAccel::ToParameters(settings, ""));
                    else {
                        import_settings = settings;
                        open_import = true;
                    }
                } catch (const RawAccel::Refused &refused) {
                    Message(std::string("Import failed: ") + refused.what());
                }
            }
        }
        HoverHint("Load a single Raw Accel profile into the editor");

        if (ImGui::MenuItem("Raw Accel profiles & devices...")) {
            if (auto path = ConfigHelper::ChooseFile("Select a Raw Accel settings.json", false)) {
                try {
                    Profiles::SetupLock lock(Profiles::Root);
                    std::ifstream stream(*path);
                    Profiles::Setup setup = Profiles::FromRawAccel(RawAccel::Read(stream));
                    Profiles::MergeSetup(Profiles::Root, setup);
                    std::string loaded;
                    try {
                        Profiles::DriverLoadMerged(Profiles::Root, setup);
                    } catch (const Profiles::Refused &refused) {
                        loaded = std::string("\nLoaded on disk; backend error: ") + refused.what();
                    }
                    Message("Imported " + std::to_string(setup.profiles.size()) + " profiles and " +
                            std::to_string(setup.devices.size()) + " devices." + loaded);
                } catch (const RawAccel::Refused &refused) {
                    Message(std::string("Import failed: ") + refused.what());
                } catch (const Profiles::Refused &refused) {
                    Message(std::string("Import failed: ") + refused.what());
                }
                Refresh(true);
            }
        }
        HoverHint("Import all profiles and devices from settings.json into /etc/yeetmouse");
    }

    void RawAccelExports(const Parameters &current) {
        if (ImGui::MenuItem("Raw Accel profile...")) {
            try {
                Parameters exported =
                    EditingDefault() ? current : WithDeviceSettings(current, DeviceSettingsFor(editing_profile));
                SaveText("Save Raw Accel settings.json", RawAccel::Write(RawAccel::FromParameters(exported)));
            } catch (const RawAccel::Refused &refused) {
                Message(std::string("Export failed: ") + refused.what());
            }
        }
        HoverHint("Export the active curve as Raw Accel settings.json");

        if (ImGui::MenuItem("Raw Accel profiles & devices...")) {
            try {
                std::vector<std::string> skipped;
                std::string json = RawAccel::Write(Profiles::ToRawAccel(Profiles::ReadSetup("/etc"), skipped));
                SaveText("Save Raw Accel settings.json", json);
                if (!skipped.empty()) {
                    std::string list;
                    for (const std::string &device : skipped)
                        list += "\n" + device;
                    Message("Skipped unsupported devices:" + list);
                }
            } catch (const Profiles::Refused &refused) {
                Message(std::string("Export failed: ") + refused.what());
            }
        }
        HoverHint("Export all saved profiles and device rules to settings.json");
    }

    void DevicesMenu() {
        if (!ImGui::BeginMenu("Devices"))
            return;
        if (!view.status) {
            ImGui::TextDisabled("%s", ShortProblem());
            WrappedTooltip(view.problem);
            ImGui::EndMenu();
            return;
        }
        enum class DeviceActionKind { Assign, Forget };
        struct PendingDeviceAction {
            DeviceActionKind kind;
            uint16_t vendor = 0;
            uint16_t product = 0;
            std::string profile;
            std::vector<std::string> settings;
            std::string uniq;
            std::string name;
        };
        std::optional<PendingDeviceAction> action;

        if (!view.lines_problem.empty())
            ImGui::TextColored(Warning, "%s", view.lines_problem.c_str());
        if (view.status->mice.empty() && view.touchpads.empty())
            ImGui::TextDisabled("No mouse connected");
        for (const Profiles::LiveMouse &mouse : view.status->mice) {
            std::string id = Profiles::DeviceId(mouse.vendor, mouse.product);
            std::string menu_label = mouse.name + " (" + id + ")";
            bool open = ImGui::BeginMenu(menu_label.c_str());
            if (!mouse.uniq.empty())
                HoverHint("Set profile and DPI for this mouse (serial %s)", mouse.uniq.c_str());
            else
                HoverHint("Set profile and DPI for this mouse");
            if (!open)
                continue;
            const Profiles::DeviceLine *own = FileLineForMouse(mouse);
            const Profiles::DeviceLine *shared =
                mouse.receiver ? FileLine(mouse.receiver->first, mouse.receiver->second) : nullptr;
            std::string current = own ? own->profile : "";
            if (own && (own->vendor != mouse.vendor || own->product != mouse.product)) {
                ImGui::TextDisabled("Matched by serial %s (%s)", mouse.uniq.c_str(),
                                    Profiles::DeviceId(own->vendor, own->product).c_str());
                ImGui::Separator();
            }
            std::string fallback =
                shared ? "Receiver " + Profiles::DeviceId(mouse.receiver->first, mouse.receiver->second) + ": " +
                             shared->profile
                       : std::string("Default");
            if (ImGui::MenuItem(fallback.c_str(), nullptr, current.empty()) && own)
                action = PendingDeviceAction{DeviceActionKind::Forget, mouse.vendor, mouse.product, {}, {},
                                             mouse.uniq, mouse.name};
            HoverHint(shared ? "Inherit the receiver's profile and DPI" : "Use Default config");
            for (const auto &[name, params] : view.files) {
                if (ImGui::MenuItem(name.c_str(), nullptr, current == name))
                    action = PendingDeviceAction{
                        DeviceActionKind::Assign, mouse.vendor, mouse.product, name,
                        own && !own->disabled() ? LineSettings(*own) : std::vector<std::string>{}, mouse.uniq,
                        mouse.name};
                HoverHint("Assign %s to this mouse", name.c_str());
            }
            if (ImGui::MenuItem("Disabled", nullptr, current == Profiles::Disabled))
                action = PendingDeviceAction{
                    DeviceActionKind::Assign, mouse.vendor, mouse.product, Profiles::Disabled, {}, mouse.uniq,
                    mouse.name};
            HoverHint("Pass raw input through without acceleration");
            ImGui::Separator();
            if (!own && shared && !shared->disabled()) {
                if (ImGui::MenuItem("Split from receiver"))
                    action = PendingDeviceAction{
                        DeviceActionKind::Assign, mouse.vendor, mouse.product, shared->profile, LineSettings(*shared),
                        mouse.uniq, mouse.name};
                HoverHint("Give this mouse its own devices.conf entry");
            }
            const Profiles::DeviceLine *timed = own ? own : shared;
            ImGui::BeginDisabled(!timed || timed->disabled());
            if (ImGui::MenuItem(show_raw_accel ? "DPI & timing..." : "DPI...")) {
                device_settings = *timed;
                device_settings_title = own ? (mouse.name + " (" + id + ")")
                                            : "Receiver " + Profiles::DeviceId(timed->vendor, timed->product) +
                                                  " (shared)";
                open_device_settings = true;
            }
            ImGui::EndDisabled();
            HoverHint(show_raw_accel ? "Configure DPI scaling and poll timing" : "Configure DPI scaling");
            ImGui::EndMenu();
        }
        for (const Profiles::ConnectedMouse &mouse : view.touchpads)
            TouchpadMenu(mouse, Profiles::DeviceId(mouse.vendor, mouse.product));

        bool header = false;
        for (const Profiles::DeviceLine &line : view.lines) {
            std::pair<uint16_t, uint16_t> id{line.vendor, line.product};
            if (std::any_of(view.status->mice.begin(), view.status->mice.end(), [&](const Profiles::LiveMouse &mouse) {
                    if (!line.uniq.empty() && mouse.uniq == line.uniq)
                        return true;
                    return std::pair<uint16_t, uint16_t>{mouse.vendor, mouse.product} == id || mouse.receiver == id;
                }))
                continue;
            if (!header) {
                ImGui::SeparatorText("Not connected");
                header = true;
            }
            std::string id_str = Profiles::DeviceId(line.vendor, line.product);
            std::string label = (line.name.empty() ? id_str : line.name + " (" + id_str + ")") + ": " + line.profile;
            bool open = ImGui::BeginMenu(label.c_str());
            if (!line.uniq.empty())
                HoverHint("Disconnected device saved in devices.conf (serial %s)", line.uniq.c_str());
            else
                HoverHint("Disconnected device saved in devices.conf");
            if (open) {
                if (ImGui::MenuItem("Forget"))
                    action = PendingDeviceAction{DeviceActionKind::Forget, line.vendor, line.product, {}, {}, line.uniq,
                                                 line.name};
                HoverHint("Remove this entry from devices.conf");
                ImGui::EndMenu();
            }
        }
        ImGui::EndMenu();

        if (action) {
            if (action->kind == DeviceActionKind::Forget)
                Forget(action->vendor, action->product, action->uniq);
            else
                Assign(action->vendor, action->product, action->profile, action->settings, action->uniq, action->name);
        }
    }

    void ProfilePicker(const Parameters &current, const Load &load, bool can_save, const std::string &save_block) {
        std::string preview = EditingDefault() ? "Default" : editing_profile;
        if (!EditingDefault() && view.broken.count(editing_profile))
            preview += " (unreadable)";
        std::optional<std::string> switch_target;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##Profile", preview.c_str())) {
            if (ImGui::Selectable(TargetLabel("").c_str(), EditingDefault()) && !EditingDefault())
                switch_target = "";
            HoverHint("Edit fallback Default config");
            for (const std::string &name : view.names) {
                if (ImGui::Selectable(TargetLabel(name).c_str(), name == editing_profile) && name != editing_profile)
                    switch_target = name;
                HoverHint("Edit profile \"%s\"", name.c_str());
            }
            ImGui::EndCombo();
        }
        HoverHint("Select Default or a saved profile to edit");

        const float row_x = ImGui::GetCursorPosX();
        const float row_w = ImGui::GetContentRegionAvail().x;
        const float manage_width = ImGui::CalcTextSize("Actions").x + ImGui::GetStyle().FramePadding.x * 2 + 8;
        bool loaded = EditingDefault() || (view.status && view.status->profiles.count(editing_profile));
        const char *state = !view.status    ? (edited_dirty ? "Offline · edited" : "Offline")
                            : !loaded       ? (edited_dirty ? "Not loaded · edited" : "Not loaded")
                            : !edited_applied ? "Edited"
                            : edited_dirty  ? "Applied in memory"
                                            : "Saved";
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(edited_dirty ? Notice : Muted, "%s", state);
        ImGui::SameLine();
        const float action_x = row_x + row_w - manage_width;
        if (action_x > ImGui::GetCursorPosX())
            ImGui::SetCursorPosX(action_x);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        if (ImGui::Button("Actions", {manage_width, 0})) {
            confirm_delete = false;
            ImGui::OpenPopup("ProfileActions");
        }
        ImGui::PopStyleVar();
        HoverHint("Save as new, save into another profile, or delete");
        if (ImGui::BeginPopup("ProfileActions")) {
            SaveToOtherItems(current, load, can_save, save_block);
            if (!EditingDefault()) {
                ImGui::Separator();
                if (!confirm_delete) {
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.65f, 0.20f, 0.20f, 0.85f));
                    if (ImGui::Selectable("Delete profile...", false, ImGuiSelectableFlags_NoAutoClosePopups))
                        confirm_delete = true;
                    ImGui::PopStyleColor();
                    HoverHint("Delete \"%s\" from backend and disk", editing_profile.c_str());
                } else {
                    ImGui::TextColored(Warning, "Delete \"%s\"?", editing_profile.c_str());
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.16f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.76f, 0.22f, 0.22f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.84f, 0.26f, 0.26f, 1.0f));
                    if (ImGui::Button("Delete", {96, 0})) {
                        try {
                            Profiles::SetupLock lock(Profiles::Root);
                            std::vector<std::string> users =
                                Profiles::ProfileUsers(Profiles::LoadDevicesFile(Profiles::Root), editing_profile);
                            if (!users.empty())
                                throw Profiles::Refused(users.front() + " uses " + editing_profile +
                                                        "; give it another profile in the Devices menu first");
                            try {
                                Profiles::DriverDrop(editing_profile);
                            } catch (const Profiles::Refused &refused) {
                                if (refused.code != ENOENT)
                                    throw;
                            }
                            Profiles::RemoveProfileFile(Profiles::Root, editing_profile);
                            applied.erase(editing_profile);
                            drafts.erase(editing_profile);
                            SwitchTo("", load);
                        } catch (const Profiles::Refused &refused) {
                            Message(refused.what());
                        }
                        confirm_delete = false;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::PopStyleColor(3);
                    HoverHint("Remove the profile from the driver and disk");
                    ImGui::SameLine();
                    if (ImGui::Button("Cancel", {96, 0}))
                        confirm_delete = false;
                    HoverHint("Keep the profile");
                }
            }
            ImGui::EndPopup();
        } else {
            confirm_delete = false;
        }
        if (switch_target)
            RequestSwitch(*switch_target, load);

        if (view.status && !EditingDefault()) {
                std::size_t active_mice = 0;
                std::size_t matching_mice = 0;
                std::set<std::string> used_profiles;
                std::string mouse_list;
                for (const Profiles::LiveMouse &mouse : view.status->mice) {
                    if (mouse.disabled || mouse.claimed)
                        continue;
                    active_mice++;
                    std::string used = mouse.profile.empty() ? "Default" : mouse.profile;
                    used_profiles.insert(used);
                    if (mouse.profile == editing_profile)
                        matching_mice++;
                    if (!mouse_list.empty())
                        mouse_list += '\n';
                    mouse_list += mouse.name + ": " + used;
                }
                if (active_mice > 0 && matching_mice == active_mice) {
                    ImGui::TextColored(Good, "Active on connected mice");
                    WrappedTooltip(mouse_list);
                } else if (active_mice == 0) {
                    ImGui::TextDisabled("No active mice");
                    ImGui::SetItemTooltip("Assign mice in Devices once connected");
                } else {
                    std::string active_text =
                        matching_mice > 0
                            ? std::to_string(matching_mice) + "/" + std::to_string(active_mice) + " mice active"
                        : used_profiles.size() == 1 ? "Mice use: " + *used_profiles.begin()
                                                    : "Mice use mixed profiles";
                    ImGui::TextColored(Notice, "%s", active_text.c_str());
                    WrappedTooltip(mouse_list);
                    std::string assign_label = active_mice == 1
                                                   ? "Use for this mouse"
                                                   : "Use for all (" + std::to_string(active_mice) + ") mice";
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.36f, 0.56f, 0.65f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.48f, 0.78f, 0.85f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.18f, 0.54f, 0.90f, 1.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                    if (ImGui::Button(assign_label.c_str(), {-1, 0}))
                        AssignConnectedMice(editing_profile);
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(3);
                    ImGui::SetItemTooltip("Assign connected mice to \"%s\" in devices.conf",
                                          editing_profile.c_str());
                }
        }
    }

    void ModeProfiles(AccelMode mode, const Load &load) {
        bool listed = false;
        std::optional<std::string> switch_target;
        std::set<std::string> active_profiles;
        if (view.status) {
            for (const Profiles::LiveMouse &mouse : view.status->mice) {
                if (!mouse.disabled && !mouse.claimed && !mouse.profile.empty())
                    active_profiles.insert(mouse.profile);
            }
        }
        for (const auto &[name, params] : view.files) {
            if (params.accelMode != mode)
                continue;
            listed = true;
            bool editing = name == editing_profile;
            bool active = active_profiles.count(name) > 0;
            ImGui::Indent(14);
            ImGui::PushStyleColor(ImGuiCol_Text, active ? Good : Muted);
            ImGui::Bullet();
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, editing ? Accent : active ? ImVec4(0.92f, 0.94f, 0.96f, 1) : Muted);
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1, 1, 1, 0.06f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1, 1, 1, 0.1f));
            if (ImGui::Selectable(name.c_str(), editing) && !editing)
                switch_target = name;
            ImGui::PopStyleColor(4);
            ImGui::SetItemTooltip("%s", editing ? (active ? "Open in editor · active on mice" : "Open in editor")
                                                : (active ? "Click to edit · active on mice" : "Click to edit"));
            ImGui::Unindent(14);
        }
        if (listed)
            ImGui::Dummy(ImVec2(0, 4));
        if (switch_target)
            RequestSwitch(*switch_target, load);
    }

    bool ModeExtras(Parameters &params) {
        if (!show_raw_accel)
            return false;
        bool change = false;
        switch (params.accelMode) {
            case AccelMode_Classic:
                change |= Slider("##InputOffset_Param", &params.inputOffset, 0, 50, "Input Offset %0.2f",
                                 "Speed below which sensitivity stays 1");
                if (!params.useSmoothing)
                    change |= SensCap("##LegacyCap_Param", &params.legacyCap);
                break;
            case AccelMode_Power:
                if (!params.useSmoothing)
                    change |= SensCap("##LegacyCap_Param", &params.legacyCap);
                break;
            case AccelMode_Lut:
            case AccelMode_CustomCurve:
                change |= ImGui::Toggle("Values are velocities", &params.lutVelocity);
                ImGui::SetItemTooltip("Values are output speeds, not sensitivities");
                break;
            default:
                break;
        }
        return change;
    }

    bool RawAccelFeatures(Parameters &params) {
        if (!show_raw_accel)
            return false;
        bool change = false;

        ImGui::SeparatorText("Raw Accel");
        if (EditingDefault()) {
            change |= Slider("##MinTime", &params.minTime, 0, 10, "Min Time %0.4f ms", "Lower bound on time between packets");
            change |= Slider("##MaxTime", &params.maxTime, 1, 1000, "Max Time %0.1f ms", "Upper bound on time between packets",
                             true);
            change |= ImGui::Toggle("Fixed time", &params.fixedTime);
            ImGui::SetItemTooltip("Use Min Time for every packet instead of measured interval");
        }
        change |= ImGui::Toggle("Truncate carry", &params.truncateCarry);
        ImGui::SetItemTooltip("Truncate sub-pixel remainders instead of rounding");
        change |= ImGui::Toggle("Clock on any report", &params.clockOnAnyReport);
        ImGui::SetItemTooltip("Reset packet timer on clicks and wheel events too");
        change |= ImGui::Toggle("Exact math", &params.exactMath);
        ImGui::SetItemTooltip("Use slower high-precision power and square root");

        ImGui::SeparatorText("Speed");
        change |= Slider("##LpNorm", &params.lpNorm, 1, 64, "Lp Norm %0.2f", "Axis norm for speed magnitude (2 = Euclidean)",
                         true);
        change |= Slider("##DomainX", &params.domainX, 0.01f, 10, "Domain X %0.2f", "Horizontal input speed scale",
                         true);
        change |= Slider("##DomainY", &params.domainY, 0.01f, 10, "Domain Y %0.2f", "Vertical input speed scale",
                         true);
        change |= Slider("##RangeX", &params.rangeX, 0, 10, "Range X %0.2f", "Horizontal acceleration scale");
        change |= Slider("##RangeY", &params.rangeY, 0, 10, "Range Y %0.2f", "Vertical acceleration scale");

        ImGui::SeparatorText("Smoothing half-life");
        change |= Slider("##InputHalfLife", &params.inputSmoothHalfLife, 0, 1000, "Input %0.2f ms",
                         "EMA half-life on input speed (0 disables)", true);
        change |= Slider("##ScaleHalfLife", &params.scaleSmoothHalfLife, 0, 1000, "Scale %0.2f ms",
                         "EMA half-life on output gain (0 disables)", true);
        change |= Slider("##OutputHalfLife", &params.outputSmoothHalfLife, 0, 1000, "Output %0.2f ms",
                         "EMA half-life on output speed (0 disables)", true);

        ImGui::SeparatorText("Snapping & limits");
        change |= Slider("##AxisSnap", &params.axisSnap, 0, 45, "Axis Snap %0.1f deg", "Snap near-axis movement onto X/Y");
        change |= Slider("##SpeedClamp", &params.speedClamp, 0, 1000, "Speed Cap %0.1f",
                         "Clamp output above this speed (0 disables)", true);
        change |= Slider("##RatioLR", &params.ratioLR, 0.01f, 10, "Left/Right %0.2f", "Sensitivity multiplier when moving left",
                         true);
        change |= Slider("##RatioUD", &params.ratioUD, 0.01f, 10, "Up/Down %0.2f", "Sensitivity multiplier when moving up", true);

        ImGui::SeparatorText("By component");
        change |= ImGui::Toggle("Separate Y curve", &params.byComponent);
        ImGui::SetItemTooltip("Compute X and Y curves independently");
        if (params.byComponent)
            change |= VerticalCurve(params.yCurve);
        return change;
    }

    namespace {
        bool BeginStyledDialog(const char *title, float min_width = 360.0f) {
            ImVec2 center = ImGui::GetMainViewport()->GetCenter();
            ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSizeConstraints(ImVec2(min_width, 0.0f), ImVec2(min_width + 180.0f, FLT_MAX));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 10.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));
            bool open = ImGui::BeginPopupModal(
                title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
            if (!open)
                ImGui::PopStyleVar(3);
            return open;
        }

        void EndStyledDialog() {
            ImGui::PopStyleVar(3);
            ImGui::EndPopup();
        }

        void RenderToast() {
            if (!toast)
                return;
            double age = std::chrono::duration<double>(Clock::now() - toast->shown).count();
            double ttl = toast->error ? 10.0 : 5.0;
            if (age > ttl) {
                toast.reset();
                return;
            }
            const ImGuiViewport *vp = ImGui::GetMainViewport();
            float max_w = std::min(440.0f, std::max(260.0f, vp->WorkSize.x * 0.42f));
            ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - 16.0f, vp->WorkPos.y + 34.0f),
                                    ImGuiCond_Always, ImVec2(1.0f, 0.0f));
            ImGui::SetNextWindowSizeConstraints(ImVec2(240.0f, 0.0f), ImVec2(max_w, 220.0f));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.11f, 0.12f, 0.15f, 0.96f));
            ImGui::PushStyleColor(ImGuiCol_Border, toast->error ? Warning : Good);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 10.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;
            if (ImGui::Begin("##YeetMouseToast", nullptr, flags)) {
                if (ImGui::IsWindowHovered())
                    toast->shown = Clock::now();
                ImGui::PushTextWrapPos(max_w - 58.0f);
                ImGui::TextColored(toast->error ? Notice : Good, "%s", toast->error ? "Notice" : "Done");
                ImGui::SameLine(0, 10);
                ImGui::TextUnformatted(toast->text.c_str());
                ImGui::PopTextWrapPos();
                ImGui::SameLine(0, 12);
                if (ImGui::SmallButton("x"))
                    toast.reset();
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
        }
    } // namespace

    void Popups(const Parameters &current, const Load &load) {
        if (open_import) {
            ImGui::OpenPopup("Raw Accel import");
            open_import = false;
        }
        if (BeginStyledDialog("Raw Accel import", 380.0f)) {
            ImGui::TextDisabled("Select which device profile to import:");
            std::optional<std::string> chosen;
            if (import_settings && !import_settings->profiles.empty()) {
                if (ImGui::Selectable(("Unlisted mice: " + import_settings->profiles.front().name).c_str()))
                    chosen = "";
                ImGui::SetItemTooltip("Load the profile for mice the file does not list");
                for (const RawAccel::Device &device : import_settings->devices) {
                    if (ImGui::Selectable((device.name + " (" + device.id + "): " +
                                           (device.profile.empty() ? import_settings->profiles.front().name
                                                                   : device.profile)).c_str()))
                        chosen = device.id;
                    ImGui::SetItemTooltip("Load this mouse's profile and DPI into the editor");
                }
            }
            if (chosen) {
                try {
                    load(RawAccel::ToParameters(*import_settings, *chosen));
                } catch (const RawAccel::Refused &refused) {
                    Message(std::string("Not imported: ") + refused.what());
                }
                import_settings.reset();
                ImGui::CloseCurrentPopup();
            }
            ImGui::Spacing();
            if (ImGui::Button("Cancel", {110, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                import_settings.reset();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemTooltip("Close without importing");
            EndStyledDialog();
        }

        if (open_new_profile) {
            ImGui::OpenPopup("Save as new profile");
            open_new_profile = false;
        }
        if (BeginStyledDialog("Save as new profile", 360.0f)) {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-1.0f);
            bool submit = ImGui::InputTextWithHint("##ProfileName", "power, jump.v2, ...", profile_name,
                                                   sizeof(profile_name), ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::IsItemEdited()) {
                confirm_overwrite = false;
                save_as_problem.clear();
            }
            ImGui::SetItemTooltip("Name of the new profile");
            if (!save_as_problem.empty())
                ImGui::TextColored(Warning, "%s", save_as_problem.c_str());
            if (confirm_overwrite)
                ImGui::TextWrapped("\"%s\" already exists. Save again to overwrite it.", profile_name);
            ImGui::Spacing();
            if (ImGui::Button(confirm_overwrite ? "Overwrite" : "Save", {120, 0}) || submit) {
                std::string name = profile_name;
                bool exists = std::find(view.names.begin(), view.names.end(), name) != view.names.end();
                if (!yeetmouse_name_valid(name.c_str()) || name == Profiles::Disabled) {
                    save_as_problem = "Letters, digits, '.', '_' or '-', starting with a letter or digit, at most 31";
                } else if (exists && !confirm_overwrite) {
                    confirm_overwrite = true;
                } else {
                    try {
                        Profiles::SetupLock lock(Profiles::Root);
                        if (auto refusal = Profiles::DriverRefusal(current, name))
                            throw Profiles::Refused(*refusal);
                        Profiles::SaveProfile(Profiles::Root, name, current);
                        Profiles::DriverLoad(name, current);
                        applied[name] = current;
                        drafts.erase(TargetName());
                        drafts.erase(name);
                        SwitchTo(name, load);
                        ImGui::CloseCurrentPopup();
                    } catch (const Profiles::Refused &refused) {
                        save_as_problem = refused.what();
                    }
                }
            }
            ImGui::SetItemTooltip("Save the editor's settings under this name");
            ImGui::SameLine();
            if (ImGui::Button("Cancel", {120, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
                ImGui::CloseCurrentPopup();
            ImGui::SetItemTooltip("Close without saving");
            EndStyledDialog();
        }

        if (open_device_settings) {
            ImGui::OpenPopup("###DeviceSettings");
            open_device_settings = false;
        }
        if (BeginStyledDialog(show_raw_accel ? "DPI and timing###DeviceSettings" : "DPI###DeviceSettings", 360.0f)) {
            ImGui::Text("%s", device_settings_title.c_str());
            ImGui::Spacing();
            ImGui::InputDouble("Pre-Scale", &device_settings.preScale, 0.01, 0.1, "%.4f");
            ImGui::SetItemTooltip("1000 divided by the mouse's DPI");
            if (show_raw_accel) {
                ImGui::InputDouble("Min Time (ms)", &device_settings.minTime, 0.01, 0.1, "%.4f");
                ImGui::SetItemTooltip("Shortest time counted between reports");
                ImGui::InputDouble("Max Time (ms)", &device_settings.maxTime, 1, 10, "%.1f");
                ImGui::SetItemTooltip("Longest time counted between reports");
                ImGui::Toggle("Fixed time", &device_settings.fixedTime);
                ImGui::SetItemTooltip("Count every report as Min Time apart");
            }
            ImGui::Spacing();
            if (ImGui::Button("Save", {120, 0})) {
                Assign(device_settings.vendor, device_settings.product, device_settings.profile,
                       LineSettings(device_settings), device_settings.uniq, device_settings.name);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemTooltip("Write these to devices.conf and the driver");
            ImGui::SameLine();
            if (ImGui::Button("Cancel", {120, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
                ImGui::CloseCurrentPopup();
            ImGui::SetItemTooltip("Close without changes");
            EndStyledDialog();
        }

        RenderToast();
    }
}
