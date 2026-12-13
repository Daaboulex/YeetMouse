#include "TrayModel.h"

#include <systemd/sd-bus.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <signal.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
    constexpr const char *SniPath = "/StatusNotifierItem";
    constexpr const char *SniIface = "org.kde.StatusNotifierItem";
    constexpr const char *MenuPath = "/MenuBar";
    constexpr const char *MenuIface = "com.canonical.dbusmenu";
    constexpr const char *WatcherService = "org.kde.StatusNotifierWatcher";
    constexpr const char *WatcherPath = "/StatusNotifierWatcher";

    volatile std::sig_atomic_t g_quit = 0;

    void HandleSignal(int) {
        g_quit = 1;
    }

    struct TrayApp {
        sd_bus *bus = nullptr;
        std::string serviceName;
        std::string iconThemeDir;
        std::string guiBinary = "yeetmouse";
        bool paused = false;
        pid_t guiPid = 0;
        std::chrono::steady_clock::time_point lastGuiLaunch{};
        uint32_t menuRevision = 1;
        Tray::Snapshot snapshot;
    };

    std::string FindIconThemeDir() {
        std::error_code ec;
        std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec) {
            std::filesystem::path share = exe.parent_path().parent_path() / "share";
            // Plasma's StatusNotifierItemSource requires IconThemePath to end in "icons"
            // (<app>/icons) so root SVGs resolve without an external index.theme.
            std::filesystem::path flat = share / "yeetmouse" / "icons";
            if (std::filesystem::exists(flat / "yeetmouse-tray-active.svg", ec))
                return flat.string();
            std::filesystem::path bundled = share / "icons";
            if (std::filesystem::exists(bundled / "hicolor" / "scalable" / "status" / "yeetmouse-tray-active.svg", ec))
                return bundled.string();
        }
        return {};
    }

    std::string FindGuiBinary() {
        std::error_code ec;
        std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec) {
            std::filesystem::path sibling = exe.parent_path() / "yeetmouse";
            if (std::filesystem::exists(sibling, ec))
                return sibling.string();
        }
        return "yeetmouse";
    }

    std::string RuntimeGuiPath(const char *name) {
        const char *dir = std::getenv("XDG_RUNTIME_DIR");
        if (dir && dir[0] != '\0')
            return std::string(dir) + "/" + name;
        return "/tmp/" + std::string(name) + "-" + std::to_string(static_cast<long>(getuid()));
    }

    pid_t RunningGuiPid(TrayApp &app) {
        if (app.guiPid > 1 && kill(app.guiPid, 0) == 0)
            return app.guiPid;
        app.guiPid = 0;
        FILE *fp = std::fopen(RuntimeGuiPath("yeetmouse-gui.pid").c_str(), "r");
        if (!fp)
            return 0;
        long pid = 0;
        int matched = std::fscanf(fp, "%ld", &pid);
        std::fclose(fp);
        if (matched == 1 && pid > 1 && kill(static_cast<pid_t>(pid), 0) == 0) {
            app.guiPid = static_cast<pid_t>(pid);
            return app.guiPid;
        }
        return 0;
    }

    bool IsGuiVisible(TrayApp &app) {
        return RunningGuiPid(app) > 0;
    }

    void ToggleGui(TrayApp &app) {
        if (pid_t existing = RunningGuiPid(app); existing > 0) {
            kill(existing, SIGTERM);
            for (int i = 0; i < 20 && kill(existing, 0) == 0; i++)
                usleep(10000);
            if (kill(existing, 0) == 0)
                kill(existing, SIGTERM);
            app.guiPid = 0;
            return;
        }
        auto now = std::chrono::steady_clock::now();
        if (app.lastGuiLaunch.time_since_epoch().count() != 0 &&
            now - app.lastGuiLaunch < std::chrono::milliseconds(500)) {
            return;
        }
        app.lastGuiLaunch = now;
        pid_t pid = fork();
        if (pid == 0) {
            setsid();
            execl(app.guiBinary.c_str(), "yeetmouse", static_cast<char *>(nullptr));
            execlp("yeetmouse", "yeetmouse", static_cast<char *>(nullptr));
            _exit(127);
        }
        if (pid > 0)
            app.guiPid = pid;
    }

    /* Fallback 22x22 ARGB32 icon bytes for bars without theme lookup support. */
    std::array<uint8_t, 22 * 22 * 4> BuildFallbackPixmap(Tray::VisualState state) {
        std::array<uint8_t, 22 * 22 * 4> px{};
        auto blend = [&](int x, int y, uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
            if (x < 0 || x >= 22 || y < 0 || y >= 22 || a == 0)
                return;
            std::size_t idx = static_cast<std::size_t>((y * 22 + x) * 4);
            px[idx + 0] = a;
            px[idx + 1] = static_cast<uint8_t>((static_cast<unsigned>(r) * a) / 255);
            px[idx + 2] = static_cast<uint8_t>((static_cast<unsigned>(g) * a) / 255);
            px[idx + 3] = static_cast<uint8_t>((static_cast<unsigned>(b) * a) / 255);
        };
        uint8_t mr = 239, mg = 240, mb = 241, ma = 255;
        uint8_t ar = 236, ag = 64, ab = 103;
        if (state == Tray::VisualState::Claimed) {
            ar = 246;
            ag = 116;
            ab = 0;
        } else if (state == Tray::VisualState::Paused) {
            ma = 145;
            ar = 246;
            ag = 116;
            ab = 0;
        } else if (state == Tray::VisualState::Offline) {
            ma = 120;
            ar = 218;
            ag = 68;
            ab = 83;
        }

        for (int y = 0; y < 22; y++) {
            for (int x = 0; x < 22; x++) {
                float fx = static_cast<float>(x) + 0.5f;
                float fy = static_cast<float>(y) + 0.5f;
                // Square 1:1 T2 mouse outline centered at x=9.5, y=10 (half-w=5, half-h=8, rx=5)
                float qx = std::max(std::abs(fx - 9.5f) - 0.0f, 0.0f);
                float qy = std::max(std::abs(fy - 10.0f) - 3.0f, 0.0f);
                float md = std::hypot(qx, qy) - 4.8f;
                if (std::abs(md) < 0.85f) {
                    float cov = std::clamp(1.0f - std::abs(md) / 0.85f, 0.0f, 1.0f);
                    blend(x, y, static_cast<uint8_t>(cov * static_cast<float>(ma)), mr, mg, mb);
                }
                if (fx >= 8.6f && fx <= 10.4f && fy >= 4.8f && fy <= 8.4f)
                    blend(x, y, ma, mr, mg, mb);

                if (state == Tray::VisualState::Active || state == Tray::VisualState::Claimed) {
                    float t = std::clamp((fx - 5.0f) / 13.7f, 0.0f, 1.0f);
                    if (fx >= 5.0f && fx <= 19.0f) {
                        float cy = 19.5f - 12.0f * std::pow(t, 2.3f);
                        float d = std::abs(fy - cy);
                        if (d < 1.15f) {
                            float cov = std::clamp(1.0f - d / 1.15f, 0.0f, 1.0f);
                            blend(x, y, static_cast<uint8_t>(cov * 255.0f), ar, ag, ab);
                        }
                    }
                    if (state == Tray::VisualState::Claimed && std::hypot(fx - 17.5f, fy - 17.5f) <= 2.1f)
                        blend(x, y, 255, ar, ag, ab);
                } else if (state == Tray::VisualState::Paused) {
                    if (((fx >= 13.0f && fx <= 14.8f) || (fx >= 16.2f && fx <= 18.0f)) && fy >= 13.5f && fy <= 19.3f)
                        blend(x, y, 255, ar, ag, ab);
                } else {
                    float d1 = std::abs((fy - 16.2f) - (fx - 15.2f));
                    float d2 = std::abs((fy - 16.2f) + (fx - 15.2f));
                    if (fx >= 12.8f && fx <= 17.6f && fy >= 13.8f && fy <= 18.6f && std::min(d1, d2) < 1.05f)
                        blend(x, y, 255, ar, ag, ab);
                }
            }
        }
        return px;
    }

    void RefreshSnapshot(TrayApp &app, bool emitSignals) {
        std::optional<Profiles::LiveStatus> status;
        std::string problem;
        try {
            status = Profiles::DriverStatus();
        } catch (const Profiles::Refused &refused) {
            problem = refused.what();
        }
        std::vector<std::string> profiles;
        try {
            profiles = Profiles::ProfileNames(Profiles::Root);
        } catch (const Profiles::Refused &) {
        }
        std::vector<Profiles::DeviceLine> configured;
        try {
            configured = Profiles::LoadDevicesFile(Profiles::Root);
        } catch (const Profiles::Refused &) {
        }
        std::string backend = Profiles::Backend::Describe().status_label;
        Tray::Snapshot next =
            Tray::BuildSnapshot(status, backend, problem, profiles, configured, app.paused, IsGuiVisible(app));
        bool changed = next.fingerprint != app.snapshot.fingerprint;
        app.snapshot = std::move(next);
        if (changed) {
            app.menuRevision++;
            if (emitSignals && app.bus) {
                sd_bus_emit_signal(app.bus, SniPath, SniIface, "NewIcon", "");
                sd_bus_emit_signal(app.bus, SniPath, SniIface, "NewToolTip", "");
                sd_bus_emit_signal(app.bus, SniPath, SniIface, "NewStatus", "s", "Active");
                sd_bus_emit_signal(app.bus, MenuPath, MenuIface, "LayoutUpdated", "ui", app.menuRevision, 0);
            }
        }
    }

    void AssignConnectedProfile(TrayApp &app, const std::string &profile) {
        try {
            Profiles::LiveStatus status = Profiles::DriverStatus();
            Profiles::SetupLock lock(Profiles::Root);
            if (profile.empty()) {
                std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
                for (const Profiles::LiveMouse &mouse : status.mice) {
                    auto match = std::find_if(lines.begin(), lines.end(), [&](const Profiles::DeviceLine &line) {
                        if (!mouse.uniq.empty() && line.uniq == mouse.uniq)
                            return true;
                        return line.vendor == mouse.vendor && line.product == mouse.product &&
                               (mouse.uniq.empty() || line.uniq.empty());
                    });
                    if (match != lines.end())
                        lines = Profiles::ForgetDevice(Profiles::Root, match->vendor, match->product, match->uniq);
                }
                Profiles::DriverApplyDevices(Profiles::Root, lines);
            } else {
                Parameters defaults = Profiles::LoadDefaultFile(Profiles::DefaultPath);
                std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
                for (const Profiles::LiveMouse &mouse : status.mice) {
                    if (mouse.claimed)
                        continue;
                    std::vector<std::string> settings;
                    for (const Profiles::DeviceLine &line : lines) {
                        bool same = !mouse.uniq.empty() ? line.uniq == mouse.uniq
                                                        : (line.vendor == mouse.vendor && line.product == mouse.product);
                        if (same && !line.disabled()) {
                            settings = {"preScale=" + DriverHelper::FormatDriverNumber(line.preScale),
                                        "minTime=" + DriverHelper::FormatDriverNumber(line.minTime),
                                        "maxTime=" + DriverHelper::FormatDriverNumber(line.maxTime),
                                        std::string("fixedTime=") + (line.fixedTime ? "1" : "0")};
                            break;
                        }
                    }
                    lines = Profiles::AssignDevice(Profiles::Root, defaults, mouse.vendor, mouse.product, profile,
                                                   settings, mouse.uniq, mouse.name);
                }
                Profiles::DriverApplyDevices(Profiles::Root, lines);
            }
            app.paused = false;
        } catch (const Profiles::Refused &) {
        }
        RefreshSnapshot(app, true);
    }

    void TogglePause(TrayApp &app) {
        try {
            if (!app.paused) {
                Profiles::LiveStatus status = Profiles::DriverStatus();
                std::vector<Profiles::DeviceLine> configured = Profiles::LoadDevicesFile(Profiles::Root);
                Profiles::DriverSetDevices(Tray::BuildPausedLines(status, configured));
                app.paused = true;
            } else {
                Profiles::DriverApplyDevices(Profiles::Root, Profiles::LoadDevicesFile(Profiles::Root));
                app.paused = false;
            }
        } catch (const Profiles::Refused &) {
        }
        RefreshSnapshot(app, true);
    }

    void ExecuteMenuAction(TrayApp &app, const Tray::MenuItem &item) {
        switch (item.action) {
            case Tray::ActionKind::OpenGui:
                ToggleGui(app);
                RefreshSnapshot(app, true);
                return;
            case Tray::ActionKind::TogglePause:
                TogglePause(app);
                return;
            case Tray::ActionKind::ApplyProfileAll:
                AssignConnectedProfile(app, item.profile);
                return;
            case Tray::ActionKind::AssignMouseDefault:
                try {
                    Profiles::SetupLock lock(Profiles::Root);
                    Profiles::DriverApplyDevices(
                        Profiles::Root, Profiles::ForgetDevice(Profiles::Root, item.vendor, item.product, item.uniq));
                    app.paused = false;
                } catch (const Profiles::Refused &) {
                }
                RefreshSnapshot(app, true);
                return;
            case Tray::ActionKind::AssignMouseProfile:
            case Tray::ActionKind::DisableMouse:
                try {
                    Profiles::SetupLock lock(Profiles::Root);
                    Parameters defaults = Profiles::LoadDefaultFile(Profiles::DefaultPath);
                    std::string target =
                        item.action == Tray::ActionKind::DisableMouse ? Profiles::Disabled : item.profile;
                    Profiles::DriverApplyDevices(
                        Profiles::Root,
                        Profiles::AssignDevice(Profiles::Root, defaults, item.vendor, item.product, target, {},
                                               item.uniq, item.mouseName));
                    app.paused = false;
                } catch (const Profiles::Refused &) {
                }
                RefreshSnapshot(app, true);
                return;
            case Tray::ActionKind::ReloadConfig:
                try {
                    Profiles::DriverLoadAll(Profiles::Root);
                    app.paused = false;
                } catch (const Profiles::Refused &) {
                }
                RefreshSnapshot(app, true);
                return;
            case Tray::ActionKind::Quit:
                g_quit = 1;
                return;
            case Tray::ActionKind::None:
            default:
                return;
        }
    }

    int AppendVariantString(sd_bus_message *m, const char *key, const char *value) {
        int r = sd_bus_message_open_container(m, 'e', "sv");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "s", key);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(m, 'v', "s");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "s", value);
        if (r < 0)
            return r;
        r = sd_bus_message_close_container(m);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(m);
    }

    int AppendVariantBool(sd_bus_message *m, const char *key, int value) {
        int r = sd_bus_message_open_container(m, 'e', "sv");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "s", key);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(m, 'v', "b");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "b", value);
        if (r < 0)
            return r;
        r = sd_bus_message_close_container(m);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(m);
    }

    int AppendVariantInt(sd_bus_message *m, const char *key, int32_t value) {
        int r = sd_bus_message_open_container(m, 'e', "sv");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "s", key);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(m, 'v', "i");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "i", value);
        if (r < 0)
            return r;
        r = sd_bus_message_close_container(m);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(m);
    }

    int AppendMenuItemProperties(sd_bus_message *m, const Tray::MenuItem &item) {
        int r = sd_bus_message_open_container(m, 'a', "{sv}");
        if (r < 0)
            return r;
        if (item.separator) {
            r = AppendVariantString(m, "type", "separator");
            if (r < 0)
                return r;
        } else {
            r = AppendVariantString(m, "label", item.label.c_str());
            if (r < 0)
                return r;
            r = AppendVariantBool(m, "enabled", item.enabled ? 1 : 0);
            if (r < 0)
                return r;
            if (item.checkable || item.radio) {
                r = AppendVariantString(m, "toggle-type", item.radio ? "radio" : "checkmark");
                if (r < 0)
                    return r;
                r = AppendVariantInt(m, "toggle-state", item.checked ? 1 : 0);
                if (r < 0)
                    return r;
            }
            if (!item.children.empty()) {
                r = AppendVariantString(m, "children-display", "submenu");
                if (r < 0)
                    return r;
            }
        }
        r = AppendVariantBool(m, "visible", item.visible ? 1 : 0);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(m);
    }

    int AppendMenuNode(sd_bus_message *m, const Tray::MenuItem &item, int32_t depth) {
        int r = sd_bus_message_open_container(m, 'r', "ia{sv}av");
        if (r < 0)
            return r;
        r = sd_bus_message_append(m, "i", item.id);
        if (r < 0)
            return r;
        r = AppendMenuItemProperties(m, item);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(m, 'a', "v");
        if (r < 0)
            return r;
        if (depth != 0 && !item.children.empty()) {
            int32_t child_depth = depth > 0 ? depth - 1 : -1;
            for (const Tray::MenuItem &child : item.children) {
                r = sd_bus_message_open_container(m, 'v', "(ia{sv}av)");
                if (r < 0)
                    return r;
                r = AppendMenuNode(m, child, child_depth);
                if (r < 0)
                    return r;
                r = sd_bus_message_close_container(m);
                if (r < 0)
                    return r;
            }
        }
        r = sd_bus_message_close_container(m);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(m);
    }

    int PropGetString(sd_bus *, const char *, const char *, const char *property, sd_bus_message *reply, void *userdata,
                      sd_bus_error *) {
        const TrayApp *app = static_cast<const TrayApp *>(userdata);
        const char *val = "";
        if (std::strcmp(property, "Category") == 0)
            val = "Hardware";
        else if (std::strcmp(property, "Id") == 0)
            val = "yeetmouse-tray";
        else if (std::strcmp(property, "Title") == 0)
            val = "YeetMouse";
        else if (std::strcmp(property, "Status") == 0)
            val = "Active";
        else if (std::strcmp(property, "IconName") == 0)
            val = app->snapshot.iconName.c_str();
        else if (std::strcmp(property, "IconThemePath") == 0)
            val = app->iconThemeDir.c_str();
        else if (std::strcmp(property, "TextDirection") == 0)
            val = "ltr";
        else
            return 0;
        return sd_bus_message_append(reply, "s", val);
    }

    int PropGetMenuStatus(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *,
                          sd_bus_error *) {
        return sd_bus_message_append(reply, "s", "normal");
    }

    int PropGetVersion(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *,
                       sd_bus_error *) {
        return sd_bus_message_append(reply, "u", static_cast<uint32_t>(3));
    }

    int PropGetWindowId(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *,
                        sd_bus_error *) {
        return sd_bus_message_append(reply, "u", static_cast<uint32_t>(0));
    }

    int PropGetItemIsMenu(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *,
                          sd_bus_error *) {
        return sd_bus_message_append(reply, "b", 0);
    }

    int PropGetMenuPath(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *,
                        sd_bus_error *) {
        return sd_bus_message_append(reply, "o", MenuPath);
    }

    int PropGetIconPixmap(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *userdata,
                          sd_bus_error *) {
        const TrayApp *app = static_cast<const TrayApp *>(userdata);
        auto px = BuildFallbackPixmap(app->snapshot.state);
        int r = sd_bus_message_open_container(reply, 'a', "(iiay)");
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(reply, 'r', "iiay");
        if (r < 0)
            return r;
        r = sd_bus_message_append(reply, "ii", 22, 22);
        if (r < 0)
            return r;
        r = sd_bus_message_append_array(reply, 'y', px.data(), px.size());
        if (r < 0)
            return r;
        r = sd_bus_message_close_container(reply);
        if (r < 0)
            return r;
        return sd_bus_message_close_container(reply);
    }

    int PropGetToolTip(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *userdata,
                       sd_bus_error *) {
        const TrayApp *app = static_cast<const TrayApp *>(userdata);
        int r = sd_bus_message_open_container(reply, 'r', "sa(iiay)ss");
        if (r < 0)
            return r;
        r = sd_bus_message_append(reply, "s", app->snapshot.iconName.c_str());
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(reply, 'a', "(iiay)");
        if (r < 0)
            return r;
        r = sd_bus_message_close_container(reply);
        if (r < 0)
            return r;
        r = sd_bus_message_append(reply, "ss", app->snapshot.title.c_str(), app->snapshot.tooltipBody.c_str());
        if (r < 0)
            return r;
        return sd_bus_message_close_container(reply);
    }

    int PropGetIconThemePaths(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *userdata,
                              sd_bus_error *) {
        const TrayApp *app = static_cast<const TrayApp *>(userdata);
        int r = sd_bus_message_open_container(reply, 'a', "s");
        if (r < 0)
            return r;
        if (!app->iconThemeDir.empty()) {
            r = sd_bus_message_append(reply, "s", app->iconThemeDir.c_str());
            if (r < 0)
                return r;
        }
        return sd_bus_message_close_container(reply);
    }

    int MethodActivate(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        ToggleGui(*app);
        RefreshSnapshot(*app, true);
        return sd_bus_reply_method_return(m, "");
    }

    int MethodSecondaryActivate(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        TogglePause(*app);
        return sd_bus_reply_method_return(m, "");
    }

    int MethodNoop(sd_bus_message *m, void *, sd_bus_error *) {
        return sd_bus_reply_method_return(m, "");
    }

    int MethodGetLayout(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        int32_t parent_id = 0, recursion_depth = -1;
        int r = sd_bus_message_read(m, "ii", &parent_id, &recursion_depth);
        if (r < 0)
            return r;
        r = sd_bus_message_skip(m, "as");
        if (r < 0)
            return r;
        RefreshSnapshot(*app, false);

        sd_bus_message *reply = nullptr;
        r = sd_bus_message_new_method_return(m, &reply);
        if (r < 0)
            return r;
        r = sd_bus_message_append(reply, "u", app->menuRevision);
        if (r < 0)
            return r;
        if (parent_id == 0) {
            Tray::MenuItem root;
            root.id = 0;
            root.children = app->snapshot.items;
            r = AppendMenuNode(reply, root, recursion_depth);
        } else if (const Tray::MenuItem *found = Tray::FindItem(app->snapshot.items, parent_id)) {
            r = AppendMenuNode(reply, *found, recursion_depth);
        } else {
            Tray::MenuItem missing;
            missing.id = parent_id;
            missing.visible = false;
            r = AppendMenuNode(reply, missing, 0);
        }
        if (r < 0) {
            sd_bus_message_unref(reply);
            return r;
        }
        r = sd_bus_send(app->bus, reply, nullptr);
        sd_bus_message_unref(reply);
        return r < 0 ? r : 1;
    }

    int MethodGetGroupProperties(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        std::vector<int32_t> ids;
        int r = sd_bus_message_enter_container(m, 'a', "i");
        if (r < 0)
            return r;
        int32_t id = 0;
        while ((r = sd_bus_message_read(m, "i", &id)) > 0)
            ids.push_back(id);
        if (r < 0)
            return r;
        r = sd_bus_message_exit_container(m);
        if (r < 0)
            return r;
        r = sd_bus_message_skip(m, "as");
        if (r < 0)
            return r;

        sd_bus_message *reply = nullptr;
        r = sd_bus_message_new_method_return(m, &reply);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(reply, 'a', "(ia{sv})");
        if (r < 0)
            return r;
        for (int32_t req : ids) {
            const Tray::MenuItem *found = Tray::FindItem(app->snapshot.items, req);
            if (!found && req != 0)
                continue;
            Tray::MenuItem root;
            root.id = 0;
            root.children = app->snapshot.items;
            const Tray::MenuItem &item = req == 0 ? root : *found;
            r = sd_bus_message_open_container(reply, 'r', "ia{sv}");
            if (r < 0)
                return r;
            r = sd_bus_message_append(reply, "i", item.id);
            if (r < 0)
                return r;
            r = AppendMenuItemProperties(reply, item);
            if (r < 0)
                return r;
            r = sd_bus_message_close_container(reply);
            if (r < 0)
                return r;
        }
        r = sd_bus_message_close_container(reply);
        if (r < 0)
            return r;
        r = sd_bus_send(app->bus, reply, nullptr);
        sd_bus_message_unref(reply);
        return r < 0 ? r : 1;
    }

    int MethodGetProperty(sd_bus_message *m, void *userdata, sd_bus_error *error) {
        const TrayApp *app = static_cast<const TrayApp *>(userdata);
        int32_t id = 0;
        const char *prop = nullptr;
        int r = sd_bus_message_read(m, "is", &id, &prop);
        if (r < 0)
            return r;
        const Tray::MenuItem *found = Tray::FindItem(app->snapshot.items, id);
        if (!found)
            return sd_bus_error_set_errno(error, ENOENT);
        sd_bus_message *reply = nullptr;
        r = sd_bus_message_new_method_return(m, &reply);
        if (r < 0)
            return r;
        if (std::strcmp(prop, "label") == 0) {
            r = sd_bus_message_open_container(reply, 'v', "s");
            if (r >= 0)
                r = sd_bus_message_append(reply, "s", found->label.c_str());
        } else if (std::strcmp(prop, "enabled") == 0) {
            r = sd_bus_message_open_container(reply, 'v', "b");
            if (r >= 0)
                r = sd_bus_message_append(reply, "b", found->enabled ? 1 : 0);
        } else if (std::strcmp(prop, "visible") == 0) {
            r = sd_bus_message_open_container(reply, 'v', "b");
            if (r >= 0)
                r = sd_bus_message_append(reply, "b", found->visible ? 1 : 0);
        } else {
            sd_bus_message_unref(reply);
            return sd_bus_error_set_errno(error, ENOENT);
        }
        if (r >= 0)
            r = sd_bus_message_close_container(reply);
        if (r >= 0)
            r = sd_bus_send(app->bus, reply, nullptr);
        sd_bus_message_unref(reply);
        return r < 0 ? r : 1;
    }

    int MethodEvent(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        int32_t id = 0;
        const char *event_id = nullptr;
        uint32_t timestamp = 0;
        int r = sd_bus_message_read(m, "is", &id, &event_id);
        if (r < 0)
            return r;
        r = sd_bus_message_skip(m, "v");
        if (r < 0)
            return r;
        r = sd_bus_message_read(m, "u", &timestamp);
        if (r < 0)
            return r;
        if (std::strcmp(event_id, "clicked") == 0) {
            if (const Tray::MenuItem *item = Tray::FindItem(app->snapshot.items, id)) {
                Tray::MenuItem copy = *item;
                ExecuteMenuAction(*app, copy);
            }
        }
        return sd_bus_reply_method_return(m, "");
    }

    int MethodEventGroup(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        int r = sd_bus_message_enter_container(m, 'a', "(isvu)");
        if (r < 0)
            return r;
        while ((r = sd_bus_message_enter_container(m, 'r', "isvu")) > 0) {
            int32_t id = 0;
            const char *event_id = nullptr;
            uint32_t timestamp = 0;
            if (sd_bus_message_read(m, "is", &id, &event_id) >= 0 && sd_bus_message_skip(m, "v") >= 0 &&
                sd_bus_message_read(m, "u", &timestamp) >= 0 && std::strcmp(event_id, "clicked") == 0) {
                if (const Tray::MenuItem *item = Tray::FindItem(app->snapshot.items, id)) {
                    Tray::MenuItem copy = *item;
                    ExecuteMenuAction(*app, copy);
                }
            }
            sd_bus_message_exit_container(m);
        }
        sd_bus_message_exit_container(m);
        sd_bus_message *reply = nullptr;
        r = sd_bus_message_new_method_return(m, &reply);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(reply, 'a', "u");
        if (r >= 0)
            r = sd_bus_message_close_container(reply);
        if (r >= 0)
            r = sd_bus_send(app->bus, reply, nullptr);
        sd_bus_message_unref(reply);
        return r < 0 ? r : 1;
    }

    int MethodAboutToShow(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        int32_t id = 0;
        int r = sd_bus_message_read(m, "i", &id);
        if (r < 0)
            return r;
        uint32_t before = app->menuRevision;
        RefreshSnapshot(*app, false);
        return sd_bus_reply_method_return(m, "b", app->menuRevision != before ? 1 : 0);
    }

    int MethodAboutToShowGroup(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        sd_bus_message_skip(m, "ai");
        uint32_t before = app->menuRevision;
        RefreshSnapshot(*app, false);
        sd_bus_message *reply = nullptr;
        int r = sd_bus_message_new_method_return(m, &reply);
        if (r < 0)
            return r;
        r = sd_bus_message_open_container(reply, 'a', "u");
        if (r >= 0 && app->menuRevision != before)
            r = sd_bus_message_append(reply, "u", static_cast<uint32_t>(0));
        if (r >= 0)
            r = sd_bus_message_close_container(reply);
        if (r >= 0)
            r = sd_bus_message_open_container(reply, 'a', "u");
        if (r >= 0)
            r = sd_bus_message_close_container(reply);
        if (r >= 0)
            r = sd_bus_send(app->bus, reply, nullptr);
        sd_bus_message_unref(reply);
        return r < 0 ? r : 1;
    }

    void RegisterWithWatcher(TrayApp &app) {
        sd_bus_error error{};
        sd_bus_message *reply = nullptr;
        sd_bus_call_method(app.bus, WatcherService, WatcherPath, WatcherService, "RegisterStatusNotifierItem",
                           &error, &reply, "s", app.serviceName.c_str());
        sd_bus_error_free(&error);
        sd_bus_message_unref(reply);
    }

    int OnWatcherOwnerChanged(sd_bus_message *m, void *userdata, sd_bus_error *) {
        TrayApp *app = static_cast<TrayApp *>(userdata);
        const char *name = nullptr, *old_owner = nullptr, *new_owner = nullptr;
        if (sd_bus_message_read(m, "sss", &name, &old_owner, &new_owner) >= 0 && name &&
            std::strcmp(name, WatcherService) == 0 && new_owner && new_owner[0] != '\0') {
            RegisterWithWatcher(*app);
        }
        return 0;
    }

    const sd_bus_vtable SniVtable[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_PROPERTY("Category", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Id", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Title", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Status", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
        SD_BUS_PROPERTY("WindowId", "u", PropGetWindowId, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("ItemIsMenu", "b", PropGetItemIsMenu, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Menu", "o", PropGetMenuPath, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("IconName", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
        SD_BUS_PROPERTY("IconThemePath", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("IconPixmap", "a(iiay)", PropGetIconPixmap, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
        SD_BUS_PROPERTY("ToolTip", "(sa(iiay)ss)", PropGetToolTip, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
        SD_BUS_METHOD("Activate", "ii", "", MethodActivate, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("SecondaryActivate", "ii", "", MethodSecondaryActivate, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("ContextMenu", "ii", "", MethodNoop, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Scroll", "is", "", MethodNoop, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_SIGNAL("NewTitle", "", 0),
        SD_BUS_SIGNAL("NewIcon", "", 0),
        SD_BUS_SIGNAL("NewAttentionIcon", "", 0),
        SD_BUS_SIGNAL("NewOverlayIcon", "", 0),
        SD_BUS_SIGNAL("NewToolTip", "", 0),
        SD_BUS_SIGNAL("NewStatus", "s", 0),
        SD_BUS_VTABLE_END,
    };

    const sd_bus_vtable MenuVtable[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_PROPERTY("Version", "u", PropGetVersion, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("TextDirection", "s", PropGetString, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Status", "s", PropGetMenuStatus, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("IconThemePath", "as", PropGetIconThemePaths, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_METHOD("GetLayout", "iias", "u(ia{sv}av)", MethodGetLayout, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("GetGroupProperties", "aias", "a(ia{sv})", MethodGetGroupProperties, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("GetProperty", "is", "v", MethodGetProperty, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Event", "isvu", "", MethodEvent, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("EventGroup", "a(isvu)", "au", MethodEventGroup, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("AboutToShow", "i", "b", MethodAboutToShow, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("AboutToShowGroup", "ai", "auau", MethodAboutToShowGroup, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_SIGNAL("LayoutUpdated", "ui", 0),
        SD_BUS_SIGNAL("ItemsPropertiesUpdated", "a(ia{sv})a(ias)", 0),
        SD_BUS_VTABLE_END,
    };
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::printf("Usage: yeetmouse-tray\nSystem tray companion for YeetMouse (StatusNotifierItem + D-BusMenu).\n");
            return 0;
        }
    }

    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);
    std::signal(SIGCHLD, SIG_IGN);

    TrayApp app;
    app.iconThemeDir = FindIconThemeDir();
    app.guiBinary = FindGuiBinary();
    app.serviceName = "org.kde.StatusNotifierItem-" + std::to_string(static_cast<long>(getpid())) + "-1";
    RefreshSnapshot(app, false);

    if (sd_bus_open_user(&app.bus) < 0) {
        std::fprintf(stderr, "yeetmouse-tray: cannot connect to session D-Bus\n");
        return 1;
    }

    sd_bus_slot *sni_slot = nullptr, *menu_slot = nullptr, *watch_slot = nullptr;
    if (sd_bus_add_object_vtable(app.bus, &sni_slot, SniPath, SniIface, SniVtable, &app) < 0 ||
        sd_bus_add_object_vtable(app.bus, &menu_slot, MenuPath, MenuIface, MenuVtable, &app) < 0 ||
        sd_bus_request_name(app.bus, app.serviceName.c_str(), 0) < 0) {
        std::fprintf(stderr, "yeetmouse-tray: cannot register StatusNotifierItem on D-Bus\n");
        sd_bus_slot_unref(sni_slot);
        sd_bus_slot_unref(menu_slot);
        sd_bus_unref(app.bus);
        return 1;
    }

    sd_bus_match_signal(app.bus, &watch_slot, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                        "NameOwnerChanged", OnWatcherOwnerChanged, &app);
    RegisterWithWatcher(app);

    auto last_poll = std::chrono::steady_clock::now();
    while (!g_quit) {
        int r = sd_bus_process(app.bus, nullptr);
        if (r < 0)
            break;
        if (r > 0)
            continue;
        auto now = std::chrono::steady_clock::now();
        auto interval = app.guiPid > 0 ? std::chrono::milliseconds(250) : std::chrono::milliseconds(1000);
        if (now - last_poll >= interval) {
            RefreshSnapshot(app, true);
            last_poll = now;
        }
        sd_bus_wait(app.bus, 250000);
    }

    sd_bus_slot_unref(watch_slot);
    sd_bus_slot_unref(menu_slot);
    sd_bus_slot_unref(sni_slot);
    sd_bus_unref(app.bus);
    return 0;
}
