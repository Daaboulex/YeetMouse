#include "DriverBackend.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

#include "../daemon/ipc.h"
#include "Profiles.h"

namespace Profiles::Backend {
    std::string DriverError(int error) {
        switch (error) {
            case EINVAL:
                return "the driver refused the values";
            case ENOENT:
                return "a profile it names is not loaded in the driver";
            case EBUSY:
                return "a device line or a running game still uses that profile";
            case ENOSPC:
                return "the driver already holds " + std::to_string(YEETMOUSE_MAX_PROFILES) + " profiles or " +
                       std::to_string(YEETMOUSE_MAX_CLAIMS) + " games";
            default:
                return std::strerror(error);
        }
    }

    namespace {
        constexpr const char *SysfsParamsDir = "/sys/module/yeetmouse/parameters/";
        constexpr const char *SysfsModuleDir = "/sys/module/yeetmouse";

        std::optional<Selection> forced_selection;

        std::string LowerAscii(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        class KernelDevice {
        public:
            KernelDevice() : fd(open(DevicePath, O_RDWR | O_CLOEXEC)) {
                if (fd < 0) {
                    int error = errno;
                    throw Refused(std::string("cannot open ") + DevicePath + ": " + std::strerror(error) +
                                      "; is the yeetmouse module loaded and are you in the yeetmouse group?",
                                  error);
                }
            }

            ~KernelDevice() {
                if (fd >= 0)
                    close(fd);
            }

            KernelDevice(const KernelDevice &) = delete;
            KernelDevice &operator=(const KernelDevice &) = delete;

            void Call(unsigned long request, const void *args, const std::string &what) const {
                if (ioctl(fd, request, args) != 0) {
                    int error = errno;
                    throw Refused(what + ": " + DriverError(error), error);
                }
            }

        private:
            int fd;
        };

        class KernelClaimHandle final : public ClaimHandle {
        public:
            explicit KernelClaimHandle(const std::string &name) : fd(open(DevicePath, O_RDWR | O_CLOEXEC)) {
                if (fd < 0) {
                    int error = errno;
                    throw Refused(std::string("cannot open ") + DevicePath + ": " + std::strerror(error), error);
                }
                yeetmouse_name_args args{};
                if (name.size() < YEETMOUSE_NAME_LEN)
                    std::copy(name.begin(), name.end(), args.name);
                if (ioctl(fd, YEETMOUSE_IOCTL_CLAIM, &args) != 0) {
                    int error = errno;
                    close(fd);
                    fd = -1;
                    throw Refused("claiming profile \"" + name + "\": " + DriverError(error), error);
                }
            }

            ~KernelClaimHandle() override {
                if (fd >= 0)
                    close(fd);
            }

        private:
            int fd;
        };

        class DaemonClaimHandle final : public ClaimHandle {
        public:
            explicit DaemonClaimHandle(const std::string &name)
                : connection(std::make_unique<Daemon::Connection>()) {
                connection->Claim(name);
            }

        private:
            std::unique_ptr<Daemon::Connection> connection;
        };

        class SysfsParamReader final : public ParamReader {
        public:
            bool Read(const std::string &name, std::string &text) override {
                std::ifstream file(std::string(SysfsParamsDir) + name);
                if (!file.is_open())
                    return false;
                std::stringstream ss;
                ss << file.rdbuf();
                text = ss.str();
                return true;
            }
        };

        class DaemonParamReader final : public ParamReader {
        public:
            explicit DaemonParamReader(std::map<std::string, std::string> values) : values(std::move(values)) {}

            bool Read(const std::string &name, std::string &text) override {
                auto found = values.find(name);
                if (found == values.end())
                    return false;
                text = found->second;
                return true;
            }

        private:
            std::map<std::string, std::string> values;
        };

        class DaemonTransport final : public Transport {
        public:
            Kind GetKind() const override { return Kind::Userspace; }
            const char *DisplayName() const override { return "yeetmoused"; }
            const char *LiveStatusLabel() const override { return "Userspace daemon live"; }
            const char *LiveStatusTip() const override {
                return "yeetmoused answers on its socket and reports its settings";
            }

            std::string ShortProblem(int error_code) const override {
                switch (error_code) {
                    case ECONNREFUSED:
                    case ENOENT:
                        return "yeetmoused is not running";
                    case EACCES:
                        return "Cannot reach yeetmoused";
                    case EPROTO:
                        return "yeetmoused and these tools disagree";
                    default:
                        return "yeetmoused unreadable";
                }
            }

            std::string WriteFailureDetail(const std::string &target) const override {
                return target + ": yeetmoused rejected or could not receive the parameters";
            }

            std::string ReadFailureDetail() const override {
                return "Failed to read the parameters from yeetmoused: is yeetmoused running?";
            }

            std::string ReadStatus() override { return Daemon::Status(); }

            void LoadProfile(const yeetmouse_profile_args &args) override {
                try {
                    Daemon::LoadProfile(args);
                } catch (const Refused &refused) {
                    throw Refused(std::string("loading profile \"") + args.name + "\": " + refused.what(),
                                  refused.code);
                }
            }

            void DropProfile(const std::string &name) override {
                try {
                    Daemon::DropProfile(name);
                } catch (const Refused &refused) {
                    throw Refused("dropping profile \"" + name + "\": " + refused.what(), refused.code);
                }
            }

            void SetDevices(const yeetmouse_devices_args &args) override {
                try {
                    Daemon::SetDevices(args);
                } catch (const Refused &refused) {
                    throw Refused(std::string("setting devices.conf: ") + refused.what(), refused.code);
                }
            }

            std::unique_ptr<ParamReader> OpenParams() override {
                return std::make_unique<DaemonParamReader>(Daemon::GetParams());
            }

            bool WriteParam(const std::string &name, const std::string &value) override {
                try {
                    Daemon::SetParam(name, value);
                    return true;
                } catch (const Refused &) {
                    return false;
                }
            }

            bool ApplyParams() override {
                try {
                    Daemon::Apply();
                    return true;
                } catch (const Refused &) {
                    return false;
                }
            }

            std::optional<std::string> ConsumeProblem() override { return Daemon::ConsumeProblem(); }

            std::unique_ptr<ClaimHandle> Claim(const std::string &name) override {
                return std::make_unique<DaemonClaimHandle>(name);
            }
        };

        class KernelTransport final : public Transport {
        public:
            Kind GetKind() const override { return Kind::Kernel; }
            const char *DisplayName() const override { return "yeetmouse kernel driver"; }
            const char *LiveStatusLabel() const override { return "Kernel driver live"; }
            const char *LiveStatusTip() const override {
                return "The kernel driver is loaded and reports its settings";
            }

            std::string ShortProblem(int error_code) const override {
                switch (error_code) {
                    case EPROTO:
                        return "Reboot to load the new driver";
                    case ENOENT:
                        if (ConfiguredSelection() == Selection::Auto && !std::filesystem::exists(SysfsModuleDir))
                            return "Driver/daemon not running";
                        return "Driver not loaded";
                    case EACCES:
                        return "Not in the yeetmouse group";
                    default:
                        return "Driver unreadable";
                }
            }

            std::string WriteFailureDetail(const std::string &target) const override {
                return target + " was not applied: the parameters under " + std::string(SysfsParamsDir) +
                       " could not be written";
            }

            std::string ReadFailureDetail() const override {
                return "Failed to read the driver parameters under " + std::string(SysfsParamsDir) +
                       ": is the module loaded?";
            }

            std::string ReadStatus() override {
                int fd = open(DevicePath, O_RDONLY | O_CLOEXEC);
                if (fd < 0) {
                    int error = errno;
                    if (error == ENOENT && std::filesystem::exists(SysfsModuleDir))
                        throw Refused("the loaded yeetmouse driver is older than these tools; reboot to load the new one",
                                      EPROTO);
                    if (error == ENOENT) {
                        if (ConfiguredSelection() == Selection::Auto)
                            throw Refused("neither yeetmoused nor the yeetmouse driver is running", error);
                        throw Refused("the yeetmouse driver is not loaded", error);
                    }
                    if (error == EACCES)
                        throw Refused(std::string("cannot read ") + DevicePath +
                                          ": join the yeetmouse group, then log out and back in",
                                      error);
                    throw Refused(std::string("cannot open ") + DevicePath + ": " + std::strerror(error), error);
                }
                std::string text;
                char buffer[4096];
                for (;;) {
                    ssize_t count = read(fd, buffer, sizeof(buffer));
                    if (count < 0 && errno == EINTR)
                        continue;
                    if (count <= 0) {
                        int error = count < 0 ? errno : 0;
                        close(fd);
                        if (error == EINVAL)
                            throw Refused(
                                "the loaded yeetmouse driver is older than these tools; reboot to load the new one",
                                EPROTO);
                        if (error)
                            throw Refused(std::string("cannot read ") + DevicePath + ": " + std::strerror(error),
                                          error);
                        break;
                    }
                    text.append(buffer, static_cast<std::size_t>(count));
                }
                return text;
            }

            void LoadProfile(const yeetmouse_profile_args &args) override {
                KernelDevice().Call(YEETMOUSE_IOCTL_LOAD_PROFILE, &args,
                                    std::string("loading profile \"") + args.name + "\"");
            }

            void DropProfile(const std::string &name) override {
                yeetmouse_name_args args{};
                if (name.size() >= YEETMOUSE_NAME_LEN)
                    throw Refused("\"" + name + "\" is not a valid profile name");
                std::copy(name.begin(), name.end(), args.name);
                KernelDevice().Call(YEETMOUSE_IOCTL_DROP_PROFILE, &args, "dropping profile \"" + name + "\"");
            }

            void SetDevices(const yeetmouse_devices_args &args) override {
                KernelDevice().Call(YEETMOUSE_IOCTL_SET_DEVICES, &args, "setting devices.conf");
            }

            std::unique_ptr<ParamReader> OpenParams() override {
                return std::make_unique<SysfsParamReader>();
            }

            bool WriteParam(const std::string &name, const std::string &value) override {
                try {
                    std::ofstream file(std::string(SysfsParamsDir) + name);
                    if (!file.is_open() || file.fail())
                        return false;
                    file << value;
                    file.close();
                    return !file.fail();
                } catch (std::exception &ex) {
                    fprintf(stderr, "Error when saving parameter %s (%s)\n", name.c_str(), ex.what());
                    return false;
                }
            }

            bool ApplyParams() override { return WriteParam("update", "1"); }

            std::optional<std::string> ConsumeProblem() override { return std::nullopt; }

            std::unique_ptr<ClaimHandle> Claim(const std::string &name) override {
                return std::make_unique<KernelClaimHandle>(name);
            }
        };

        DaemonTransport &DaemonInstance() {
            static DaemonTransport instance;
            return instance;
        }

        KernelTransport &KernelInstance() {
            static KernelTransport instance;
            return instance;
        }
    } // namespace

    Selection ParseSelection(const std::string &value) {
        std::string lower = LowerAscii(value);
        if (lower.empty() || lower == "auto")
            return Selection::Auto;
        if (lower == "userspace" || lower == "daemon" || lower == "yeetmoused")
            return Selection::Userspace;
        if (lower == "kernel" || lower == "driver" || lower == "module")
            return Selection::Kernel;
        throw Refused("unknown backend \"" + value + "\": use auto, userspace or kernel");
    }

    void SetSelection(Selection selection) { forced_selection = selection; }

    Selection ConfiguredSelection() {
        if (forced_selection)
            return *forced_selection;
        const char *env = std::getenv("YEETMOUSE_BACKEND");
        if (!env || !env[0])
            return Selection::Auto;
        try {
            return ParseSelection(env);
        } catch (const Refused &) {
            return Selection::Auto;
        }
    }

    bool UsingUserspace() {
        switch (ConfiguredSelection()) {
            case Selection::Userspace:
                return true;
            case Selection::Kernel:
                return false;
            case Selection::Auto:
                return Daemon::Active();
        }
        return false;
    }

    Kind DetectKind() {
        if (UsingUserspace())
            return Kind::Userspace;
        if (ConfiguredSelection() == Selection::Kernel || std::filesystem::exists(SysfsModuleDir))
            return Kind::Kernel;
        return Kind::None;
    }

    Info Describe() {
        Transport &transport = Active();
        return Info{transport.GetKind(), transport.DisplayName(), transport.LiveStatusLabel(),
                    transport.LiveStatusTip()};
    }

    std::string ShortProblem(int error_code) { return Active().ShortProblem(error_code); }

    Transport &Active() {
        if (UsingUserspace())
            return DaemonInstance();
        return KernelInstance();
    }
} // namespace Profiles::Backend

namespace Profiles::Daemon {
    namespace {
        std::string last_problem;
        std::unique_ptr<Connection> shared;

        bool IsSocket(const std::string &path) {
            struct stat info;
            return stat(path.c_str(), &info) == 0 && S_ISSOCK(info.st_mode);
        }

        /* YEETMOUSE_SOCKET wins when set; otherwise the first candidate
         * that exists, in the order clients document. */
        std::string FindSocket() {
            const char *env = getenv("YEETMOUSE_SOCKET");

            if (env && env[0])
                return env;
            const char *runtime = getenv("XDG_RUNTIME_DIR");

            if (runtime && runtime[0]) {
                std::string path = std::string(runtime) + "/yeetmouse.sock";
                if (IsSocket(path))
                    return path;
            }
            if (IsSocket("/run/yeetmouse.sock"))
                return "/run/yeetmouse.sock";
            return "";
        }

        void ReadFull(int fd, void *buffer, std::size_t length) {
            char *bytes = static_cast<char *>(buffer);

            while (length) {
                ssize_t got = read(fd, bytes, length);
                if (got < 0) {
                    if (errno == EINTR)
                        continue;
                    throw Refused(std::string("cannot read from yeetmoused: ") + std::strerror(errno), errno);
                }
                if (got == 0)
                    throw Refused("yeetmoused closed the connection", ECONNRESET);
                bytes += got;
                length -= static_cast<std::size_t>(got);
            }
        }

        void WriteFull(int fd, const void *buffer, std::size_t length) {
            const char *bytes = static_cast<const char *>(buffer);

            while (length) {
                /* MSG_NOSIGNAL: a daemon that went away is an error to
                 * report, not a signal that kills the client. */
                ssize_t sent = send(fd, bytes, length, MSG_NOSIGNAL);
                if (sent < 0) {
                    if (errno == EINTR)
                        continue;
                    throw Refused(std::string("cannot write to yeetmoused: ") + std::strerror(errno), errno);
                }
                bytes += sent;
                length -= static_cast<std::size_t>(sent);
            }
        }

        /* The daemon's refusal text when it sent one, the kernel's errno
         * wording otherwise. */
        std::string ProblemText(int status, const std::string &reply) {
            if (!reply.empty() && reply.back() == '\0') {
                std::string text(reply, 0, reply.size() - 1);

                if (!text.empty())
                    return text;
            }
            return Backend::DriverError(status < 0 ? -status : status);
        }

        int SharedRequest(__u32 command, const void *payload, std::size_t length, std::string &reply) {
            if (!shared)
                shared = std::make_unique<Connection>();
            try {
                return shared->Request(command, payload, length, reply);
            } catch (const Refused &refused) {
                /* A missing or refused socket means the daemon is not
                 * running; only a connection that broke mid-flight is
                 * worth one reconnect. */
                if (refused.code == ENOENT || refused.code == ECONNREFUSED)
                    throw;
                shared = std::make_unique<Connection>();
                return shared->Request(command, payload, length, reply);
            }
        }

        std::string Strip(const std::string &text) {
            if (!text.empty() && text.back() == '\0')
                return text.substr(0, text.size() - 1);
            return text;
        }
    } // namespace

    bool Active() {
        std::string socket = FindSocket();

        return !socket.empty() && IsSocket(socket);
    }

    Connection::Connection() : fd(-1) {
        std::string path = FindSocket();

        if (path.empty())
            throw Refused("yeetmoused is not running: no socket in YEETMOUSE_SOCKET, "
                          "$XDG_RUNTIME_DIR/yeetmouse.sock or /run/yeetmouse.sock",
                          ENOENT);
        /* A service starting up may not have created its socket yet; a
         * second is far more than the gap between the two units. */
        for (int attempt = 0;; attempt++) {
            fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (fd < 0)
                throw Refused(std::string("cannot create a yeetmoused socket: ") + std::strerror(errno), errno);
            struct sockaddr_un address = {};

            address.sun_family = AF_UNIX;
            snprintf(address.sun_path, sizeof(address.sun_path), "%s", path.c_str());
            if (connect(fd, reinterpret_cast<const struct sockaddr *>(&address), sizeof(address)) == 0)
                return;
            int error = errno;

            close(fd);
            fd = -1;
            if (attempt >= 10)
                throw Refused("cannot talk to yeetmoused on " + path + ": " + std::strerror(error), error);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    Connection::~Connection() {
        if (fd >= 0)
            close(fd); /* the daemon releases this connection's claims */
    }

    int Connection::Request(__u32 command, const void *payload, std::size_t length, std::string &reply) {
        struct yeetmouse_ipc_header header = {YEETMOUSE_IPC_VERSION, command, static_cast<__u32>(length), 0};
        struct yeetmouse_ipc_reply reply_header = {};

        WriteFull(fd, &header, sizeof(header));
        if (length)
            WriteFull(fd, payload, length);
        ReadFull(fd, &reply_header, sizeof(reply_header));
        if (reply_header.version != YEETMOUSE_IPC_VERSION)
            throw Refused("yeetmoused and these tools speak different IPC versions", EPROTO);
        reply.resize(reply_header.length);
        if (reply_header.length)
            ReadFull(fd, &reply[0], reply_header.length);
        return reply_header.status;
    }

    void Connection::Claim(const std::string &name) {
        struct yeetmouse_name_args args = {};
        std::string reply;
        int status;

        if (name.size() >= YEETMOUSE_NAME_LEN)
            throw Refused("\"" + name + "\" is not a valid profile name");
        std::copy(name.begin(), name.end(), args.name);
        status = Request(YEETMOUSE_IPC_CLAIM, &args, sizeof(args), reply);
        if (status)
            throw Refused(ProblemText(status, reply), -status);
    }

    std::string Status() {
        std::string reply;
        int status = SharedRequest(YEETMOUSE_IPC_STATUS, nullptr, 0, reply);

        if (status)
            throw Refused(ProblemText(status, reply), -status);
        return Strip(reply);
    }

    void LoadProfile(const yeetmouse_profile_args &args) {
        std::string reply;
        int status = SharedRequest(YEETMOUSE_IPC_LOAD_PROFILE, &args, sizeof(args), reply);

        if (status) {
            last_problem = ProblemText(status, reply);
            throw Refused(last_problem, -status);
        }
    }

    void DropProfile(const std::string &name) {
        struct yeetmouse_name_args args = {};
        std::string reply;
        int status;

        if (name.size() >= YEETMOUSE_NAME_LEN) {
            last_problem = "\"" + name + "\" is not a valid profile name";
            throw Refused(last_problem, EINVAL);
        }
        std::copy(name.begin(), name.end(), args.name);
        status = SharedRequest(YEETMOUSE_IPC_DROP_PROFILE, &args, sizeof(args), reply);
        if (status) {
            last_problem = ProblemText(status, reply);
            throw Refused(last_problem, -status);
        }
    }

    void SetDevices(const yeetmouse_devices_args &args) {
        std::string reply;
        int status = SharedRequest(YEETMOUSE_IPC_SET_DEVICES, &args, sizeof(args), reply);

        if (status) {
            last_problem = ProblemText(status, reply);
            throw Refused(last_problem, -status);
        }
    }

    std::map<std::string, std::string> GetParams() {
        std::string reply;
        int status = SharedRequest(YEETMOUSE_IPC_GET_PARAMS, nullptr, 0, reply);
        std::map<std::string, std::string> values;
        std::size_t at = 0;

        if (status)
            throw Refused(ProblemText(status, reply), -status);
        while (at + 2 * sizeof(__u32) <= reply.size()) {
            __u32 name_length = 0, value_length = 0;
            std::string name, value;

            memcpy(&name_length, reply.data() + at, sizeof(name_length));
            memcpy(&value_length, reply.data() + at + sizeof(__u32), sizeof(value_length));
            at += sizeof(__u32) * 2;
            if (at + name_length + value_length > reply.size())
                throw Refused("yeetmoused sent a truncated parameter list", EPROTO);
            name.assign(reply.data() + at, name_length);
            value.assign(reply.data() + at + name_length, value_length);
            at += name_length + value_length;
            values[Strip(name)] = Strip(value);
        }
        return values;
    }

    void SetParam(const std::string &name, const std::string &value) {
        std::string payload;
        std::string reply;
        int status;

        payload += name;
        payload += '\0';
        payload += value;
        payload += '\0';
        status = SharedRequest(YEETMOUSE_IPC_SET_PARAM, payload.data(), payload.size(), reply);
        if (status) {
            last_problem = "setting " + name + ": " + ProblemText(status, reply);
            throw Refused(last_problem, -status);
        }
    }

    void Apply() {
        std::string reply;
        int status = SharedRequest(YEETMOUSE_IPC_APPLY, nullptr, 0, reply);

        if (status) {
            last_problem = ProblemText(status, reply);
            throw Refused(last_problem, -status);
        }
    }

    std::optional<std::string> ConsumeProblem() {
        if (last_problem.empty())
            return std::nullopt;
        std::string problem = last_problem;

        last_problem.clear();
        return problem;
    }
} // namespace Profiles::Daemon
