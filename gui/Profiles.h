#ifndef GUI_PROFILES_H
#define GUI_PROFILES_H

#include <cstdint>
#include <filesystem>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "DriverHelper.h"
#include "RawAccel.h"

namespace Profiles {
    namespace Backend {
        class ClaimHandle;
    }
#ifdef YEETMOUSE_TEST_PATHS
    inline std::filesystem::path Root = "/etc/yeetmouse";
    inline const char *const DevicePath = "/dev/yeetmouse";
    inline const char *const Disabled = "disabled";
    inline const char *const DefaultFile = "default.conf";
    inline std::filesystem::path DefaultPath = Root / DefaultFile;
#else
    inline const std::filesystem::path Root = "/etc/yeetmouse";
    inline const char *const DevicePath = "/dev/yeetmouse";
    inline const char *const Disabled = "disabled";
    inline const char *const DefaultFile = "default.conf";
    inline const std::filesystem::path DefaultPath = Root / DefaultFile;
#endif

    /* yeetmoused, the userspace daemon, owns the live configuration when its
     * socket is there; the kernel module's sysfs parameters and
     * /dev/yeetmouse are the fallback. The socket is looked for in
     * YEETMOUSE_SOCKET, then $XDG_RUNTIME_DIR/yeetmouse.sock, then
     * /run/yeetmouse.sock. */
    namespace Daemon {
        class Connection;

        /* True when a yeetmoused socket is there to talk to. */
        bool Active();

        /* One connection to yeetmoused. Claims live for the connection's
         * lifetime, the way the kernel's claims live for an open fd. */
        class Connection {
        public:
            Connection();
            ~Connection();

            Connection(const Connection &) = delete;
            Connection &operator=(const Connection &) = delete;

            void Claim(const std::string &name);

            /* Sends one request; returns the reply's status (0 or a negative
             * errno) and fills the reply payload. Throws Refused when the
             * connection itself fails. */
            int Request(__u32 command, const void *payload, std::size_t length, std::string &reply);

        private:
            int fd;
        };

        /* The operations below use a shared connection that reconnects when
         * the daemon restarted, and throw Refused when it cannot be reached.
         * A refused call's reason is kept for ConsumeProblem(). */
        std::string Status();
        void LoadProfile(const yeetmouse_profile_args &args);
        void DropProfile(const std::string &name);
        void SetDevices(const yeetmouse_devices_args &args);
        std::map<std::string, std::string> GetParams();
        void SetParam(const std::string &name, const std::string &value);
        void Apply();

        /* The reason the last refused call gave, once. */
        std::optional<std::string> ConsumeProblem();
    }

    struct Refused : std::runtime_error {
        explicit Refused(const std::string &what, int code = 0) : std::runtime_error(what), code(code) {}

        int code;
    };

    struct DeviceLine {
        uint16_t vendor = 0;
        uint16_t product = 0;
        std::string profile;
        double preScale = 1;
        double minTime = 0;
        double maxTime = 100;
        bool fixedTime = false;
        std::string uniq;
        std::string name;
        std::string windowsId;

        bool disabled() const { return profile == Disabled; }
    };

    struct ConnectedMouse {
        uint16_t vendor = 0;
        uint16_t product = 0;
        std::string name;
        bool touchpad = false;
        std::string event;
    };

    void CarryGlobals(const Parameters &from, Parameters &to);

    Parameters CurveDefaults(AccelMode mode);

    std::optional<std::string> DriverRefusal(const Parameters &params, const std::string &name);

    std::optional<std::string> DefaultRefusal(const Parameters &params);

    std::string DeviceId(uint16_t vendor, uint16_t product);

    void ParseDeviceId(const std::string &text, uint16_t &vendor, uint16_t &product);

    std::vector<DeviceLine> ReadDevices(std::istream &stream, std::vector<std::string> &problems);

    std::vector<DeviceLine> ReadDevices(std::istream &stream);

    std::string WriteDevices(const std::vector<DeviceLine> &lines);

    Parameters ReadProfile(std::istream &stream);

    std::string WriteProfile(const Parameters &params);

    std::vector<std::string> ProfileNames(const std::filesystem::path &root);

    Parameters LoadProfileFile(const std::filesystem::path &root, const std::string &name);

    std::vector<DeviceLine> LoadDevicesFile(const std::filesystem::path &root);

    void SaveFile(const std::filesystem::path &path, const std::string &text);

    class SetupLock {
    public:
        explicit SetupLock(const std::filesystem::path &root);

        ~SetupLock();

        SetupLock(const SetupLock &) = delete;

        SetupLock &operator=(const SetupLock &) = delete;

    private:
        int fd;
    };

    std::vector<DeviceLine> AssignDevice(const std::filesystem::path &root, const Parameters &defaults, uint16_t vendor,
                                         uint16_t product, const std::string &profile,
                                         const std::vector<std::string> &settings, const std::string &uniq = "",
                                         const std::string &name = "");

    std::vector<DeviceLine> ForgetDevice(const std::filesystem::path &root, uint16_t vendor, uint16_t product,
                                         const std::string &uniq = "");

    void SaveProfile(const std::filesystem::path &root, const std::string &name, const Parameters &params);

    std::vector<std::string> ProfileUsers(const std::vector<DeviceLine> &lines, const std::string &name);

    void RemoveProfileFile(const std::filesystem::path &root, const std::string &name);

    yeetmouse_devices_args DevicesArgs(const std::vector<DeviceLine> &lines);

    void DriverLoad(const std::string &name, const Parameters &params);

    void DriverDrop(const std::string &name);

    void DriverSetDevices(const std::vector<DeviceLine> &lines);

    std::vector<DeviceLine> LoadableLines(const std::vector<DeviceLine> &lines, const std::vector<std::string> &loaded,
                                          std::vector<std::string> &problems);

    void DriverLoadAll(const std::filesystem::path &root);

    void DriverApplyDevices(const std::filesystem::path &root, const std::vector<DeviceLine> &lines);

    std::vector<ConnectedMouse> ReadConnectedMice(std::istream &devices);

    std::vector<ConnectedMouse> ConnectedMice();

    inline constexpr int StatusVersion = 1;

    struct LiveDevice {
        uint16_t vendor = 0;
        uint16_t product = 0;
        bool disabled = false;
        std::string profile;
        int64_t preScale = 0;
        int64_t minTime = 0;
        int64_t maxTime = 0;
        bool fixedTime = false;
        std::string uniq;
    };

    struct LiveMouse {
        uint16_t vendor = 0;
        uint16_t product = 0;
        std::optional<std::pair<uint16_t, uint16_t>> receiver;
        std::optional<std::pair<uint16_t, uint16_t>> line;
        bool disabled = false;
        std::string profile;
        bool claimed = false;
        std::string uniq;
        std::string phys;
        std::string name;
    };

    struct LiveStatus {
        uint64_t generation = 0;
        uint64_t defaultDigest = 0;
        int64_t preScale = 0;
        int64_t minTime = 0;
        int64_t maxTime = 0;
        bool fixedTime = false;
        std::optional<std::string> defaultRefused;
        std::map<std::string, uint64_t> profiles;
        std::vector<LiveDevice> devices;
        std::vector<std::string> claims;
        std::vector<LiveMouse> mice;
    };

    LiveStatus ReadStatus(std::istream &text);

    LiveStatus DriverStatus();

    std::optional<uint64_t> ProfileDigest(const Parameters &params, const std::string &name);

    bool DefaultIsLive(const LiveStatus &status, const Parameters &defaults);

    bool DeviceIsLive(const LiveStatus &status, const DeviceLine &line);

    std::string LaunchTarget(const LiveStatus &status);

    std::vector<std::string> MiceUsing(const LiveStatus &status, const std::string &target);

    struct Setup {
        Parameters defaults;
        std::vector<std::pair<std::string, Parameters>> profiles;
        std::vector<DeviceLine> devices;
    };

    void DriverLoadMerged(const std::filesystem::path &root, const Setup &setup);

    void ParseWindowsId(const std::string &id, uint16_t &vendor, uint16_t &product);

    Setup FromRawAccel(const RawAccel::Settings &settings);

    RawAccel::Settings ToRawAccel(const Setup &setup, std::vector<std::string> &skipped);

    Setup ReadSetup(const std::filesystem::path &etc);

    void WriteSetup(const std::filesystem::path &etc, const Setup &setup);

    Parameters LoadDefaultFile(const std::filesystem::path &path);

    void SetupEtc(const std::filesystem::path &etc, const std::optional<std::filesystem::path> &seed);

    void MergeSetup(const std::filesystem::path &root, const Setup &setup);

    std::vector<std::string> CheckSetup(const std::filesystem::path &etc);

    inline const char *const TouchpadResolutionsPath = "/run/yeetmouse/touchpads";
    inline const char *const KWinCustomPoints = "pointerAccelerationCustomPointsMotion";
    inline const char *const KWinCustomProfile = "pointerAccelerationProfileCustom";
    inline const char *const KWinAdaptiveProfile = "pointerAccelerationProfileAdaptive";
    inline const char *const KWinFlatProfile = "pointerAccelerationProfileFlat";
    inline constexpr std::size_t TouchpadCurvePoints = 64;
    inline constexpr double TouchpadCurveTopSpeed = 100;
    inline constexpr double LibinputFlatTouchpadSlowdown = 0.2968;
    inline constexpr double LibinputCurveLimit = 10000;
    /* The resolution a libinput curve is sampled at when nothing says
     * otherwise: 1000 DPI, the output DPI Raw Accel itself defaults to. */
    inline constexpr double LibinputDefaultResolution = 1000.0 / 25.4;

    struct TouchpadCurve {
        double step = 0;
        std::vector<double> points;
    };

    /* Samples a profile as the one speed function libinput takes: 64 points
     * from rest to TouchpadCurveTopSpeed counts/ms. The touchpad path feeds
     * these to KWin; yeetmousectl export-libinput hands them to games and
     * anti-cheats that block virtual uinput devices. `resolution` is the
     * device's resolution in units per millimetre. */
    TouchpadCurve SampleCurve(const Parameters &profile, double resolution);

    std::string TouchpadCurveText(const TouchpadCurve &curve);

    std::map<std::string, double> ReadTouchpadResolutions(std::istream &stream);

    std::optional<double> TouchpadResolution(uint16_t vendor, uint16_t product);

    void RecordTouchpadResolutions();

    bool KWinTakesTouchpadCurves(const std::string &event);

    void SetTouchpadCurve(const std::string &event, const TouchpadCurve &curve);

    void UseKWinTouchpadProfile(const std::string &event, bool adaptive);

    class GameClaim {
    public:
        explicit GameClaim(const std::string &name);

        ~GameClaim();

        GameClaim(const GameClaim &) = delete;

        GameClaim &operator=(const GameClaim &) = delete;

    private:
        std::unique_ptr<Backend::ClaimHandle> handle;
    };

    std::string RuntimePath(const char *name);
    long RunningPid(const char *pid_name);
    int ClaimPidLock(const char *pid_name, long *holder = nullptr);
    void ReleasePidLock(int lock_fd, const char *pid_name);
    void TerminatePid(long pid, int timeout_ms = 200);
    long LaunchCompanion(const char *exe_name);
    std::filesystem::path GuiConfigPath();
    std::optional<bool> ReadCloseToTray(const std::filesystem::path &path);
    void WriteCloseToTray(const std::filesystem::path &path, bool close_to_tray);
}

#endif
