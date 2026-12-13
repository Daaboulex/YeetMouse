#include <ImGui/imgui.h>
#include <algorithm>
#include <array>
#include "CustomCurve.h"
#include "gui.h"
#include <ImGui/implot.h>
#include "DriverHelper.h"
#include "FunctionHelper.h"
#include "ImGuiExtensions.h"
#include "ConfigHelper.h"
#include "ProfilesGui.h"
#include "Profiles.h"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <signal.h>
#include <vector>
#include <unistd.h>
#include <GLFW/glfw3.h>

#include <ImGui/imgui_internal.h>
#include <ImGui/implot_internal.h>

//#define USE_INPUT_DRAG

AccelMode selected_mode = AccelMode_Linear;

const char *AccelModes[] = {
    "Current", "Linear", "Power", "Classic", "Motivity", "Synchronous", "Natural", "Jump", "Look Up Table",
    "Custom Curve"
};
static_assert(sizeof(AccelModes) / sizeof(char *) == AccelMode_Count);
#define NUM_MODES AccelMode_Count //(sizeof(AccelModes) / sizeof(char *))

Parameters params[NUM_MODES]; // Driver parameters for each mode
CachedFunction functions[NUM_MODES]; // Driver parameters for each mode

static char LUT_user_data[MAX_LUT_TEXT_LEN];

static void RecacheMode(int mode);
void LoadIntoEditor(const Parameters &imported);
void DroppedFilesCallback(GLFWwindow* window, int path_count, const char* paths[]);

static const char *const ModeTips[] = {
    "No curve",
    "Linear gain increase with speed",
    "Power-law curve against speed",
    "Steeper rise above 1 sensitivity",
    "Smooth S-curve around midpoint",
    "Slower below sync speed, faster above",
    "Fast initial rise leveling at a limit",
    "Steps between base and upper sensitivity",
    "Explicit speed-to-gain lookup table",
    "Smooth Bezier curve with control points",
};
static_assert(sizeof(ModeTips) / sizeof(char *) == AccelMode_Count);

static bool g_close_to_tray = false;
static bool g_quit_with_tray = false;
static std::chrono::steady_clock::time_point g_active_until{};

static int OnGui() {
    using namespace std::chrono;

    ImGuiContext &g = *GImGui;

    static float mouse_smooth = 0.75;
    static bool show_custom_curve_control_points = true, move_control_points_along = false, show_custom_curve_LUT_points
            = false;

    const ProfilesGui::Load load_into_editor = [](const Parameters &imported) {
        LoadIntoEditor(imported);
    };

    ProfilesGui::Frame(params[selected_mode]);
    static unsigned shown_live = ~0u;
    auto sync_live = [&]() {
        if (ProfilesGui::LiveVersion() != shown_live) {
            shown_live = ProfilesGui::LiveVersion();
            if (ProfilesGui::Live()) {
                params[0] = *ProfilesGui::Live();
                RecacheMode(0);
            }
        }
    };
    sync_live();
    bool live_known = ProfilesGui::Live().has_value();

    if (ImGui::BeginMainMenuBar()) {
        const bool valid = functions[selected_mode].isValid;
        const char *invalid = "These values do not make a valid curve";
        Parameters imported_params;
        if (ImGui::BeginMenu("File")) {
            bool importing = ImGui::BeginMenu("Import");
            ProfilesGui::HoverHint("Load settings from a file");
            if (importing) {
                if (ImGui::MenuItem("YeetMouse config...") &&
                    ConfigHelper::ImportFile(LUT_user_data, imported_params))
                    LoadIntoEditor(imported_params);
                ProfilesGui::HoverHint("Load a YeetMouse config or config.h into the editor");
                ProfilesGui::RawAccelImports(load_into_editor);
                ImGui::EndMenu();
            }
            bool exporting = ImGui::BeginMenu("Export");
            ProfilesGui::HoverHint("Save settings to a file");
            if (exporting) {
                ImGui::BeginDisabled(!valid);
                if (ImGui::MenuItem("YeetMouse config..."))
                    ConfigHelper::ExportPlainText(params[selected_mode], true);
                ProfilesGui::HoverHint("%s", valid ? "Export settings as a YeetMouse config file" : invalid);
                if (ImGui::MenuItem("config.h (legacy)..."))
                    ConfigHelper::ExportConfig(params[selected_mode], true);
                ProfilesGui::HoverHint("%s", valid ? "Export C header for compile-time driver builds" : invalid);
                ImGui::EndDisabled();
                ProfilesGui::RawAccelExports(params[selected_mode]);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Close to tray", nullptr, &g_close_to_tray)) {
                Profiles::WriteCloseToTray(Profiles::GuiConfigPath(), g_close_to_tray);
                if (g_close_to_tray && Profiles::RunningPid("yeetmouse-tray.pid") <= 0)
                    Profiles::LaunchCompanion("yeetmouse-tray");
            }
            ProfilesGui::HoverHint("Keep the tray icon running when closing this window (driver stays active)");
            if (ImGui::MenuItem("Quit", "Ctrl+Q")) {
                g_quit_with_tray = true;
                glfwSetWindowShouldClose(GUI::window, GLFW_TRUE);
            }
            ProfilesGui::HoverHint("Close the window and tray icon (driver stays active)");
            ImGui::EndMenu();
        }
        if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Q)) {
            g_quit_with_tray = true;
            glfwSetWindowShouldClose(GUI::window, GLFW_TRUE);
        }
        if (ImGui::BeginMenu("Edit")) {
            ImGui::BeginDisabled(!valid);
            if (ImGui::MenuItem("Copy settings"))
                ImGui::SetClipboardText(ConfigHelper::ExportPlainText(params[selected_mode], false).c_str());
            ImGui::EndDisabled();
            ProfilesGui::HoverHint("%s", valid ? "Copy settings as YeetMouse config text" : invalid);
            if (ImGui::MenuItem("Paste settings") &&
                ConfigHelper::ImportClipboard(LUT_user_data, ImGui::GetClipboardText(), imported_params))
                LoadIntoEditor(imported_params);
            ProfilesGui::HoverHint("Load YeetMouse config text from clipboard");
            ImGui::EndMenu();
        }
        ProfilesGui::ViewMenu();
        ProfilesGui::DevicesMenu();
        ImGui::EndMainMenuBar();
    }

    int hovered_mode = -1;

    /* ---------------------------- LEFT MODES WINDOW ---------------------------- */
    ImGui::SetNextWindowSizeConstraints({220, 0}, {FLT_MAX, FLT_MAX});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
    const float status_height = ImGui::GetFrameHeight();
    if (ImGui::BeginChild("Modes", ImVec2(220, -status_height), ImGuiChildFlags_FrameStyle)) {
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12, 12});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12, 12});
        ImGui::SeparatorText("Mode Selection");
        for (int i = 1; i < NUM_MODES; i++) {
            const char *accel = AccelModes[i];
            if (ImGui::ModeSelectable(accel, i == selected_mode, 0, {-1, 0}) && i != selected_mode) {
                Profiles::CarryGlobals(params[selected_mode], params[i]);
                RecacheMode(i);
                selected_mode = static_cast<AccelMode>(i);
            }
            ImGui::SetItemTooltip("%s", ModeTips[i]);
            if (ImGui::IsItemHovered())
                hovered_mode = i;
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4, 4});
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4, 2});
            ProfilesGui::ModeProfiles(static_cast<AccelMode>(i), load_into_editor);
            ImGui::PopStyleVar(2);
        }
        ImGui::PopStyleVar(2);
    } else
        ImGui::PopStyleColor();
    ImGui::EndChild();

    ImGui::SameLine();

    /* ---------------------------- MIDDLE PARAMETERS WINDOW ---------------------------- */
    ImGui::SetNextWindowSizeConstraints({220, -1}, {420, FLT_MAX});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
    if (ImGui::BeginChild("Parameters", ImVec2(245, -status_height), ImGuiChildFlags_FrameStyle | ImGuiChildFlags_ResizeX)) {
        sync_live();
    live_known = ProfilesGui::Live().has_value();

    auto avail = ImGui::GetContentRegionAvail();
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 10});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10, 10});
        ImGui::SeparatorText("Parameters");
        ImGui::PushItemWidth(avail.x);

        bool change = false;

        const Parameters &edited_here = params[selected_mode];
        std::string picker_block = selected_mode == AccelMode_Lut && edited_here.lutSize == 0
                                       ? "The lookup table is empty: enter its points and press Use table"
                                       : !functions[selected_mode].isValid ? "These values do not make a valid curve"
                                                                           : ProfilesGui::Refusal(edited_here).value_or(std::string());
        ProfilesGui::ProfilePicker(edited_here, load_into_editor, picker_block.empty(), picker_block);

        change |= ImGui::Toggle("Use anisotropy", &params[selected_mode].useAnisotropy);
        ImGui::SetItemTooltip("Separate horizontal and vertical sensitivity");

        // Display Global Parameters First
#ifdef USE_INPUT_DRAG
        if (params[selected_mode].useAnisotropy) {
            change |= ImGui::DragFloat("##Sens_Param", &params[selected_mode].sens, 0.01, 0.005, 5, "Sensitivity X %.3f");
            ImGui::SetItemTooltip("Multiplies horizontal output");
            change |= ImGui::DragFloat("##RatioYX_Param", &params[selected_mode].ratioYX, 0.01, 0.005, 5, "Ratio Y/X %.3f");
            ImGui::SetItemTooltip("Vertical sensitivity relative to horizontal");
        } else {
            change |= ImGui::DragFloat("##Sens_Param", &params[selected_mode].sens, 0.01, 0.005, 5, "Sensitivity %.3f");
            ImGui::SetItemTooltip("Multiplies all output");
        }
        change |= ImGui::DragFloat("##OutCap_Param", &params[selected_mode].outCap, 0.05, 0, 100, "Output Cap. %0.2f");
        ImGui::SetItemTooltip("Top sensitivity overall; 0 is off");
        change |= ImGui::DragFloat("##InCap_Param", &params[selected_mode].inCap, 0.1, 0, 200, "Input Cap. %0.2f");
        ImGui::SetItemTooltip("Curve stops changing above this speed; 0 is off");
        change |= ImGui::DragFloat("##Offset_Param", &params[selected_mode].offset, 0.05, -50, 50, "Offset %0.2f");
        ImGui::SetItemTooltip("Speed the curve starts from");
        bool pre_scale_change = ProfilesGui::EditingDefault() && ImGui::DragFloat("##PreScale_Param", &params[selected_mode].preScale, 0.01, 0.01, 10, "Pre-Scale %0.2f");
#else
        if (params[selected_mode].useAnisotropy) {
            change |= ImGui::SliderFloat("##Sens_Param", &params[selected_mode].sens, 0.005, 5, "Sensitivity X %.3f");
            ImGui::SetItemTooltip("Horizontal sensitivity multiplier");
            change |= ImGui::SliderFloat("##RatioYX_Param", &params[selected_mode].ratioYX, 0.005, 5, "Ratio Y/X %.3f");
            ImGui::SetItemTooltip("Vertical sensitivity relative to horizontal");
        } else {
            change |= ImGui::SliderFloat("##Sens_Param", &params[selected_mode].sens, 0.005, 5, "Sensitivity %.3f");
            ImGui::SetItemTooltip("Base sensitivity multiplier");
        }
        change |= ImGui::SliderFloat("##OutCap_Param", &params[selected_mode].outCap, 0, 5, "Output Cap. %0.2f");
        ImGui::SetItemTooltip("Maximum output sensitivity (0 disables)");
        change |= ImGui::SliderFloat("##InCap_Param", &params[selected_mode].inCap, 0, 120, "Input Cap. %0.2f");
        ImGui::SetItemTooltip("Speed ceiling above which sensitivity stops rising (0 disables)");
        change |= ImGui::SliderFloat("##Offset_Param", &params[selected_mode].offset, -50, 50, "Offset %0.2f");
        ImGui::SetItemTooltip("Input speed threshold before acceleration starts");
        bool pre_scale_change = ProfilesGui::EditingDefault() && ImGui::SliderFloat("##PreScale_Param", &params[selected_mode].preScale, 0.01, 10, "Pre-Scale %0.2f");
#endif
        if (pre_scale_change) {
            PLOT_X_RANGE = PLOT_X_DEFAULT_RANGE / params[selected_mode].preScale;
            for (int i = 1; i < NUM_MODES; i++) {
                functions[i] = CachedFunction(((float) PLOT_X_RANGE) / PLOT_POINTS, &params[i]);
                functions[i].PreCacheFunc();
            }
            change |= pre_scale_change;
        }
        if (ProfilesGui::EditingDefault())
            ImGui::SetItemTooltip("1000 / DPI: now %i DPI", params[selected_mode].preScale == 0
                                                               ? 0
                                                               : static_cast<int>(1000 / params[selected_mode].preScale));

        ImGui::SeparatorText("Advanced");

        // Mode Specific Parameters
        ImGui::PushID(selected_mode);
        switch (selected_mode) {
            case AccelMode_Current: {
                break;
            }
            case AccelMode_Linear: // Linear
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.0001, 0.0005, 1, "Acceleration %0.4f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.0001, 1,
                                             "Acceleration %0.4f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
#endif
                change |= ImGui::Toggle("Smooth cap##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Round off at the limit instead of a hard cap");
                if (params[selected_mode].useSmoothing) {
#ifdef USE_INPUT_DRAG
                    change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.02, 0.1, 10, "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#else
                    change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.1, 10,
                                                 "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#endif
                }
                break;
            }
            case AccelMode_Power: // Power
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.01, 0.01, 10,
                                           "Acceleration %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::DragFloat("##Exp_Param", &params[selected_mode].exponent, 0.01, 0.01, 1,
                                           "Exponent %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Exponent", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.001, 50,
                                             "Acceleration %0.3f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::SliderFloat("##Exp_Param", &params[selected_mode].exponent, 0.01, 5, "Exponent %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Exponent", selected_mode));
                change |= ImGui::SliderFloat("##OutOffset_Param", &params[selected_mode].midpoint, 0, 50,
                                             "Output Offset %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Offset", selected_mode));
#endif
                change |= ImGui::Toggle("Smooth cap##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Round off at the limit instead of a hard cap");
                if (params[selected_mode].useSmoothing) {
#ifdef USE_INPUT_DRAG
                    change |= ImGui::DragFloat("##Motivity_Param", &params[selected_mode].motivity, 0.02, 0.1, 10, "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#else
                    change |= ImGui::SliderFloat("##Motivity_Param", &params[selected_mode].motivity, 0.1, 10,
                                                 "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#endif
                }
                break;
            }
            case AccelMode_Classic: // Classic
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.001, 0.001, 2, "Acceleration %0.3f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::DragFloat("##Exp_Param", &params[selected_mode].exponent, 0.01, 2.01, 5, "Exponent %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Exponent", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.0001, 10,
                                             "Acceleration %0.4f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::SliderFloat("##Exp_Param", &params[selected_mode].exponent, 1.01, 10, "Exponent %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Exponent", selected_mode));
#endif
                change |= ImGui::Toggle("Smooth cap##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Round off at the limit instead of a hard cap");
                if (params[selected_mode].useSmoothing) {
#ifdef USE_INPUT_DRAG
                    change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.02, 0.1, 10, "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#else
                    change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.1, 10,
                                                 "Output Limit %0.2f");
                    ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Output Limit", selected_mode));
#endif
                }
                break;
            }
            case AccelMode_Motivity: // Motivity
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.01, 0.01, 10,
                                           "Acceleration %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.05, 0.1, 50,
                                           "Midpoint %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.01, 10,
                                             "Acceleration %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.1, 50,
                                             "Midpoint %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
#endif
                break;
            }
            case AccelMode_Synchronous: {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].exponent, 0.01, 0, 20, "Gamma %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Gamma", selected_mode));
                change |= ImGui::DragFloat("##Exp_Param", &params[selected_mode].midpoint, 0.05, 0.1, 20, "Smoothness %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Smoothness", selected_mode));
                change |= ImGui::DragFloat("##Motivity_Param", &params[selected_mode].motivity, 0.01, 1, 10, "Motivity %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Motivity", selected_mode));
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.05, 0.01, 20, "SyncSpeed %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("SyncSpeed", selected_mode));
#else
                change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].exponent, 0.01, 20,
                                             "Gamma %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Gamma", selected_mode));
                change |= ImGui::SliderFloat("##Exp_Param", &params[selected_mode].midpoint, 0, 20,
                                             "Smoothness %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Smoothness", selected_mode));
                change |= ImGui::SliderFloat("##Motivity_Param", &params[selected_mode].motivity, 1.01, 50,
                                             "Motivity %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Motivity", selected_mode));
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.01, 100,
                                             "SyncSpeed %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("SyncSpeed", selected_mode));
#endif
                change |= ImGui::Toggle("Gain##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Curve shapes output speed, not sensitivity");
                break;
            }
            case AccelMode_Natural: // Natural
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.005, 0.001, 5,
                                           "Decay Rate %0.3f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Decay Rate", selected_mode));
                change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.1, 0.05, 50,
                                           "Midpoint %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
                change |= ImGui::DragFloat("##Exp_Param", &params[selected_mode].exponent, 0.01, 0.01, 8,
                           "Limit %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Limit", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0.001, 5,
                                             "Decay Rate %0.3f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Decay Rate", selected_mode));
                change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0, 50,
                                             "Midpoint %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
                change |= ImGui::SliderFloat("##Exp_Param", &params[selected_mode].exponent, 0.01, 10,
                                             "Limit %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Limit", selected_mode));
#endif
                change |= ImGui::Toggle("Gain##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Curve shapes output speed, not sensitivity");
                break;
            }
            case AccelMode_Jump: // Jump
            {
#ifdef USE_INPUT_DRAG
                change |= ImGui::DragFloat("##Accel_Param", &params[selected_mode].accel, 0.01, 0, 10,
                                           "Acceleration %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::DragFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.05, 0.1, 50,
                                           "Midpoint %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
                change |= ImGui::DragFloat("##Exp_Param", &params[selected_mode].exponent, 0.0, 0.01, 1,
                                           "Smoothness %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Smoothness", selected_mode));
#else
                change |= ImGui::SliderFloat("##Accel_Param", &params[selected_mode].accel, 0, 10,
                                             "Acceleration %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Acceleration", selected_mode));
                change |= ImGui::SliderFloat("##MidPoint_Param", &params[selected_mode].midpoint, 0.1, 100,
                                             "Midpoint %0.2f", ImGuiSliderFlags_Logarithmic);
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Midpoint", selected_mode));
                change |= ImGui::SliderFloat("##Exp_Param", &params[selected_mode].exponent, 0.0, 1,
                                             "Smoothness %0.2f");
                ImGui::SetItemTooltip("%s", ProfilesGui::CurveTip("Smoothness", selected_mode));
#endif
                change |= ImGui::Toggle("Gain##Smoothing_Param", &params[selected_mode].useSmoothing);
                ImGui::SetItemTooltip("Curve shapes output speed, not sensitivity");
                break;
            }
            case AccelMode_Lut: {
                ImGui::Text("LUT data:");
                change |= ImGui::InputTextWithHint("##LUT data", "x1,y1;x2,y2;x3,y3...", LUT_user_data,
                                                   sizeof(LUT_user_data), ImGuiInputTextFlags_AutoSelectAll);
                ImGui::SetItemTooltip("Points as speed,value pairs");
                //change |= ImGui::DragFloat("##LUT_Stride_Param", &params[selected_mode].LUT_stride, 0.05, 0.05, 10, "Stride %0.2f");
                //ImGui::SetItemTooltip("Gap between each 'y' value");
                if (ImGui::Button("Use table", {-1, 0})) {
                    change = true;

                    // Needs to be converted to int, because the kernel parameters don't deal too well with unsigned long longs
                    params[selected_mode].lutSize = DriverHelper::ParseUserLutData(LUT_user_data,
                        params[selected_mode].lutDataX,
                        params[selected_mode].lutDataY,
                        std::size(params[selected_mode].lutDataX));
                }
                ImGui::SetItemTooltip("Load the points above");
                break;
            }
            case AccelMode_CustomCurve: {
                if (ImGui::Button("Smooth Curve", {-1, 0})) {
                    params[selected_mode].customCurve.SmoothBezier();
                    change |= true;
                }
                ImGui::SetItemTooltip("Smooth the curve, keeping the yellow points");

                ImGui::Toggle("Show Control Points", &show_custom_curve_control_points);
                ImGui::SetItemTooltip("Show each point's handles");

                ImGui::Toggle("Link Control Points", &move_control_points_along);
                ImGui::SetItemTooltip("Handles move with their point");

                auto &points = params[selected_mode].customCurve.points;
                auto &control_points = params[selected_mode].customCurve.control_points;

                ImGui::Unindent();
                for (size_t i = 0; i < points.size(); ++i) {
                    float p_min = i > 0 ? points[i - 1].x + CURVE_POINTS_MARGIN : 0;
                    float p_max = i + 1 < points.size() ? points[i + 1].x - CURVE_POINTS_MARGIN : 1000;
                    auto &p = points[i];
                    ImGui::PushID(static_cast<int>(i));
                    bool point_open = ImGui::TreeNode("CrvPnt", "Point %zu", i);
                    ImGui::SetItemTooltip("Expand to edit this point");
                    if (point_open) {
                        auto p_before = p;
                        bool drag_changed = false;
                        ImGui::BeginGroup();
                        ImGui::PushMultiItemsWidths(2, ImGui::GetContentRegionAvail().x);
                        // Sliders don't work too well here, so I decided to stick with drag sliders
                        drag_changed |= ImGui::DragFloat("##pos1x", &p.x, 0.5, p_min, p_max, "%.3f x");
                        ImGui::SetItemTooltip("The point's speed");
                        ImGui::SameLine(0, g.Style.ItemInnerSpacing.x);
                        drag_changed |= ImGui::DragFloat("##pos1y", &p.y, 0.01, 0, 10, "%.3f y");
                        ImGui::SetItemTooltip("The point's value");
                        ImGui::PopItemWidth(); ImGui::PopItemWidth();
                        ImGui::EndGroup();

                        change |= drag_changed;

                        if (move_control_points_along && drag_changed && points.size() > 1 &&
                            control_points.size() >= points.size() - 1) {
                            ImVec2 drag = p - p_before;

                            //printf("held drag = (%.2f, %.2f)\n", drag.x, drag.y);
                            // Apply the Bezier point drag to it's control points
                            if (i == 0) {
                                control_points[0][0] += drag;
                            } else if (i + 1 == points.size()) {
                                control_points[i - 1][1] += drag;
                            } else {
                                control_points[i][0] += drag;
                                control_points[i - 1][1] += drag;
                            }
                        }
                        if (points.size() > 1) {
                            ImGui::Separator();
                            for (size_t j = (i + 1 == points.size() || i == 0) ? 0 : 1;; j--) {
                                ImGui::PushID(static_cast<int>(j));
                                ImGui::BeginGroup();
                                ImGui::PushMultiItemsWidths(2, ImGui::GetContentRegionAvail().x);
                                auto &p1 = control_points[i + 1 == points.size() ? (i - 1) : (i - j)][
                                    i == 0 ? 0 : i + 1 == points.size() ? 1 : j];
                                // p.x = std::clamp(p.x, i > 0 ? points[i-1].x + 0.5f : 0, i < points.size() - 1 ? points[i+1].x - 0.5f : 1000);
                                change |= ImGui::DragFloat("##pos2x", &p1.x, 0.5, p_min, p_max, "%.3f x");
                                ImGui::SetItemTooltip("The handle's speed");
                                ImGui::SameLine(0, g.Style.ItemInnerSpacing.x);
                                change |= ImGui::DragFloat("##pos2y", &p1.y, 0.01, 0, 10, "%.3f y");
                                ImGui::SetItemTooltip("The handle's value");
                                change |= ImGui::Toggle("Enable", &p1.enabled);
                                ImGui::SetItemTooltip("Let this handle bend the curve");
                                ImGui::PopItemWidth();
                                ImGui::PopItemWidth();
                                ImGui::EndGroup();
                                ImGui::PopID();
                                if (j == 0)
                                    break;
                            }
                        }
                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
                ImGui::Indent();

                ImGui::SeparatorText("LUT Export");
                ImGui::Toggle("Show LUT Points", &show_custom_curve_LUT_points);
                ImGui::SetItemTooltip("Show the table points sent to the driver");

                if (change) {
                    params[selected_mode].customCurve.ApplyCurveConstraints();
                    params[selected_mode].lutSize = params[selected_mode].customCurve.ExportCurveToLUT(
                        params[selected_mode].lutDataX, params[selected_mode].lutDataY);
                    params[selected_mode].customCurve.UpdateLUT();
                }

                break;
            }
            default: {
                break;
            }
        }
        ImGui::PopID();
        change |= ProfilesGui::ModeExtras(params[selected_mode]);
        if (selected_mode != AccelMode_Current && selected_mode != AccelMode_Lut &&
            selected_mode != AccelMode_CustomCurve) {
            if (ImGui::Button("Defaults", {-1, 0})) {
                Parameters defaults = Profiles::CurveDefaults(selected_mode);
                Profiles::CarryGlobals(params[selected_mode], defaults);
                params[selected_mode] = defaults;
                change = true;
            }
            ImGui::SetItemTooltip("This curve's defaults, other settings kept");
        }

        ImGui::SeparatorText("Rotation");
        change |= ImGui::SliderFloat("##Adv_AS_Threshold", &params[selected_mode].asThreshold, 0, 179.99,
                                     u8"Snapping Threshold %0.2f°");
        ImGui::SetItemTooltip("How near the snap angle movement must be to snap");
        change |= ImGui::SliderFloat("##Adv_AS_Angle", &params[selected_mode].asAngle, 0, 179.99,
                                     u8"Snapping Angle %0.2f°");
        ImGui::SetItemTooltip("Direction movement snaps to");
        change |= ImGui::SliderFloat("##Adv_Rotation", &params[selected_mode].rotation, -180, 180,
                                     u8"Rotation Angle %0.2f°");
        ImGui::SetItemTooltip("Turns all movement; applied after snapping");

        change |= ProfilesGui::RawAccelFeatures(params[selected_mode]);

        if (change)
            functions[selected_mode].PreCacheFunc();

        ImGui::PopItemWidth();
        ImGui::PopStyleVar(2);
    } else
        ImGui::PopStyleColor();
    ImGui::EndChild();

    ImGui::SameLine();


    ImGui::BeginGroup();

    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 10});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10, 10});
    if (ImGui::BeginChild("PlotParameters",
                          ImVec2(-1, (ImGui::GetFrameHeightWithSpacing()) * 1 + ImGui::GetStyle().FramePadding.y),
                          ImGuiChildFlags_FrameStyle)) {
        sync_live();
    live_known = ProfilesGui::Live().has_value();

    auto avail = ImGui::GetContentRegionAvail();
        ImGui::PopStyleColor();
        ImGui::PushItemWidth(avail.x);
#ifdef USE_INPUT_DRAG
        ImGui::DragFloat("##MouseSmoothness", &mouse_smooth, 0.001, 0.0, 0.99, "Graph Mouse Speed Smoothness %0.2f");
#else
        ImGui::SliderFloat("##MouseSmoothness", &mouse_smooth, 0.0, 0.99, "Graph Mouse Speed Smoothness %0.2f");
#endif
        ImGui::SetItemTooltip("Smooths the orange dot that follows your mouse");
        ImGui::PopItemWidth();
    } else
        ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    ImGui::EndChild();

    sync_live();
    live_known = ProfilesGui::Live().has_value();

    auto avail = ImGui::GetContentRegionAvail();

    // Calculate everything about the mouse speed
    static float recent_mouse_top_speed = 0;
    static steady_clock::time_point last_time_speed_record_broken = steady_clock::now();
    static steady_clock::time_point last_probe_time = steady_clock::now();
    static float last_frame_speed = 0;
    static ImVec2 last_mouse_pos = {0, 0};
    double mouse_pos[2];
    GUI::GetMousePos(mouse_pos, mouse_pos + 1);
    ImVec2 mouse_delta = {
        static_cast<float>(mouse_pos[0] - last_mouse_pos.x), static_cast<float>(mouse_pos[1] - last_mouse_pos.y)
    };
    auto elapsed_us = std::chrono::duration_cast<microseconds>(steady_clock::now() - last_probe_time).count();
    float dt_ms = std::max(elapsed_us / 1000.0f, 0.1f);
    float mouse_speed = std::sqrt(ImLengthSqr(mouse_delta)) / dt_ms;
    float norm_scale = (live_known ? functions[0] : functions[selected_mode]).EvalFuncAt(mouse_speed);
    if (std::isfinite(norm_scale) && norm_scale > 1e-4f)
        mouse_speed /= norm_scale; // Normalize in regard to acceleration (to get raw speed)
    // It's a rough approximation because in the time of 1 frame, tens of mouse packets can be received (thus "accelerated").
    last_probe_time = steady_clock::now();
    if (mouse_delta.x != 0.0f || mouse_delta.y != 0.0f || mouse_speed > 0.02f ||
        ImGui::IsAnyItemActive() || ImGui::IsAnyMouseDown() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        g_active_until = last_probe_time + milliseconds(350);
    }
    if (mouse_speed > recent_mouse_top_speed) {
        recent_mouse_top_speed = mouse_speed;
        last_time_speed_record_broken = steady_clock::now();
    }
    float avg_speed = fmaxf(mouse_speed * (1 - mouse_smooth) + last_frame_speed * mouse_smooth, 0.01);
    ImPlotPoint mousePoint_main = ImPlotPoint(
        avg_speed, functions[selected_mode].EvaluateFuncWithGlobalParameters(avg_speed));

    last_mouse_pos = {(float) mouse_pos[0], (float) mouse_pos[1]};


    last_frame_speed = avg_speed;

    // Check if a second passed since the last highest mouse speed, if so reset the record speed dot
    if (duration_cast<milliseconds>(steady_clock::now() - last_time_speed_record_broken).count() > 1000)
        recent_mouse_top_speed = 0;
    else if (recent_mouse_top_speed > 0.0f)
        g_active_until = std::max(g_active_until, steady_clock::now() + milliseconds(200));

    ImPlotPoint mousePoint_topSpeed = ImPlotPoint(recent_mouse_top_speed,
                                                  functions[selected_mode].EvaluateFuncWithGlobalParameters(
                                                      recent_mouse_top_speed));

    /* The Y limit follows the data: a curve whose output ratio passes 4 used
     * to be clipped, and the fixed limit then fought ImPlot's auto-fit. */
    float plot_ymax = 4.0f;
    for (int i = 0; i < PLOT_POINTS; i++) {
        plot_ymax = std::max(plot_ymax, functions[selected_mode].values[i]);
        if (params[selected_mode].useAnisotropy)
            plot_ymax = std::max(plot_ymax, functions[selected_mode].values_y[i]);
        if (live_known)
            plot_ymax = std::max(plot_ymax, functions[0].values[i]);
        if (hovered_mode != -1 && hovered_mode != selected_mode)
            plot_ymax = std::max(plot_ymax, functions[hovered_mode].values[i]);
    }

    /* Room for the bottom button row: one row of 1.2x-scaled buttons with
     * the padding EndButtons pushes, its child frame and border. Deriving
     * it from the style keeps the plot from overlapping the buttons when
     * the font or the padding changes. */
    const float button_row_height =
        ImGui::GetFrameHeight() * 1.2f + 20.0f + 2 * ImGui::GetStyle().WindowPadding.y + 8.0f;

    ImPlot::SetNextAxesLimits(0, PLOT_X_RANGE, 0, plot_ymax);
    /* ---------------------------- FUNCTION PLOT ---------------------------- */
    if (ImPlot::BeginPlot("Function Plot [Input / Output]", {-1, avail.y - button_row_height - status_height})) {
        ImPlot::SetupAxis(ImAxis_X1, "Input Speed [counts / ms]");
        ImPlot::SetupAxis(ImAxis_Y1, "Output / Input Speed Ratio");

        // Display currently applied parameters in the background
        if (live_known) {
            ImPlotSpec spec;
            spec.LineColor = ImVec4(0.62f, 0.66f, 0.72f, 0.85f);
            ImPlot::PlotLine("Live", functions[0].values, PLOT_POINTS, functions[0].x_stride, 0, spec);
        }

        ImPlotSpec active_line_spec;
        active_line_spec.LineColor = ImColor(0.3f, 0.5f, 0.7f, 1.0f);
        active_line_spec.LineWeight = 2;
        if (selected_mode == AccelMode_CustomCurve) {
            bool is_hovered = false, is_pressed = false, is_held = false;
            bool is_interacting_with_points = false;
            bool modified = false;

            static ImVec2 held_point_start_pos = {0, 0};
            static int held_point = -1;
            static int last_held_point = -1;
            int hovered_point = -1;

            auto &points = params[selected_mode].customCurve.points;
            auto &control_points = params[selected_mode].customCurve.control_points;

            if (!points.empty()) {
                // Draw lines between control and Bezier points
                if (show_custom_curve_control_points && control_points.size() + 1 >= points.size()) {
                    ImPlot::PushPlotClipRect();
                    for (size_t i = 0; i + 1 < points.size(); ++i) {
                        // If none of the control points are enabled,
                        // there is nothing to draw, so skip this iteration.
                        if (!control_points[i][0].enabled &&
                            !control_points[i][1].enabled) {
                            continue;
                        }
                            auto &p = points[i];
                            ImVec2 p1 = ImPlot::PlotToPixels(p);
                            ImVec2 p2 = ImPlot::PlotToPixels(points[(i + 1) % points.size()]);

                            ImVec2 pc1 = control_points[i][0].enabled ? ImPlot::PlotToPixels(control_points[i][0]) : ImPlot::PlotToPixels(control_points[i][1]);
                            ImVec2 pc2 = control_points[i][1].enabled ? ImPlot::PlotToPixels(control_points[i][1]) : ImPlot::PlotToPixels(control_points[i][0]);

                            ImPlot::GetPlotDrawList()->AddLine(p1, pc1, ImColor(0.7, 0.1f, 0.8, 0.8));
                            ImPlot::GetPlotDrawList()->AddLine(p2, pc2, ImColor(0.7, 0.1f, 0.8, 0.8));


                    }
                    ImPlot::PopPlotClipRect();
                }

                // Draw Bezier points
                for (size_t i = 0; i < points.size(); ++i) {
                    auto &p = points[i];
                    float p_min = i > 0 ? points[i - 1].x + 0.5f : 0;
                    float p_max = i + 1 < points.size() ? points[i + 1].x - 0.5f : 1000;
                    // char _buf[12];
                    // sprintf(_buf, "P%i", i);
                    // ImPlot::PlotText(_buf, p.x, p.y);
                    // unique even id
                    ImGui::PushID(static_cast<int>(i) * 1512 + 22);
                    modified |= ImPlot::DragPoint(static_cast<int>(i) * 2, &p.x, &p.y, ImVec4(0, 0.9f, 0, 1), 4,
                                                  ImPlotDragToolFlags_None, &is_pressed, &is_hovered, &is_held);
                    if (is_hovered && !is_held)
                        ImGui::SetTooltip("Drag to move; right-click for options");
                    is_interacting_with_points |= is_pressed || is_held || is_hovered;
                    modified |= is_held;

                    if (is_held) {
                        p.x = std::clamp(p.x, p_min, p_max);
                    }

                    if (is_hovered)
                        hovered_point = static_cast<int>(i);

                    if (is_held)
                        held_point = static_cast<int>(i);
                    else if (held_point == static_cast<int>(i))
                        held_point = -1;

                    auto old_cursor_pos = ImGui::GetCursorPos();
                    ImVec2 pos = ImPlot::PlotToPixels(p.x, p.y,IMPLOT_AUTO,IMPLOT_AUTO);
                    ImGui::SetCursorPos(pos - ImVec2(5, 5));
                    // The right-click target must not join the keyboard
                    // navigation stack, or Tab-cycling lands on it.
                    ImGui::InvisibleButton("#invBt", {10, 10}, ImGuiButtonFlags_NoNavFocus);
                    ImGui::SetCursorPos(old_cursor_pos);

                    if (ImGui::BeginPopupContextItem()) {
                        char buf[16];
                        sprintf(buf, "P #%zu", i);
                        ImGui::SeparatorText(buf);
                        bool drag_changed = false;
                        ImVec2 p_before = p;
                        ImGui::Toggle("Lock control", &p.is_locked);
                        ImGui::SetItemTooltip("Smoothing leaves this point's handles alone");
                        ImGui::BeginGroup();
                        ImGui::PushMultiItemsWidths(2, ImGui::GetContentRegionAvail().x);
                        drag_changed |= ImGui::DragFloat("##pos1x", &p.x, 0.5, p_min, p_max);
                        ImGui::SetItemTooltip("The point's speed");
                        ImGui::SameLine(0, g.Style.ItemInnerSpacing.x);
                        drag_changed |= ImGui::DragFloat("##pos1y", &p.y, 0.01, 0, 10);
                        ImGui::SetItemTooltip("The point's value");
                        ImGui::PopItemWidth();
                        ImGui::PopItemWidth();
                        ImGui::EndGroup();
                        modified |= drag_changed;
                        if (drag_changed) {
                            ImVec2 drag = p - p_before;

                            //printf("held drag = (%.2f, %.2f)\n", drag.x, drag.y);
                            // with only one point, we don't have control points
                            if (points.size() > 1) {
                                // Apply the Bezier point drag to it's control points
                                if (i == 0) {
                                    control_points[0][0] += drag;
                                } else if (i + 1 == points.size()) {
                                    control_points[i - 1][1] += drag;
                                } else {
                                    control_points[i][0] += drag;
                                    control_points[i - 1][1] += drag;
                                }
                            }
                        }

                        bool more_than_one_point = points.size() > 1;
                        if (more_than_one_point) {
                            bool is_start_point = i == 0;
                            bool is_end_point = i + 1 == points.size();
                            bool is_start_or_end_point = is_start_point || is_end_point;
                            bool all_left_disabled = false;
                            bool all_right_disabled = false;
                            all_right_disabled = !is_end_point && (!control_points[i][0].enabled && !control_points[i][1].enabled);
                            all_left_disabled = !is_start_point && (!control_points[i - 1][0].enabled && !control_points[i - 1][1].enabled);
                            ImGui::SeparatorText("Control points");
                            ImGui::Toggle("Polar coordinates", &p.use_polar_coordinates);
                            ImGui::SetItemTooltip("Edit handles as length and angle");

                            // Begin grouping to from a grid of widgets
                            ImGui::BeginGroup();
                            // The ternary operator is to handle the start and
                            // end point of the curve because there is no align-button
                            if (ImGui::BeginTable("##ControlPoints", is_start_or_end_point ? 2 : 3)) {
                                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
                                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
                                if (!is_start_or_end_point) { // avoid setting the align button cell
                                    // An initial width keeps the Align button's label from clipping.
                                    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 56.0f);
                                }

                                if (p.use_polar_coordinates) {
                                    ImGui::TableNextColumn();
                                    ImGui::Text("Magnitude");
                                    ImGui::TableNextColumn();
                                    ImGui::Text("Angle");
                                } else {
                                    ImGui::TableNextColumn();
                                    ImGui::Text("x");
                                    ImGui::TableNextColumn();
                                    ImGui::Text("y");
                                }
                                ImGui::TableNextRow();
                                for (size_t j = is_start_or_end_point ? 0 : 1;; j--) {
                                    size_t new_i = is_end_point ? (i - 1) : (i - j);
                                    size_t new_j = is_start_point ? 0 : is_end_point ? 1 : j;

                                    // The idea is that if no control point is enabled, we control the next point.
                                    ImVec2 *aux = control_points[new_i][new_j].enabled ? &control_points[new_i][new_j] : &control_points[new_i][new_j ^ 1];
                                    p_max = i + 1 < points.size() ? points[i + (1 - j)].x - CURVE_POINTS_MARGIN : points[i].x - CURVE_POINTS_MARGIN;
                                    p_min = is_start_point ? points[i].x + CURVE_POINTS_MARGIN : points[i - j].x + CURVE_POINTS_MARGIN;
                                    if (all_right_disabled && !j) {
                                        aux = &points[i + 1];
                                        p_max = i + 2 < points.size() ? points[i + 2].x - 0.5f : 1000;
                                        p_min = is_start_point ? points[i].x + 0.5f : points[i - j].x + 0.5f;
                                    }
                                    else if (all_left_disabled && (j || is_end_point)) {
                                        aux = &points[i - 1];
                                        p_max = i + 1 < points.size() ? points[i].x - 0.5f : 1000;
                                        p_min = i == 1 ? 0 : points[i - 2].x + 0.5f;
                                    }
                                    ImVec2 &p1 = *aux;

                                    // That means there are no control points
                                    // if (!p1.enabled) continue;
                                    ImGui::PushID(static_cast<int>(j));
                                    // p.x = std::clamp(p.x, i > 0 ? points[i-1].x + 0.5f : 0, i < points.size() - 1 ? points[i+1].x - 0.5f : 1000);
                                    ImGui::TableNextColumn();
                                    if (p.use_polar_coordinates) {
                                        auto dist_vector = p1 - p;
                                        float length = std::sqrt(ImLengthSqr(dist_vector));

                                        // Compute angle in radians (-pi/2, +pi/2)
                                        float angle_deg = ImAtan2(dist_vector.y, dist_vector.x) * 180.0f / (float) M_PI;
                                        bool is_left_side = std::abs(angle_deg) > 90.0f;
                                        float pole = angle_deg > 0 ? 180.0f : -180.0f;
                                        if (is_left_side)
                                            angle_deg = pole - angle_deg;

                                        const size_t last_idx = points.size() - 1;
                                        const bool is_outgoing =
                                            (i == 0) ? true : (i == last_idx) ? false : (j == 0);

                                        // Bound L (magnitude) so that p1.x stays within the allowed X interval.
                                        auto MaxMagnitudeForHandle = [&](float theta_rad) -> float {
                                            constexpr float eps = 1e-4f;

                                            const float c = std::cos(theta_rad);
                                            if (std::abs(c) < eps)
                                                return 1e6f;
                                            // near-vertical => x projection ~0 => effectively unbounded

                                            // After mirroring, theta should be in (-pi/2, pi/2) so cos(theta) should be > 0.
                                            // Still, guard just in case:
                                            if (c <= 0.0f)
                                                return 0.5f;

                                            float dx;
                                            if (is_outgoing) {
                                                // Need i+1 to exist
                                                if (i >= last_idx)
                                                    return 0.5f;
                                                dx = (points[i + 1].x - CURVE_POINTS_MARGIN) - p.x;
                                            } else {
                                                // incoming handle, need i-1 to exist
                                                if (i == 0)
                                                    return 0.5f;
                                                dx = p.x - (points[i - 1].x + CURVE_POINTS_MARGIN);
                                            }

                                            if (dx <= 0.0f)
                                                return 0.5f;
                                            return dx / c;
                                        };

                                        float angle_rad = angle_deg * (float) M_PI / 180.0f;

                                        float p_max_dist = MaxMagnitudeForHandle(angle_rad);
                                        // Small safety margin, so it's not exactly on the boundary
                                        p_max_dist = std::max(p_max_dist - 0.5f, 0.5f);

                                        ImGui::PushItemWidth(-1);
                                        modified |= ImGui::DragFloat("##Magnitude", &length, 0.5f, 0.5f, p_max_dist);
                                        ImGui::SetItemTooltip("The handle's length");
                                        ImGui::PopItemWidth();

                                        ImGui::TableNextColumn();
                                        ImGui::PushItemWidth(-1);
                                        modified |= ImGui::DragFloat("##Angle", &angle_deg, 0.05f, -89.5f, 89.5f);
                                        ImGui::SetItemTooltip("The handle's angle in degrees");
                                        ImGui::PopItemWidth();

                                        // Convert back from UI angle to actual direction (undo mirror if needed)
                                        if (is_left_side)
                                            angle_deg = pole - angle_deg;

                                        angle_rad = angle_deg * (float)M_PI / 180.0f;
                                        auto direction_vector = ImVec2(std::cos(angle_rad), std::sin(angle_rad));
                                        p1 = p + direction_vector * length;
                                    } else {
                                        ImGui::PushItemWidth(-1);
                                        modified |= ImGui::DragFloat("##pos2x", &p1.x, 0.5, p_min, p_max);
                                        ImGui::SetItemTooltip("The handle's speed");
                                        ImGui::PopItemWidth();
                                        ImGui::TableNextColumn();
                                        ImGui::PushItemWidth(-1);
                                        modified |= ImGui::DragFloat("##pos2y", &p1.y, 0.01, 0, 10);
                                        ImGui::SetItemTooltip("The handle's value");
                                        ImGui::PopItemWidth();
                                    }
                                    if (!((i == 0 && j == 0) || (i + 1 == points.size()))) {
                                        // The Align button should be on the same line as the coordinates input section
                                        ImGui::TableNextColumn();
                                        if (ImGui::Button("Align")) {
                                            // We already took into consideration
                                            // the beginning and the end in the logic
                                            // in the condition for this block
                                            size_t new_j = j == 0 ? 1 : 0;
                                            // We want to align the control point that is available, that is why we flip the value
                                            ImVec2 *aux = control_points[i - new_j][new_j].enabled ? &control_points[i - new_j][new_j] : &control_points[i - new_j][new_j ^ 1];
                                            // if every control point is disabled, then we pick the next point
                                            if (all_right_disabled && !new_j) {
                                                aux = &points[i + 1];
                                            }
                                            else if (all_left_disabled && new_j) {
                                                aux = &points[i - 1];
                                            }
                                            ImVec2 &p2 = *aux;

                                            // We want to preserve the current length
                                            auto length = std::sqrt(ImLengthSqr(p1 - p));

                                            // obtaining the direction of the other
                                            // vector, we need the direction to align
                                            auto length_vector_2 = p2 - p;
                                            auto length_2 = std::sqrt(ImLengthSqr(length_vector_2));
                                            if (length_2 > 1e-6f) {
                                                auto direction = length_vector_2 / length_2;
                                                p1 = p - direction * length;
                                                modified = true;
                                            }
                                        }
                                        ImGui::SetItemTooltip("Line this handle up with the other side");
                                    }
                                    ImGui::TableNextRow();
                                    ImGui::PopID();
                                    if (j == 0)
                                        break;
                                }
                                ImGui::EndTable();
                            }
                            ImGui::EndGroup();
                        }
                        if (ImGui::Button("Remove", {-1, 0})) {
                            points.erase(points.begin() + static_cast<std::ptrdiff_t>(i));
                            if (held_point == static_cast<int>(i)) {
                                held_point = -1;
                                last_held_point = -1;
                            } else if (held_point > static_cast<int>(i)) {
                                held_point--;
                            }
                            if (hovered_point == static_cast<int>(i))
                                hovered_point = -1;
                            else if (hovered_point > static_cast<int>(i))
                                hovered_point--;
                            if (!points.empty() && !control_points.empty()) {
                                if (i > 0 && i < points.size() && i < control_points.size()) {
                                    // Swap control points before erasing, because of how control points are stored
                                    std::swap(control_points[i - 1][0], control_points[i][0]);
                                }
                                size_t cp_idx = i > 0 ? i - 1 : 0;
                                if (cp_idx < control_points.size())
                                    control_points.erase(control_points.begin() + static_cast<std::ptrdiff_t>(cp_idx));
                            } else {
                                control_points.clear();
                            }
                            modified = true;
                            ImGui::CloseCurrentPopup();
                            ImGui::EndPopup();
                            ImGui::PopID();
                            break;
                        }
                        ImGui::SetItemTooltip("Remove this point");
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }


                // Move control points with main points
                if (held_point >= 0) {
                    const size_t hp = static_cast<size_t>(held_point);
                    ImVec2 drag = points[hp] - held_point_start_pos;
                    held_point_start_pos = points[hp];
                    if (last_held_point != -1) {
                        //printf("held drag = (%.2f, %.2f)\n", drag.x, drag.y);

                        if (move_control_points_along) {
                            // Apply the Bezier point drag to it's control points
                            if (hp == 0) {
                                control_points[0][control_points[0][0].enabled ? 0 : 1] += drag;
                            } else if (hp + 1 == points.size()) {
                                control_points[hp - 1][control_points[hp - 1][1].enabled ? 1 : 0] += drag;
                            } else {
                                control_points[hp][control_points[hp][0].enabled ? 0 : 1] += drag;
                                control_points[hp - 1][control_points[hp - 1][1].enabled ? 1 : 0] += drag;
                            }
                        }

                        if (hp + 1 < points.size())
                            control_points[hp][0].x = std::clamp(control_points[hp][0].x,
                                                                 points[hp].x + CURVE_POINTS_MARGIN,
                                                                 points[hp + 1].x -
                                                                 CURVE_POINTS_MARGIN);
                        if (hp > 0)
                            control_points[hp - 1][1].x = std::clamp(control_points[hp - 1][1].x,
                                                                     points[hp - 1].x +
                                                                     CURVE_POINTS_MARGIN,
                                                                     points[hp].x -
                                                                     CURVE_POINTS_MARGIN);
                    }
                }

                // Draw control points
                if (show_custom_curve_control_points && points.size() > 1) {
                    for (size_t i = 0; i < control_points.size(); ++i) {
                        for (size_t j = 0; j < 2; j++) {
                            // Skip rendering if this specific control point is disabled
                            if (!control_points[i][j].enabled) {
                                continue;
                            }
                            const size_t pt_idx = i + j;
                            bool is_point_hovered =
                                    hovered_point != -1 && (
                                        (i == static_cast<size_t>(hovered_point) && j == 0) ||
                                        (i + 1 == static_cast<size_t>(hovered_point) && j == 1));
                            is_point_hovered |= held_point != -1 && (
                                (i == static_cast<size_t>(held_point) && j == 0) ||
                                (i + 1 == static_cast<size_t>(held_point) && j == 1));
                            bool is_point_locked = points[pt_idx].is_locked;
                            auto &p = control_points[i][j];

                            modified |= ImPlot::DragPoint(static_cast<int>(i) * 4 + static_cast<int>(j) * 2 + 1, &p.x, &p.y,
                                                          is_point_locked
                                                              ? ImVec4(is_point_hovered ? 0.4f : 0.3f, 0.7f, 0.8f, 1.0f)
                                                              : ImVec4(is_point_hovered ? 0.3f : 0.0f, 0.5f, 1.0f, 1.0f),
                                                          is_point_hovered ? 5 : 4, ImPlotDragToolFlags_None,
                                                          &is_pressed, &is_hovered, &is_held);
                            if (is_hovered && !is_held)
                                ImGui::SetTooltip("Drag to bend the curve");
                            is_interacting_with_points |= is_pressed || is_held || is_hovered;
                            modified |= is_held;

                            if (is_held) {
                                p.x = std::clamp(p.x, points[i].x + CURVE_POINTS_MARGIN,
                                                 i + 1 < points.size()
                                                     ? points[i + 1].x - CURVE_POINTS_MARGIN
                                                     : 1000);
                            }
                        }
                    }
                }
            }

            static ImVec2 mouse_pos = {0, 0};
            if (ImGui::IsMouseClicked(0)) {
                mouse_pos = ImGui::GetMousePos();
            }

            if (ImGui::IsMouseReleased(0) && !is_interacting_with_points && !ImGui::IsMouseDragging(0) && !
                ImPlot::GetCurrentPlot()->Held && mouse_pos == ImGui::GetMousePos() && ImPlot::IsPlotHovered()) {
                auto m_pos = ImPlot::GetPlotMousePos();

                int best_idx = -1;
                if (points.size() >= 1) {
                    for (int i = points.size() - 1; i >= 0; i--) {
                        if (points[i].x < m_pos.x) {
                            best_idx = i;
                            break;
                        }
                    }
                }

                points.insert(points.begin() + best_idx + 1, static_cast<Ex_Vec2>(m_pos));

                if (points.size() > 1) {
                    if (best_idx == -1) {
                        control_points.insert(control_points.begin(), {
                                                  m_pos + ImPlotPoint(4, 0), points[1] - ImPlotPoint(4, 0)
                                              });
                    } else if (points.size() >= 2 && best_idx >= 0 && static_cast<size_t>(best_idx) + 2 == points.size()) {
                        // points.size() - 2 because we changed points' size right before
                        control_points.insert(control_points.begin() + best_idx, {
                                                  points[best_idx] + ImPlotPoint(4, 0), m_pos - ImPlotPoint(4, 0)
                                              });
                        // std::swap(control_points[best_idx][0], control_points[best_idx][1]);
                        // control_points[best_idx][0] = points[best_idx] + ImPlotPoint(10, 0);
                    } else {
                        auto cur_point = points[best_idx + 1];
                        auto prev_point = points[best_idx] - cur_point;
                        auto next_point = points[best_idx + 2] - cur_point;

                        auto len_prev = std::sqrt(ImLengthSqr(prev_point));
                        auto len_next = std::sqrt(ImLengthSqr(next_point));
                        auto dir = (len_next > 1e-6f) ? (next_point * (len_prev / len_next) - prev_point) : ImVec2(1, 0);
                        auto dir_len = std::sqrt(ImLengthSqr(dir));
                        dir = (dir_len > 1e-6f) ? (dir / dir_len) : ImVec2(1, 0);

                        control_points.insert(control_points.begin() + best_idx, {
                                                  m_pos + (-dir * (len_prev / 3)), m_pos + dir * (len_next / 3)
                                              });

                        std::swap(control_points[best_idx][0], control_points[best_idx + 1][0]);
                        std::swap(control_points[best_idx + 1][0], control_points[best_idx][1]);
                    }

                    params[selected_mode].customCurve.ApplyCurveConstraints();
                }

                modified = true;
            }

            if (modified) {
                params[selected_mode].customCurve.ApplyCurveConstraints();
                params[selected_mode].lutSize = params[selected_mode].customCurve.ExportCurveToLUT(
                    params[selected_mode].lutDataX, params[selected_mode].lutDataY);
                params[selected_mode].customCurve.UpdateLUT();
                functions[selected_mode].PreCacheFunc();
            }

            // Draw the curve
            if (points.size() > 1) {
                const size_t expected_lut = (points.size() - 1) * BEZIER_FRAG_SEGMENTS;
                if (params[selected_mode].customCurve.LUT_points.size() < expected_lut)
                    params[selected_mode].customCurve.UpdateLUT();
                if (params[selected_mode].customCurve.LUT_points.size() >= expected_lut) {
                    ImPlotSpec bez_spec = active_line_spec;
                    bez_spec.Stride = sizeof(ImPlotPoint);
                    ImPlot::PlotLine("##bez", &params[selected_mode].customCurve.LUT_points[0].x,
                                     &params[selected_mode].customCurve.LUT_points[0].y,
                                     expected_lut, bez_spec);
                }

                if (show_custom_curve_LUT_points) {
                    ImPlotSpec scatter_point_spec;
                    scatter_point_spec.Marker = ImPlotMarker_Auto;
                    scatter_point_spec.MarkerSize = 2;
                    scatter_point_spec.LineColor = ImVec4(196/255.f,120/255.f,95/255.f, 1);
                    // Draw LUT points
                    ImPlot::PlotScatterG("LUT points", [](int idx, void *ud) {
                        auto params = static_cast<Parameters *>(ud);
                        double x = params->lutDataX[idx] / params->preScale;
                        double y = params->lutDataY[idx];
                        return ImPlotPoint(x, y);
                    }, &params[selected_mode], params[selected_mode].lutSize, scatter_point_spec);

                    if (params[selected_mode].useAnisotropy) {
                        ImPlotSpec spec;
                        spec.LineColor = ImVec4(0.3, 0.3, 0.8, 1);
                        spec.LineWeight = 2;

                        ImPlot::PlotLine("Active Mode Y##ActivePlotY", functions[selected_mode].values_y, PLOT_POINTS,
                                         functions[selected_mode].x_stride, 0, spec);
                    }
                }
            }

            // ImPlot::PlotLine("##ActivePlot", functions[selected_mode].values, PLOT_POINTS,
            //              functions[selected_mode].x_stride);

            last_held_point = held_point;
        } else {
            if (params[selected_mode].useAnisotropy) {
                ImPlotSpec spec;
                spec.LineColor = ImVec4(0.3, 0.3, 0.8, 1);
                spec.LineWeight = 2;
                ImPlot::PlotLine("Active Mode Y##ActivePlotY", functions[selected_mode].values_y, PLOT_POINTS,
                                 functions[selected_mode].x_stride, 0, spec);
            }

            ImPlot::PlotLine("##ActivePlot", functions[selected_mode].values, PLOT_POINTS,
                             functions[selected_mode].x_stride, 0, active_line_spec);
        }

        ImPlotSpec scatter_point_spec;
        scatter_point_spec.Flags = ImPlotItemFlags_NoFit;
        scatter_point_spec.Marker = ImPlotMarker_Circle;
        scatter_point_spec.MarkerSize = 4;
        scatter_point_spec.FillColor = ImVec4(200 / 255.f, 140 / 255.f, 110 / 255.f, 1);
        scatter_point_spec.MarkerLineColor = ImVec4(200 / 255.f, 140 / 255.f, 110 / 255.f, 1); // This does nothing
        ImPlot::PlotScatterG("Mouse Speed", [](int, void *data) { return *static_cast<ImPlotPoint *>(data); },
                             &mousePoint_main, 1, scatter_point_spec);

        scatter_point_spec.FillColor = ImVec4(180 / 255.f, 70 / 255.f, 80 / 255.f, 1);
        scatter_point_spec.MarkerLineColor = ImVec4(180 / 255.f, 70 / 255.f, 80 / 255.f, 1); // This does nothing
        ImPlot::PlotScatterG("Mouse Top Speed", [](int, void *data) { return *static_cast<ImPlotPoint *>(data); },
                             &mousePoint_topSpeed, 1, scatter_point_spec);

        if (hovered_mode != -1 && selected_mode != hovered_mode) {
            ImPlotSpec spec;
            spec.Flags = ImPlotItemFlags_NoFit;
            spec.LineColor = ImVec4(0.7, 0.7, 0.3, 1);
            spec.LineWeight = 1;
            ImPlot::PlotLine("##Hovered Function", functions[hovered_mode].values, PLOT_POINTS,
                             functions[hovered_mode].x_stride, 0, spec);
        }

        ImPlot::EndPlot();
    }

    /* ---------------------------- BOTTOM BUTTONS ---------------------------- */
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 10});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10, 10});
    const Parameters &edited = params[selected_mode];
    std::optional<std::string> refusal = ProfilesGui::Refusal(edited);
    std::string edit_problem = selected_mode == AccelMode_Lut && edited.lutSize == 0
                                   ? "The lookup table is empty: enter its points and press Use table"
                               : refusal ? *refusal
                               : !functions[selected_mode].isValid ? "These values do not make a valid curve"
                                                                   : std::string();
    const std::string offline_problem = ProfilesGui::Unavailable();
    std::string blocked = !offline_problem.empty() ? offline_problem : edit_problem;
    if (ImGui::BeginChild("EndButtons", ImVec2(-1, -status_height), ImGuiChildFlags_FrameStyle)) {
        ImGui::PopStyleColor();

        ImGui::SetWindowFontScale(1.2f);
        auto explain = [&](const char *done, const std::string &blocker) {
            ProfilesGui::HoverHint("%s", !blocker.empty() ? blocker.c_str() : done);
        };
        float third = avail.x / 3 - (ImGui::GetStyle().ItemSpacing.x * 2);
        auto colored = [](bool active, float saturation, float value, float hue, const char *label, ImVec2 size) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImColor::HSV(hue, saturation, value).Value);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  ImColor::HSV(hue, saturation * 0.92f, std::min(1.0f, value * 1.08f)).Value);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                                  ImColor::HSV(hue, saturation * 0.87f, std::min(1.0f, value * 1.13f)).Value);
            ImGui::BeginDisabled(!active);
            bool pressed = ImGui::Button(label, size);
            ImGui::EndDisabled();
            ImGui::PopStyleColor(3);
            return pressed;
        };

        bool can_reset = !ProfilesGui::Saved();
        if (colored(can_reset, can_reset ? 0.78f : 0.0f, can_reset ? 0.78f : 0.30f, 0.975f, "Reset", {third, -1}))
            ProfilesGui::ResetEdited(LoadIntoEditor);
        ProfilesGui::HoverHint("%s", can_reset ? (!offline_problem.empty()
                                                      ? "Discard edits and reload saved file (backend offline)"
                                                      : "Discard edits and reload saved file")
                                               : "Matches saved file");

        ImGui::SameLine();

        bool can_apply = blocked.empty() && !ProfilesGui::Applied();
        if (colored(can_apply, can_apply ? 0.78f : 0.0f, can_apply ? 0.78f : 0.30f, 0.6f, "Apply", {third, -1}))
            ProfilesGui::ApplyEdited(edited);
        explain(can_apply ? "Apply to backend without saving to disk"
                          : "Matches active profile in backend",
                blocked);

        ImGui::SameLine();

        bool curve_valid = edit_problem.empty();
        bool can_save = curve_valid && !ProfilesGui::Saved();
        const float split_gap = 2.0f;
        const float drop_w = std::clamp(ImGui::GetContentRegionAvail().y, 34.0f, 44.0f);
        const float save_w = std::max(40.0f, ImGui::GetContentRegionAvail().x - drop_w - split_gap);
        const float save_left_x = ImGui::GetCursorScreenPos().x;
        const float save_top_y = ImGui::GetCursorScreenPos().y;
        if (colored(can_save, can_save ? 0.78f : 0.0f, can_save ? 0.78f : 0.30f, 0.3f, "Save", {save_w, -1}))
            ProfilesGui::SaveEdited(edited);
        std::string save_tip =
            "Save " + ProfilesGui::CurrentTarget() +
            (offline_problem.empty() ? " to disk and apply to backend" : " to disk (backend offline)");
        explain(can_save ? save_tip.c_str() : "No unsaved changes", edit_problem);

        ImGui::SameLine(0, split_gap);
        bool open_save_more =
            colored(curve_valid, can_save ? 0.78f : 0.0f, can_save ? 0.68f : (curve_valid ? 0.36f : 0.30f), 0.3f,
                    "##SaveMore", {drop_w, -1});
        const float save_right_x = ImGui::GetItemRectMax().x;
        {
            ImVec2 b_min = ImGui::GetItemRectMin();
            ImVec2 b_max = ImGui::GetItemRectMax();
            ImVec2 c((b_min.x + b_max.x) * 0.5f, (b_min.y + b_max.y) * 0.5f);
            float sz = std::min(b_max.x - b_min.x, b_max.y - b_min.y) * 0.16f;
            ImU32 col = ImGui::GetColorU32(curve_valid ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            ImVec2 pts[3] = {
                {c.x - sz, c.y - sz * 0.40f},
                {c.x, c.y + sz * 0.55f},
                {c.x + sz, c.y - sz * 0.40f},
            };
            ImGui::GetWindowDrawList()->AddPolyline(pts, 3, col, ImDrawFlags_None, 2.0f);
        }
        if (open_save_more)
            ProfilesGui::OpenSaveMenu();
        if (!ImGui::IsPopupOpen("SaveMenu"))
            explain("Save as a new profile or overwrite another profile", edit_problem);

        ImGui::SetWindowFontScale(1.f);
        ProfilesGui::SaveMenu(edited, LoadIntoEditor, save_left_x, save_right_x, save_top_y);
    } else
        ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    ImGui::EndChild();

    ImGui::EndGroup();

    ProfilesGui::StatusBar(edit_problem);

    ProfilesGui::Popups(params[selected_mode], load_into_editor);

    return 0;
}

static void RecacheMode(int mode) {
    functions[mode] = CachedFunction(((float) PLOT_X_RANGE) / PLOT_POINTS, &params[mode]);
    bool use_anisotropy = params[mode].useAnisotropy;
    params[mode].useAnisotropy = true;
    functions[mode].PreCacheFunc();
    params[mode].useAnisotropy = use_anisotropy;
}

void LoadIntoEditor(const Parameters &imported) {
    PLOT_X_RANGE = PLOT_X_DEFAULT_RANGE / (imported.preScale > 0 ? imported.preScale : 1);
    for (int mode = 1; mode < NUM_MODES; mode++) {
        Parameters base = mode == AccelMode_CustomCurve ? params[mode]
                                                        : Profiles::CurveDefaults(static_cast<AccelMode>(mode));
        base.accelMode = static_cast<AccelMode>(mode);
        Profiles::CarryGlobals(imported, base);
        params[mode] = base;
    }
    if (imported.accelMode > AccelMode_Current && imported.accelMode < NUM_MODES) {
        Parameters own = imported;
        if (imported.accelMode == AccelMode_CustomCurve && imported.customCurve.points.size() <= 1)
            own.customCurve = params[AccelMode_CustomCurve].customCurve;
        params[imported.accelMode] = own;
        selected_mode = imported.accelMode;
    }
    Parameters &custom = params[AccelMode_CustomCurve];
    custom.customCurve.ApplyCurveConstraints();
    custom.lutSize = custom.customCurve.ExportCurveToLUT(custom.lutDataX, custom.lutDataY);
    custom.customCurve.UpdateLUT();
    const Parameters &table = params[AccelMode_Lut];
    std::string text = table.lutSize > 0 ? DriverHelper::EncodeLutData(table.lutDataX, table.lutDataY, table.lutSize)
                                         : std::string();
    std::snprintf(LUT_user_data, sizeof(LUT_user_data), "%s", text.c_str());
    for (int mode = 1; mode < NUM_MODES; mode++)
        RecacheMode(mode);
    if (ProfilesGui::Live()) {
        params[0] = *ProfilesGui::Live();
        RecacheMode(0);
    }
}

void DroppedFilesCallback(GLFWwindow* /*window*/, int path_count, const char* paths[]) {
    GUI::Wake();
    g_active_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    if (path_count < 1)
        return;

    const auto* first_file = paths[0];
    const auto file_name_len = strlen(first_file);

    auto file_stream = std::ifstream(first_file);

    if (!file_stream.is_open()) {
        fprintf(stderr, "Failed to open file %s\n", first_file);
        ProfilesGui::Message("Cannot open " + std::string(first_file));
        return;
    }

    bool is_header_file =
        file_name_len >= 2 && first_file[file_name_len - 1] == 'h' && first_file[file_name_len - 2] == '.';
    const auto imported_params = ConfigHelper::ImportAny(file_stream, LUT_user_data, is_header_file);
    if (imported_params.has_value()) {
        LoadIntoEditor(imported_params.value());
    } else {
        /* The drop gives no other channel; a silent rejection looks like a
         * dropped file that did nothing. */
        ProfilesGui::Message(std::string(first_file) + " is not a YeetMouse config this GUI understands");
    }
}

static volatile std::sig_atomic_t g_want_close = 0;
static volatile std::sig_atomic_t g_want_raise = 0;

static void HandleGuiSignal(int sig) {
    if (sig == SIGTERM || sig == SIGINT) {
        if (g_want_close)
            _exit(0);
        g_want_close = 1;
    } else if (sig == SIGUSR1) {
        g_want_raise = 1;
    }
}

int main() {
    long existing_pid = 0;
    int lock_fd = Profiles::ClaimPidLock("yeetmouse-gui.pid", &existing_pid);
    if (lock_fd < 0) {
        if (existing_pid > 1)
            kill(static_cast<pid_t>(existing_pid), SIGUSR1);
        return 0;
    }

    std::optional<bool> saved_close = Profiles::ReadCloseToTray(Profiles::GuiConfigPath());
    bool tray_active = Profiles::RunningPid("yeetmouse-tray.pid") > 0;
    if (!saved_close && tray_active)
        Profiles::WriteCloseToTray(Profiles::GuiConfigPath(), true);
    g_close_to_tray = saved_close.value_or(tray_active);

    struct sigaction sa{};
    sa.sa_handler = HandleGuiSignal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGUSR1, &sa, nullptr);

    if (GUI::Setup(OnGui) != 0) {
        Profiles::ReleasePidLock(lock_fd, "yeetmouse-gui.pid");
        return 1;
    }
    ImPlot::CreateContext();

    ImGui::GetIO().IniFilename = nullptr;

    // Register file drag and drop
    glfwSetDropCallback(GUI::window, DroppedFilesCallback);

    ProfilesGui::Start(LoadIntoEditor);

    g_active_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (true) {
        if (g_want_close || glfwWindowShouldClose(GUI::window))
            break;
        if (g_want_raise) {
            g_want_raise = 0;
            GUI::Wake();
            g_active_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            glfwRestoreWindow(GUI::window);
            glfwFocusWindow(GUI::window);
        }
        bool idle = std::chrono::steady_clock::now() >= g_active_until;
        if (GUI::RenderFrame(idle))
            break;
    }

    bool tray_should_run = !g_want_close && !g_quit_with_tray && g_close_to_tray;
    bool stop_tray = !g_want_close && (g_quit_with_tray || !g_close_to_tray);

    Profiles::ReleasePidLock(lock_fd, "yeetmouse-gui.pid");
    GUI::ShutDown();

    if (tray_should_run) {
        if (Profiles::RunningPid("yeetmouse-tray.pid") <= 0)
            Profiles::LaunchCompanion("yeetmouse-tray");
    } else if (stop_tray) {
        if (long tray_pid = Profiles::RunningPid("yeetmouse-tray.pid"); tray_pid > 0)
            kill(static_cast<pid_t>(tray_pid), SIGTERM);
    }

    return 0;
}
