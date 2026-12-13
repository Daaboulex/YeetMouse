#ifndef YEETMOUSE_TRAY_MODEL_H
#define YEETMOUSE_TRAY_MODEL_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../gui/DriverBackend.h"
#include "../gui/Profiles.h"

namespace Tray {
    enum class VisualState { Offline, Paused, Claimed, Active };

    enum class ActionKind {
        None,
        OpenGui,
        TogglePause,
        ApplyProfileAll,
        AssignMouseDefault,
        AssignMouseProfile,
        DisableMouse,
        ReloadConfig,
        Quit,
    };

    struct MenuItem {
        int32_t id = 0;
        std::string label;
        bool enabled = true;
        bool visible = true;
        bool separator = false;
        bool checkable = false;
        bool radio = false;
        bool checked = false;
        ActionKind action = ActionKind::None;
        std::string profile;
        uint16_t vendor = 0;
        uint16_t product = 0;
        std::string uniq;
        std::string mouseName;
        std::vector<MenuItem> children;
    };

    struct Snapshot {
        VisualState state = VisualState::Offline;
        std::string iconName = "yeetmouse-tray-offline";
        std::string title = "YeetMouse";
        std::string summary;
        std::string tooltipBody;
        std::vector<MenuItem> items;
        std::string fingerprint;
    };

    inline const char *IconForState(VisualState state) {
        switch (state) {
            case VisualState::Active: return "yeetmouse-tray-active";
            case VisualState::Claimed: return "yeetmouse-tray-claimed";
            case VisualState::Paused: return "yeetmouse-tray-paused";
            case VisualState::Offline:
            default: return "yeetmouse-tray-offline";
        }
    }

    inline std::vector<Profiles::DeviceLine> BuildPausedLines(const Profiles::LiveStatus &status,
                                                              const std::vector<Profiles::DeviceLine> &configured) {
        std::vector<Profiles::DeviceLine> lines = configured;
        for (Profiles::DeviceLine &line : lines)
            line.profile = Profiles::Disabled;
        for (const Profiles::LiveMouse &mouse : status.mice) {
            auto listed = [&](const Profiles::DeviceLine &line) {
                if (!mouse.uniq.empty() && line.uniq == mouse.uniq)
                    return true;
                return line.vendor == mouse.vendor && line.product == mouse.product &&
                       (mouse.uniq.empty() || line.uniq.empty());
            };
            bool exists = false;
            for (const Profiles::DeviceLine &line : lines)
                exists |= listed(line);
            if (!exists) {
                Profiles::DeviceLine entry;
                entry.vendor = mouse.vendor;
                entry.product = mouse.product;
                entry.profile = Profiles::Disabled;
                entry.uniq = mouse.uniq;
                entry.name = mouse.name;
                lines.push_back(entry);
            }
        }
        return lines;
    }

    inline Snapshot BuildSnapshot(const std::optional<Profiles::LiveStatus> &status,
                                  const std::string &backendLabel, const std::string &statusProblem,
                                  const std::vector<std::string> &profiles,
                                  const std::vector<Profiles::DeviceLine> &configured, bool paused,
                                  bool guiVisible = false) {
        Snapshot snap;
        if (!status) {
            snap.state = VisualState::Offline;
            snap.iconName = IconForState(snap.state);
            snap.summary = "Backend offline";
            snap.tooltipBody = statusProblem.empty() ? "No active kernel module or daemon" : statusProblem;
        } else {
            bool any_claimed = !status->claims.empty();
            for (const Profiles::LiveMouse &mouse : status->mice)
                any_claimed |= mouse.claimed;
            if (paused)
                snap.state = VisualState::Paused;
            else if (any_claimed)
                snap.state = VisualState::Claimed;
            else
                snap.state = VisualState::Active;
            snap.iconName = IconForState(snap.state);

            if (paused) {
                snap.summary = "Paused (raw pass-through)";
            } else if (any_claimed && !status->claims.empty()) {
                snap.summary = backendLabel + " · Override: " + status->claims.back();
            } else if (status->mice.empty()) {
                snap.summary = backendLabel + " · No mouse";
            } else if (status->mice.size() == 1) {
                const Profiles::LiveMouse &mouse = status->mice.front();
                std::string prof = mouse.disabled      ? "Disabled"
                                   : mouse.profile.empty() ? "Default"
                                                           : mouse.profile;
                snap.summary = mouse.name + ": " + prof;
            } else {
                snap.summary = backendLabel + " · " + std::to_string(status->mice.size()) + " mice";
            }

            snap.tooltipBody = backendLabel;
            if (paused)
                snap.tooltipBody += " (paused)";
            for (const Profiles::LiveMouse &mouse : status->mice) {
                std::string prof = mouse.disabled      ? "Disabled"
                                   : mouse.profile.empty() ? "Default"
                                                           : mouse.profile;
                if (mouse.claimed)
                    prof += " (override)";
                snap.tooltipBody += "\n" + mouse.name + ": " + prof;
            }
            if (status->defaultRefused)
                snap.tooltipBody += "\nWarning: " + *status->defaultRefused;
        }

        int32_t next_id = 1;
        auto push_sep = [&](std::vector<MenuItem> &dest) {
            MenuItem sep;
            sep.id = next_id++;
            sep.separator = true;
            dest.push_back(sep);
        };

        MenuItem header;
        header.id = next_id++;
        header.label = snap.summary;
        header.enabled = false;
        snap.items.push_back(header);
        push_sep(snap.items);

        MenuItem pause_item;
        pause_item.id = next_id++;
        pause_item.label = "Pause Acceleration";
        pause_item.enabled = status.has_value();
        pause_item.checkable = true;
        pause_item.checked = paused;
        pause_item.action = ActionKind::TogglePause;
        snap.items.push_back(pause_item);

        std::string all_active;
        if (status && !paused)
            all_active = Profiles::LaunchTarget(*status);
        bool uniform_profile = false;
        if (status && !paused && !status->mice.empty()) {
            bool all_same = true;
            bool first = true;
            std::string chosen;
            for (const Profiles::LiveMouse &mouse : status->mice) {
                if (mouse.disabled || mouse.claimed) {
                    all_same = false;
                    break;
                }
                if (first) {
                    chosen = mouse.profile;
                    first = false;
                } else if (mouse.profile != chosen) {
                    all_same = false;
                    break;
                }
            }
            if (all_same && !first) {
                uniform_profile = true;
                all_active = chosen;
            }
        }

        MenuItem profile_menu;
        profile_menu.id = next_id++;
        profile_menu.label = "Apply Profile to Mice";
        profile_menu.enabled = status.has_value() && !status->mice.empty();

        MenuItem def_item;
        def_item.id = next_id++;
        def_item.label = "Default";
        def_item.radio = true;
        def_item.checked = uniform_profile && all_active.empty();
        def_item.action = ActionKind::ApplyProfileAll;
        profile_menu.children.push_back(def_item);

        for (const std::string &name : profiles) {
            MenuItem p_item;
            p_item.id = next_id++;
            p_item.label = name;
            p_item.radio = true;
            p_item.checked = uniform_profile && all_active == name;
            p_item.action = ActionKind::ApplyProfileAll;
            p_item.profile = name;
            profile_menu.children.push_back(p_item);
        }
        snap.items.push_back(profile_menu);

        if (status && !status->mice.empty()) {
            MenuItem mice_menu;
            mice_menu.id = next_id++;
            mice_menu.label = "Connected Mice";
            for (const Profiles::LiveMouse &mouse : status->mice) {
                const Profiles::DeviceLine *own = nullptr;
                for (const Profiles::DeviceLine &line : configured) {
                    if (!mouse.uniq.empty() && line.uniq == mouse.uniq) {
                        own = &line;
                        break;
                    }
                    if (!own && line.vendor == mouse.vendor && line.product == mouse.product &&
                        (mouse.uniq.empty() || line.uniq.empty()))
                        own = &line;
                }
                std::string current = own ? own->profile : "";

                MenuItem sub;
                sub.id = next_id++;
                sub.label = mouse.name + " (" + Profiles::DeviceId(mouse.vendor, mouse.product) + ")";

                MenuItem m_def;
                m_def.id = next_id++;
                m_def.label = "Default";
                m_def.radio = true;
                m_def.checked = !paused && current.empty();
                m_def.action = ActionKind::AssignMouseDefault;
                m_def.vendor = mouse.vendor;
                m_def.product = mouse.product;
                m_def.uniq = mouse.uniq;
                m_def.mouseName = mouse.name;
                sub.children.push_back(m_def);

                for (const std::string &name : profiles) {
                    MenuItem m_prof;
                    m_prof.id = next_id++;
                    m_prof.label = name;
                    m_prof.radio = true;
                    m_prof.checked = !paused && current == name;
                    m_prof.action = ActionKind::AssignMouseProfile;
                    m_prof.profile = name;
                    m_prof.vendor = mouse.vendor;
                    m_prof.product = mouse.product;
                    m_prof.uniq = mouse.uniq;
                    m_prof.mouseName = mouse.name;
                    sub.children.push_back(m_prof);
                }

                MenuItem m_dis;
                m_dis.id = next_id++;
                m_dis.label = "Disabled";
                m_dis.radio = true;
                m_dis.checked = paused || current == Profiles::Disabled;
                m_dis.action = ActionKind::DisableMouse;
                m_dis.vendor = mouse.vendor;
                m_dis.product = mouse.product;
                m_dis.uniq = mouse.uniq;
                m_dis.mouseName = mouse.name;
                sub.children.push_back(m_dis);

                mice_menu.children.push_back(sub);
            }
            snap.items.push_back(mice_menu);
        }

        push_sep(snap.items);

        MenuItem reload_item;
        reload_item.id = next_id++;
        reload_item.label = "Reload Config";
        reload_item.action = ActionKind::ReloadConfig;
        snap.items.push_back(reload_item);

        MenuItem open_item;
        open_item.id = next_id++;
        open_item.label = guiVisible ? "Hide YeetMouse" : "Show YeetMouse";
        open_item.action = ActionKind::OpenGui;
        snap.items.push_back(open_item);

        push_sep(snap.items);

        MenuItem quit_item;
        quit_item.id = next_id++;
        quit_item.label = "Quit YeetMouse";
        quit_item.action = ActionKind::Quit;
        snap.items.push_back(quit_item);

        snap.fingerprint = snap.iconName + "|" + snap.summary + "|" + snap.tooltipBody + "|p=" +
                           (paused ? "1" : "0") + "|v=" + (guiVisible ? "1" : "0");
        for (const std::string &name : profiles)
            snap.fingerprint += "|P:" + name;
        for (const Profiles::DeviceLine &line : configured)
            snap.fingerprint += "|D:" + Profiles::DeviceId(line.vendor, line.product) + ":" + line.profile + ":" +
                                line.uniq;
        return snap;
    }

    inline const MenuItem *FindItem(const std::vector<MenuItem> &items, int32_t id) {
        for (const MenuItem &item : items) {
            if (item.id == id)
                return &item;
            if (const MenuItem *child = FindItem(item.children, id))
                return child;
        }
        return nullptr;
    }
}

#endif
