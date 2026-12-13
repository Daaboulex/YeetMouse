#include <iostream>
#include <fstream>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <vector>
#include <csignal>
#include <cstdio>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

// GUI helpers
#include "../../gui/ConfigHelper.h"
#include "../../gui/DriverBackend.h"
#include "../../gui/DriverHelper.h"
#include "../../gui/Profiles.h"
#include "../../gui/RawAccel.h"

static std::optional<Parameters> ReadConfig(const std::string &file) {
    std::ifstream stream(file);

    if (!stream.is_open()) {
        std::cerr << "Failed to open config: " << file << std::endl;
        return std::nullopt;
    }

    char lut_data[MAX_LUT_TEXT_LEN] = {0};
    bool is_config_h = false;

    auto parsed = ConfigHelper::ImportAny(stream, (char *) lut_data, is_config_h);

    if (!parsed)
        std::cerr << "Failed to parse config." << std::endl;

    return parsed;
}

static std::optional<std::string> MakeDefaultLive(Parameters params, const std::string &file) {
    if (auto refusal = Profiles::DefaultRefusal(params))
        return file + " is refused: " + *refusal;
    if (params.SaveAll())
        return std::nullopt;
    if (auto problem = Profiles::Backend::Active().ConsumeProblem())
        return file + " was not applied: " + *problem;
    try {
        Profiles::LiveStatus status = Profiles::DriverStatus();
        if (status.defaultRefused)
            return file + " was not applied: the driver refused it: " + *status.defaultRefused;
        return Profiles::Backend::Active().WriteFailureDetail(file);
    } catch (const Profiles::Refused &refused) {
        return file + " was not applied: " + refused.what();
    }
}

static int ApplyConfig(const std::string &file) {
    auto parsed = ReadConfig(file);

    if (!parsed)
        return 1;

    std::optional<Profiles::SetupLock> lock;
    if (std::filesystem::is_directory(Profiles::Root))
        lock.emplace(Profiles::Root);
    if (auto problem = MakeDefaultLive(*parsed, file)) {
        std::cerr << *problem << std::endl;
        return 1;
    }

    std::cout << "Configuration applied." << std::endl;

    return 0;
}

static int ImportRawAccel(const std::string &file, const std::string &device_id) {
    std::ifstream stream(file);

    if (!stream.is_open()) {
        std::cerr << "Failed to open Raw Accel settings: " << file << std::endl;
        return 1;
    }

    try {
        Parameters params = RawAccel::ToParameters(RawAccel::Read(stream), device_id);
        std::cout << ConfigHelper::ExportPlainText(params, false);
    } catch (const RawAccel::Refused &refused) {
        std::cerr << "Not converted: " << refused.what() << std::endl;
        return 1;
    }

    return 0;
}

static int ExportRawAccel(const std::optional<std::string> &file) {
    Parameters params{};

    if (file) {
        auto parsed = ReadConfig(*file);
        if (!parsed)
            return 1;
        params = *parsed;
    } else {
        char LUT_user_data[MAX_LUT_TEXT_LEN];
        if (!DriverHelper::ParseAllParameters(params, LUT_user_data)) {
            std::cerr << Profiles::Backend::Active().ReadFailureDetail() << std::endl;
            return 1;
        }
    }

    try {
        std::cout << RawAccel::Write(RawAccel::FromParameters(params));
    } catch (const RawAccel::Refused &refused) {
        std::cerr << "Not converted: " << refused.what() << std::endl;
        return 1;
    }

    return 0;
}

static const std::string DefaultConfigPath = Profiles::DefaultPath.string();

static int Failed(const std::exception &error) {
    std::cerr << error.what() << std::endl;
    return 1;
}

static int LoadAll() {
    std::vector<std::string> problems;
    try {
        Profiles::SetupLock lock(Profiles::Root);
        Profiles::DriverStatus();
        try {
            if (auto problem = MakeDefaultLive(Profiles::LoadDefaultFile(Profiles::DefaultPath), DefaultConfigPath))
                problems.push_back(*problem);
        } catch (const Profiles::Refused &refused) {
            problems.push_back(refused.what());
        }
        try {
            Profiles::DriverLoadAll(Profiles::Root);
        } catch (const Profiles::Refused &refused) {
            problems.push_back(refused.what());
        }
    } catch (const Profiles::Refused &refused) {
        problems.push_back(refused.what());
    }
    for (const std::string &problem : problems)
        std::cerr << problem << std::endl;
    if (!problems.empty())
        return 1;
    std::cout << "Default config, profiles and devices loaded." << std::endl;
    return 0;
}

static int ProfileList() {
    try {
        std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
        for (const std::string &name : Profiles::ProfileNames(Profiles::Root)) {
            std::cout << name;
            for (const std::string &user : Profiles::ProfileUsers(lines, name))
                std::cout << " " << user;
            std::cout << "\n";
        }
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static int ProfileSave(const std::string &name, const std::string &config) {
    auto parsed = ReadConfig(config);
    if (!parsed)
        return 1;
    try {
        Profiles::SetupLock lock(Profiles::Root);
        if (auto refusal = Profiles::DriverRefusal(*parsed, name))
            throw Profiles::Refused(config + " is refused: " + *refusal);
        Profiles::SaveProfile(Profiles::Root, name, *parsed);
        Profiles::DriverLoad(name, Profiles::LoadProfileFile(Profiles::Root, name));
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    std::cout << "Profile " << name << " saved and loaded." << std::endl;
    return 0;
}

static int ProfileRemove(const std::string &name) {
    try {
        Profiles::SetupLock lock(Profiles::Root);
        std::vector<std::string> users = Profiles::ProfileUsers(Profiles::LoadDevicesFile(Profiles::Root), name);
        if (!users.empty())
            throw Profiles::Refused(users.front() + " uses " + name + "; give it another profile first");
        Profiles::LoadProfileFile(Profiles::Root, name);
        try {
            Profiles::DriverDrop(name);
        } catch (const Profiles::Refused &refused) {
            if (refused.code != ENOENT)
                throw;
            std::cerr << "Not in the driver: " << refused.what() << std::endl;
        }
        Profiles::RemoveProfileFile(Profiles::Root, name);
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    std::cout << "Profile " << name << " removed." << std::endl;
    return 0;
}

static std::string MouseUse(const Profiles::LiveMouse &mouse) {
    std::string use = mouse.disabled ? "disabled" : mouse.profile.empty() ? "default" : mouse.profile;
    if (mouse.claimed)
        use += " (a game's claim)";
    else if (mouse.line && mouse.receiver && *mouse.line == *mouse.receiver)
        use += " (receiver " + Profiles::DeviceId(mouse.receiver->first, mouse.receiver->second) + "'s line)";
    return use;
}

static int Status() {
    Profiles::LiveStatus status;
    try {
        status = Profiles::DriverStatus();
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    bool matches = true;
    auto report = [&](bool fine, const std::string &line) {
        matches &= fine;
        std::cout << line << "\n";
    };

    std::cout << "backend: " << Profiles::Backend::Active().DisplayName() << "\n";
    std::cout << "driver: generation " << status.generation << "\n";
    auto defaults = ReadConfig(DefaultConfigPath);
    if (status.defaultRefused)
        report(false, "default: the last set was refused (" + *status.defaultRefused + "); the one before is live");
    else if (!defaults)
        report(false, std::string("default: live, but ") + DefaultConfigPath + " cannot be read");
    else {
        bool matches = Profiles::DefaultIsLive(status, *defaults);
        report(matches, std::string("default: live, ") + (matches ? "matches " : "differs from ") + DefaultConfigPath);
    }

    std::vector<std::string> names;
    try {
        names = Profiles::ProfileNames(Profiles::Root);
    } catch (const Profiles::Refused &refused) {
        report(false, refused.what());
    }
    for (const std::string &name : names) {
        auto live = status.profiles.find(name);
        if (live == status.profiles.end()) {
            report(false, "profile " + name + ": file only, not loaded in the driver");
            continue;
        }
        std::optional<uint64_t> digest;
        try {
            digest = Profiles::ProfileDigest(Profiles::LoadProfileFile(Profiles::Root, name), name);
        } catch (const Profiles::Refused &refused) {
            report(false, "profile " + name + ": " + refused.what());
            continue;
        }
        bool same = digest && *digest == live->second;
        report(same, "profile " + name + ": live, " + (same ? "matches its file" : "differs from its file"));
    }
    for (const auto &[name, digest] : status.profiles)
        if (std::find(names.begin(), names.end(), name) == names.end())
            report(false, "profile " + name + ": in the driver, no file");

    try {
        std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
        for (const Profiles::DeviceLine &line : lines)
            if (!Profiles::DeviceIsLive(status, line))
                report(false, "devices.conf: " + Profiles::DeviceId(line.vendor, line.product) + " differs from the driver");
        for (const Profiles::LiveDevice &device : status.devices)
            if (std::none_of(lines.begin(), lines.end(), [&](const Profiles::DeviceLine &line) {
                    return line.vendor == device.vendor && line.product == device.product;
                }))
                report(false, "devices.conf: " + Profiles::DeviceId(device.vendor, device.product) +
                                  " is in the driver but not in the file");
    } catch (const Profiles::Refused &refused) {
        report(false, refused.what());
    }

    if (!status.claims.empty())
        std::cout << "game: " << status.claims.back() << " drives every mouse\n";
    for (const Profiles::LiveMouse &mouse : status.mice)
        std::cout << "mouse " << Profiles::DeviceId(mouse.vendor, mouse.product) << " \"" << mouse.name << "\": "
                  << MouseUse(mouse) << "\n";
    return matches ? 0 : 1;
}

static int DeviceList() {
    try {
        std::vector<Profiles::DeviceLine> lines = Profiles::LoadDevicesFile(Profiles::Root);
        Profiles::LiveStatus status = Profiles::DriverStatus();
        for (const Profiles::LiveMouse &mouse : status.mice)
            std::cout << Profiles::DeviceId(mouse.vendor, mouse.product) << " \"" << mouse.name << "\" " << MouseUse(mouse)
                      << "\n";
        for (const Profiles::ConnectedMouse &mouse : Profiles::ConnectedMice())
            if (mouse.touchpad)
                std::cout << Profiles::DeviceId(mouse.vendor, mouse.product) << " \"" << mouse.name
                          << "\" touchpad, curved through KWin with yeetmousectl touchpad\n";
        for (const Profiles::DeviceLine &line : lines) {
            std::pair<uint16_t, uint16_t> id{line.vendor, line.product};
            if (std::none_of(status.mice.begin(), status.mice.end(), [&](const Profiles::LiveMouse &mouse) {
                    return std::pair<uint16_t, uint16_t>{mouse.vendor, mouse.product} == id || mouse.receiver == id;
                }))
                std::cout << Profiles::DeviceId(line.vendor, line.product) << " (not connected) " << line.profile << "\n";
        }
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static int DeviceSet(const std::string &id, const std::string &profile, const std::vector<std::string> &settings) {
    auto defaults = ReadConfig(DefaultConfigPath);
    if (!defaults)
        return 1;
    try {
        Profiles::SetupLock lock(Profiles::Root);
        uint16_t vendor = 0, product = 0;
        Profiles::ParseDeviceId(id, vendor, product);
        std::string uniq, name;
        try {
            Profiles::LiveStatus status = Profiles::DriverStatus();
            for (const Profiles::LiveMouse &mouse : status.mice) {
                if (mouse.vendor == vendor && mouse.product == product) {
                    uniq = mouse.uniq;
                    name = mouse.name;
                    break;
                }
            }
        } catch (const Profiles::Refused &) {
        }
        Profiles::DriverApplyDevices(
            Profiles::Root, Profiles::AssignDevice(Profiles::Root, *defaults, vendor, product, profile, settings, uniq,
                                                   name));
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    std::cout << id << " now uses " << profile << "." << std::endl;
    return 0;
}

static int DeviceRemove(const std::string &id) {
    try {
        Profiles::SetupLock lock(Profiles::Root);
        uint16_t vendor = 0, product = 0;
        Profiles::ParseDeviceId(id, vendor, product);
        Profiles::DriverApplyDevices(Profiles::Root, Profiles::ForgetDevice(Profiles::Root, vendor, product));
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    std::cout << id << " now uses the default config." << std::endl;
    return 0;
}

static volatile sig_atomic_t g_game = 0;

static void ForwardToGame(int signal) {
    if (g_game > 0)
        kill(static_cast<pid_t>(g_game), signal);
}

static void Notify(const std::string &message) {
    std::cerr << "yeetmousectl: " << message << std::endl;
    const char *argv[] = {"notify-send", "--app-name=YeetMouse", "YeetMouse kept the saved curve", message.c_str(),
                          nullptr};
    pid_t notifier = 0;
    if (posix_spawnp(&notifier, "notify-send", nullptr, nullptr, const_cast<char *const *>(argv), environ) == 0)
        waitpid(notifier, nullptr, 0);
}

static int RunGame(const std::string &profile, char **command) {
    std::optional<Profiles::GameClaim> claim;
    try {
        {
            Profiles::SetupLock lock(Profiles::Root);
            if (!Profiles::DriverStatus().profiles.count(profile))
                Profiles::DriverLoad(profile, Profiles::LoadProfileFile(Profiles::Root, profile));
        }
        claim.emplace(profile);
    } catch (const Profiles::Refused &refused) {
        Notify(std::string("the game runs on the saved curve: ") + refused.what());
    }

    const int forwarded[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
    sigset_t blocked, previous;
    sigemptyset(&blocked);
    for (int signal : forwarded)
        sigaddset(&blocked, signal);
    sigprocmask(SIG_BLOCK, &blocked, &previous);

    pid_t game = fork();
    if (game < 0) {
        std::perror("yeetmousectl: cannot start the game");
        return 1;
    }
    if (game == 0) {
        sigprocmask(SIG_SETMASK, &previous, nullptr);
        execvp(command[0], command);
        std::perror(("yeetmousectl: cannot run " + std::string(command[0])).c_str());
        _exit(127);
    }

    g_game = game;
    struct sigaction forward{};
    forward.sa_handler = ForwardToGame;
    sigemptyset(&forward.sa_mask);
    for (int signal : forwarded)
        sigaction(signal, &forward, nullptr);
    sigprocmask(SIG_SETMASK, &previous, nullptr);

    int status = 0;
    while (waitpid(game, &status, 0) < 0) {
        if (errno != EINTR) {
            std::perror("yeetmousectl: lost the game");
            return 1;
        }
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

static int ImportRawAccelSetup(const std::string &file, const std::string &etc) {
    std::ifstream stream(file);
    if (!stream.is_open()) {
        std::cerr << "Failed to open Raw Accel settings: " << file << std::endl;
        return 1;
    }
    try {
        Profiles::WriteSetup(etc, Profiles::FromRawAccel(RawAccel::Read(stream)));
    } catch (const RawAccel::Refused &refused) {
        return Failed(refused);
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    } catch (const std::filesystem::filesystem_error &error) {
        return Failed(error);
    }
    std::cout << "Imported into " << etc << "." << std::endl;
    return 0;
}

static int ExportRawAccelSetup(const std::string &etc) {
    try {
        std::vector<std::string> skipped;
        std::string json = RawAccel::Write(Profiles::ToRawAccel(Profiles::ReadSetup(etc), skipped));
        for (const std::string &device : skipped)
            std::cerr << "Not exported: " << device << std::endl;
        std::cout << json;
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static int MergeRawAccel(const std::string &file) {
    std::ifstream stream(file);
    if (!stream.is_open()) {
        std::cerr << "Failed to open Raw Accel settings: " << file << std::endl;
        return 1;
    }
    try {
        Profiles::SetupLock lock(Profiles::Root);
        Profiles::Setup setup = Profiles::FromRawAccel(RawAccel::Read(stream));
        Profiles::MergeSetup(Profiles::Root, setup);
        std::cout << "Added " << setup.profiles.size() << " profiles and " << setup.devices.size()
                  << " devices. Raw Accel used \"" << setup.profiles.front().first
                  << "\" for unlisted mice; " << DefaultConfigPath << " is unchanged." << std::endl;
        Profiles::DriverLoadMerged(Profiles::Root, setup);
    } catch (const RawAccel::Refused &refused) {
        return Failed(refused);
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static int RunSetup(const std::string &etc, const std::optional<std::string> &seed) {
    try {
        Profiles::SetupLock lock(std::filesystem::path(etc) / "yeetmouse");
        Profiles::SetupEtc(etc, seed ? std::optional<std::filesystem::path>(*seed) : std::nullopt);
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    } catch (const std::filesystem::filesystem_error &error) {
        return Failed(error);
    }
    return 0;
}

static int CheckSetup(const std::string &etc) {
    std::vector<std::string> problems = Profiles::CheckSetup(etc);
    for (const std::string &problem : problems)
        std::cerr << problem << std::endl;
    if (!problems.empty())
        return 1;
    std::cout << etc << ": the default config, profiles and devices.conf are valid." << std::endl;
    return 0;
}

static int Touchpads(bool record) {
    try {
        if (record)
            Profiles::RecordTouchpadResolutions();
        for (const Profiles::ConnectedMouse &mouse : Profiles::ConnectedMice()) {
            if (!mouse.touchpad)
                continue;
            std::optional<double> resolution = Profiles::TouchpadResolution(mouse.vendor, mouse.product);
            std::cout << Profiles::DeviceId(mouse.vendor, mouse.product) << " \"" << mouse.name << "\" "
                      << (resolution ? DriverHelper::FormatDriverNumber(*resolution) + " units/mm"
                                     : std::string("resolution unknown"))
                      << "\n";
        }
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static int TouchpadCurve(const std::string &id, const std::string &profile) {
    try {
        uint16_t vendor = 0, product = 0;
        Profiles::ParseDeviceId(id, vendor, product);
        std::vector<Profiles::ConnectedMouse> mice = Profiles::ConnectedMice();
        auto touchpad = std::find_if(mice.begin(), mice.end(), [&](const Profiles::ConnectedMouse &mouse) {
            return mouse.touchpad && mouse.vendor == vendor && mouse.product == product;
        });
        if (touchpad == mice.end())
            throw Profiles::Refused(id + " is not a connected touchpad");
        if (profile == "--kwin-adaptive" || profile == "--kwin-flat") {
            Profiles::UseKWinTouchpadProfile(touchpad->event, profile == "--kwin-adaptive");
            std::cout << id << " is back on KWin's own acceleration." << std::endl;
            return 0;
        }
        std::optional<double> resolution = Profiles::TouchpadResolution(vendor, product);
        if (!resolution)
            throw Profiles::Refused(id + "'s resolution is not recorded yet: run yeetmousectl touchpads --record as root");
        Profiles::SetTouchpadCurve(touchpad->event,
                                   Profiles::SampleCurve(Profiles::LoadProfileFile(Profiles::Root, profile),
                                                         *resolution));
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    std::cout << id << " now follows " << profile << "'s curve through KWin." << std::endl;
    return 0;
}

/* The libinput 64-point export: a profile as the one speed function
 * libinput and KWin take, for systems where the daemon's virtual devices
 * are blocked (anti-cheats, locked-down kernels). Without --set it prints
 * the curve; with --set it hands it to KWin for a connected mouse. */
static int ExportLibinput(const std::vector<std::string> &args) {
    std::optional<std::string> profile, set_id;
    std::optional<double> resolution;

    for (std::size_t i = 0; i < args.size(); i++) {
        const std::string &arg = args[i];

        if (arg == "--profile" && i + 1 < args.size()) {
            profile = args[++i];
        } else if (arg == "--resolution" && i + 1 < args.size()) {
            char *end = nullptr;
            double value = std::strtod(args[++i].c_str(), &end);

            if (!end || *end != '\0' || !std::isfinite(value) || !(value > 0)) {
                std::cerr << "yeetmousectl: --resolution wants units per millimetre such as 39.37\n";
                return 2;
            }
            resolution = value;
        } else if (arg == "--set" && i + 1 < args.size()) {
            set_id = args[++i];
        } else {
            std::cerr << "yeetmousectl: export-libinput does not understand " << arg << "\n";
            return 2;
        }
    }

    try {
        Parameters params = profile ? Profiles::LoadProfileFile(Profiles::Root, *profile)
                                    : Profiles::LoadDefaultFile(Profiles::DefaultPath);
        Profiles::TouchpadCurve curve =
            Profiles::SampleCurve(params, resolution.value_or(Profiles::LibinputDefaultResolution));
        if (!set_id) {
            std::cout << Profiles::TouchpadCurveText(curve) << "\n";
            return 0;
        }
        uint16_t vendor = 0, product = 0;

        Profiles::ParseDeviceId(*set_id, vendor, product);
        std::vector<Profiles::ConnectedMouse> mice = Profiles::ConnectedMice();
        auto mouse = std::find_if(mice.begin(), mice.end(), [&](const Profiles::ConnectedMouse &candidate) {
            return !candidate.touchpad && candidate.vendor == vendor && candidate.product == product;
        });
        if (mouse == mice.end())
            throw Profiles::Refused(*set_id + " is not a connected mouse");
        Profiles::SetTouchpadCurve(mouse->event, curve);
        std::cout << *set_id << " now follows " << (profile ? "\"" + *profile + "\"" : "the default config")
                  << "'s curve through KWin.\n";
    } catch (const Profiles::Refused &refused) {
        return Failed(refused);
    }
    return 0;
}

static std::optional<std::string> DumpDriver() {
    Parameters params{};
    char LUT_user_data[MAX_LUT_TEXT_LEN];
    if (!DriverHelper::ParseAllParameters(params, LUT_user_data)) {
        std::cerr << Profiles::Backend::Active().ReadFailureDetail() << std::endl;
        return std::nullopt;
    }
    try {
        Profiles::LiveStatus status = Profiles::DriverStatus();
        if (status.defaultRefused) {
            std::cerr << "The driver refused the parameters it holds (" << *status.defaultRefused
                      << "), so they are not what is live" << std::endl;
            return std::nullopt;
        }
    } catch (const Profiles::Refused &refused) {
        std::cerr << "Cannot tell whether these parameters are live: " << refused.what() << std::endl;
        return std::nullopt;
    }
    return ConfigHelper::ExportPlainText(params, false);
}

int main(int argc, char **argv) {
    const std::vector<std::string> raw_args(argv + 1, argv + argc);
    std::vector<const char *> positional;
    for (std::size_t i = 0; i < raw_args.size(); i++) {
        if (raw_args[i] == "--backend" && i + 1 < raw_args.size()) {
            try {
                Profiles::Backend::SetSelection(Profiles::Backend::ParseSelection(raw_args[++i]));
            } catch (const Profiles::Refused &refused) {
                std::cerr << "yeetmousectl: " << refused.what() << "\n";
                return 2;
            }
            continue;
        }
        if (raw_args[i].rfind("--backend=", 0) == 0) {
            try {
                Profiles::Backend::SetSelection(Profiles::Backend::ParseSelection(raw_args[i].substr(10)));
            } catch (const Profiles::Refused &refused) {
                std::cerr << "yeetmousectl: " << refused.what() << "\n";
                return 2;
            }
            continue;
        }
        positional.push_back(raw_args[i].c_str());
    }

    if (positional.empty() || std::string(positional[0]) == "--help" || std::string(positional[0]) == "-h" ||
        std::string(positional[0]) == "help") {
        std::cout <<
                "Usage:\n"
                "  yeetmousectl [--backend auto|userspace|kernel] <command> ...\n"
                "  yeetmousectl apply <config>\n"
                "  yeetmousectl dump\n"
                "  yeetmousectl save <file>\n"
                "  yeetmousectl import-rawaccel <settings.json> [<device id> | --into <etc dir> | --merge]\n"
                "  yeetmousectl export-rawaccel [<config> | --from <etc dir>]\n"
                "  yeetmousectl load\n"
                "  yeetmousectl status\n"
                "  yeetmousectl check [<etc dir>]\n"
                "  yeetmousectl setup <etc dir> [--seed <dir>]\n"
                "  yeetmousectl profile list | save <name> <config> | remove <name>\n"
                "  yeetmousectl device list | set <vendor:product> <profile|disabled> [key=value...] | remove <vendor:product>\n"
                "  yeetmousectl touchpads [--record]\n"
                "  yeetmousectl touchpad <vendor:product> <profile|--kwin-adaptive|--kwin-flat>\n"
                "  yeetmousectl export-libinput [--profile <name>] [--resolution <units/mm>] [--set <vendor:product>]\n"
                "  yeetmousectl run <profile> -- <command> [args...]\n";

        return 0;
    }

    const int pargc = static_cast<int>(positional.size()) + 1;
    auto pargv = [&](int idx) -> const char * { return positional[static_cast<std::size_t>(idx - 1)]; };
    const std::string cmd = pargv(1);

    if (cmd == "apply") {
        if (pargc < 3) {
            std::cerr << "Missing config file\n";
            return 2;
        }

        return ApplyConfig(pargv(2));
    }

    if (cmd == "dump") {
        std::optional<std::string> text = DumpDriver();
        if (!text)
            return 4;
        std::cout << *text;
        return 0;
    }

    if (cmd == "save") {
        if (pargc < 3) {
            std::cerr << "Missing output file\n";
            return 2;
        }

        std::optional<std::string> text = DumpDriver();
        if (!text)
            return 4;
        try {
            Profiles::SaveFile(pargv(2), *text);
        } catch (const Profiles::Refused &refused) {
            std::cerr << refused.what() << std::endl;
            return 3;
        }
        return 0;
    }

    if (cmd == "import-rawaccel") {
        if (pargc == 5 && std::string(pargv(3)) == "--into")
            return ImportRawAccelSetup(pargv(2), pargv(4));
        if (pargc == 4 && std::string(pargv(3)) == "--merge")
            return MergeRawAccel(pargv(2));
        if (pargc < 3 || pargc > 4) {
            std::cerr << "Usage: yeetmousectl import-rawaccel <settings.json> [<device id> | --into <etc dir> | --merge]\n";
            return 2;
        }

        return ImportRawAccel(pargv(2), pargc == 4 ? pargv(3) : "");
    }

    if (cmd == "export-rawaccel") {
        if (pargc == 4 && std::string(pargv(2)) == "--from")
            return ExportRawAccelSetup(pargv(3));
        if (pargc > 3) {
            std::cerr << "Usage: yeetmousectl export-rawaccel [<config> | --from <etc dir>]\n";
            return 2;
        }

        return ExportRawAccel(pargc == 3 ? std::optional<std::string>(pargv(2)) : std::nullopt);
    }

    if (cmd == "load" && pargc == 2)
        return LoadAll();

    if (cmd == "status" && pargc == 2)
        return Status();

    if (cmd == "check" && pargc <= 3)
        return CheckSetup(pargc == 3 ? pargv(2) : "/etc");

    if (cmd == "setup" && (pargc == 3 || (pargc == 5 && std::string(pargv(3)) == "--seed")))
        return RunSetup(pargv(2), pargc == 5 ? std::optional<std::string>(pargv(4)) : std::nullopt);

    if (cmd == "touchpads" && (pargc == 2 || (pargc == 3 && std::string(pargv(2)) == "--record")))
        return Touchpads(pargc == 3);

    if (cmd == "touchpad" && pargc == 4)
        return TouchpadCurve(pargv(2), pargv(3));

    if (cmd == "export-libinput") {
        std::vector<std::string> rest;
        for (int i = 2; i < pargc; i++)
            rest.emplace_back(pargv(i));
        return ExportLibinput(rest);
    }

    if (cmd == "profile") {
        const std::string sub = pargc >= 3 ? pargv(2) : "";
        if (sub == "list" && pargc == 3)
            return ProfileList();
        if (sub == "save" && pargc == 5)
            return ProfileSave(pargv(3), pargv(4));
        if (sub == "remove" && pargc == 4)
            return ProfileRemove(pargv(3));
        std::cerr << "Usage: yeetmousectl profile list | save <name> <config> | remove <name>\n";
        return 2;
    }

    if (cmd == "device") {
        const std::string sub = pargc >= 3 ? pargv(2) : "";
        if (sub == "list" && pargc == 3)
            return DeviceList();
        if (sub == "set" && pargc >= 5) {
            std::vector<std::string> rest;
            for (int i = 5; i < pargc; i++)
                rest.emplace_back(pargv(i));
            return DeviceSet(pargv(3), pargv(4), rest);
        }
        if (sub == "remove" && pargc == 4)
            return DeviceRemove(pargv(3));
        std::cerr << "Usage: yeetmousectl device list | set <vendor:product> <profile|disabled> [key=value...] | "
                     "remove <vendor:product>\n";
        return 2;
    }

    if (cmd == "run") {
        if (pargc < 5 || std::string(pargv(3)) != "--") {
            std::cerr << "Usage: yeetmousectl run <profile> -- <command> [args...]\n";
            return 2;
        }
        std::vector<char *> run_argv;
        for (int i = 4; i < pargc; i++)
            run_argv.push_back(const_cast<char *>(pargv(i)));
        run_argv.push_back(nullptr);
        return RunGame(pargv(2), run_argv.data());
    }

    std::cerr << "Unknown command\n";
    return 1;
}
