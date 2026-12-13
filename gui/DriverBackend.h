#ifndef GUI_DRIVERBACKEND_H
#define GUI_DRIVERBACKEND_H

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "../shared_definitions.h"

namespace Profiles::Backend {
    enum class Kind {
        None,
        Userspace,
        Kernel,
    };

    enum class Selection {
        Auto,
        Userspace,
        Kernel,
    };

    struct Info {
        Kind kind = Kind::None;
        const char *name = "";
        const char *status_label = "";
        const char *status_tip = "";
    };

    class ParamReader {
    public:
        virtual ~ParamReader() = default;

        virtual bool Read(const std::string &name, std::string &text) = 0;
    };

    class ClaimHandle {
    public:
        virtual ~ClaimHandle() = default;
    };

    class Transport {
    public:
        virtual ~Transport() = default;

        virtual Kind GetKind() const = 0;
        virtual const char *DisplayName() const = 0;
        virtual const char *LiveStatusLabel() const = 0;
        virtual const char *LiveStatusTip() const = 0;
        virtual std::string ShortProblem(int error_code) const = 0;
        virtual std::string WriteFailureDetail(const std::string &target) const = 0;
        virtual std::string ReadFailureDetail() const = 0;

        virtual std::string ReadStatus() = 0;
        virtual void LoadProfile(const yeetmouse_profile_args &args) = 0;
        virtual void DropProfile(const std::string &name) = 0;
        virtual void SetDevices(const yeetmouse_devices_args &args) = 0;
        virtual std::unique_ptr<ParamReader> OpenParams() = 0;
        virtual bool WriteParam(const std::string &name, const std::string &value) = 0;
        virtual bool ApplyParams() = 0;
        virtual std::optional<std::string> ConsumeProblem() = 0;
        virtual std::unique_ptr<ClaimHandle> Claim(const std::string &name) = 0;
    };

    Selection ParseSelection(const std::string &value);
    void SetSelection(Selection selection);
    Selection ConfiguredSelection();

    bool UsingUserspace();
    Kind DetectKind();
    Info Describe();
    std::string ShortProblem(int error_code);
    std::string DriverError(int error);

    Transport &Active();
}

#endif
