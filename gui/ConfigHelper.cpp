#include "ConfigHelper.h"
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace ConfigHelper {
    void (*PumpDialogEvents)();
    std::optional<std::string> ChooseFile(const std::string &title, bool save) {
        int output[2];
        if (pipe(output) != 0)
            return std::nullopt;

        std::vector<std::string> args = {"zenity", "--file-selection", "--title=" + title};
        if (save)
            args.emplace_back("--save");
        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) != nullptr)
            args.push_back("--filename=" + std::string(cwd) + "/");
        std::vector<char *> argv;
        for (std::string &arg : args)
            argv.push_back(arg.data());
        argv.push_back(nullptr);

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
        posix_spawn_file_actions_addclose(&actions, output[0]);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
        pid_t zenity = 0;
        int spawned = posix_spawnp(&zenity, "zenity", &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        close(output[1]);
        if (spawned != 0) {
            close(output[0]);
            return std::nullopt;
        }

        std::string path;
        char buffer[512];
        /* Keep the window pumped while the dialog is up: a surface nobody
         * polls is flagged as not responding, on Wayland most of all. The
         * pipe closing is the dialog's end; a poll timeout just gives the
         * event loop another turn. An empty pipe at the end reports
         * POLLHUP without POLLIN, so reading waits for either. */
        for (;;) {
            struct pollfd wait = {output[0], POLLIN, 0};
            int ready = poll(&wait, 1, 50);

            if (ready < 0 && errno != EINTR)
                break;
            if (wait.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) {
                ssize_t got = read(output[0], buffer, sizeof(buffer));

                if (got > 0) {
                    path.append(buffer, static_cast<std::size_t>(got));
                } else if (got == 0) {
                    break; /* the dialog ended */
                } else if (errno != EINTR && errno != EAGAIN) {
                    break; /* the pipe itself broke */
                }
            }
            if (PumpDialogEvents)
                PumpDialogEvents();
        }
        close(output[0]);
        int status = 0;
        while (waitpid(zenity, &status, 0) < 0 && errno == EINTR)
            ;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            return std::nullopt;
        if (!path.empty() && path.back() == '\n')
            path.pop_back();
        if (path.empty())
            return std::nullopt;
        return path;
    }
}

namespace ConfigHelper {
    std::string ExportPlainText(Parameters params, bool save_to_file) {
        std::stringstream res_ss;
        res_ss << std::setprecision(std::numeric_limits<float>::max_digits10);

        try {
            res_ss << "sens=" << params.sens << std::endl;
            res_ss << "ratioYX=" << (params.useAnisotropy ? params.ratioYX : 1) << std::endl;
            res_ss << "outCap=" << params.outCap << std::endl;
            res_ss << "inCap=" << params.inCap << std::endl;
            res_ss << "offset=" << params.offset << std::endl;
            res_ss << "accel=" << params.accel << std::endl;
            res_ss << "exponent=" << params.exponent << std::endl;
            res_ss << "midpoint=" << params.midpoint << std::endl;
            res_ss << "motivity=" << params.motivity << std::endl;
            res_ss << "preScale=" << params.preScale << std::endl;
            res_ss << "accelMode=" << AccelMode2EnumString(params.accelMode) << std::endl;
            res_ss << "useSmoothing=" << params.useSmoothing << std::endl;
            res_ss << "rotation=" << params.rotation << std::endl;
            res_ss << "as_threshold=" << params.asThreshold << std::endl;
            res_ss << "as_angle=" << params.asAngle << std::endl;
            res_ss << "minTime=" << params.minTime << std::endl;
            res_ss << "maxTime=" << params.maxTime << std::endl;
            res_ss << "fixedTime=" << params.fixedTime << std::endl;
            res_ss << "truncateCarry=" << params.truncateCarry << std::endl;
            res_ss << "clockOnAnyReport=" << params.clockOnAnyReport << std::endl;
            res_ss << "exactMath=" << params.exactMath << std::endl;
            res_ss << "lpNorm=" << params.lpNorm << std::endl;
            res_ss << "domainX=" << params.domainX << std::endl;
            res_ss << "domainY=" << params.domainY << std::endl;
            res_ss << "rangeX=" << params.rangeX << std::endl;
            res_ss << "rangeY=" << params.rangeY << std::endl;
            res_ss << "byComponent=" << params.byComponent << std::endl;
            res_ss << "inputSmoothHalfLife=" << params.inputSmoothHalfLife << std::endl;
            res_ss << "scaleSmoothHalfLife=" << params.scaleSmoothHalfLife << std::endl;
            res_ss << "outputSmoothHalfLife=" << params.outputSmoothHalfLife << std::endl;
            res_ss << "axisSnap=" << params.axisSnap << std::endl;
            res_ss << "speedClamp=" << params.speedClamp << std::endl;
            res_ss << "ratioLR=" << params.ratioLR << std::endl;
            res_ss << "ratioUD=" << params.ratioUD << std::endl;
            res_ss << "accelModeY=" << AccelMode2EnumString(params.yCurve.accelMode) << std::endl;
            res_ss << "accelY=" << params.yCurve.accel << std::endl;
            res_ss << "exponentY=" << params.yCurve.exponent << std::endl;
            res_ss << "midpointY=" << params.yCurve.midpoint << std::endl;
            res_ss << "motivityY=" << params.yCurve.motivity << std::endl;
            res_ss << "useSmoothingY=" << params.yCurve.useSmoothing << std::endl;
            res_ss << "inputOffsetY=" << params.yCurve.inputOffset << std::endl;
            res_ss << "legacyCapY=" << params.yCurve.legacyCap << std::endl;
            res_ss << "lutVelocityY=" << params.yCurve.lutVelocity << std::endl;
            res_ss << "LUT_size_y=" << params.yCurve.lutSize << std::endl;
            res_ss << "LUT_data_y=" << DriverHelper::EncodeLutData(params.yCurve.lutDataX, params.yCurve.lutDataY, params.yCurve.lutSize, true) << std::endl;
            res_ss << "inputOffset=" << params.inputOffset << std::endl;
            res_ss << "legacyCap=" << params.legacyCap << std::endl;
            res_ss << "lutVelocity=" << params.lutVelocity << std::endl;
            res_ss << "LUT_size=" << params.lutSize << std::endl;
            res_ss << "LUT_data=" << DriverHelper::EncodeLutData(params.lutDataX, params.lutDataY, params.lutSize, true) << std::endl;
            res_ss << "CC_data_aggregate=" << params.customCurve.ExportCustomCurve();

            if (save_to_file) {
                auto out_path = ChooseFile("Save Config", true);
                if (!out_path)
                    return "";
                std::ofstream out_file(*out_path);

                if (!out_file.good())
                    return "";

                out_file << res_ss.str();

                out_file.close();
            }
            return res_ss.str();
        } catch (std::exception &ex) {
            printf("Failed Export: %s\n", ex.what());
        }

        return "";
    }

    std::string ExportConfig(Parameters params, bool save_to_file) {
        try {
            std::stringstream res_ss;
            res_ss << std::setprecision(std::numeric_limits<float>::max_digits10);

            res_ss << "#define SENSITIVITY " << params.sens << std::endl;
            res_ss << "#define RATIO_YX " << (params.useAnisotropy ? params.ratioYX : 1) << std::endl;
            res_ss << "#define OUTPUT_CAP " << params.outCap << std::endl;
            res_ss << "#define INPUT_CAP " << params.inCap << std::endl;
            res_ss << "#define OFFSET " << params.offset << std::endl;
            res_ss << "#define ACCELERATION " << params.accel << std::endl;
            res_ss << "#define EXPONENT " << params.exponent << std::endl;
            res_ss << "#define MIDPOINT " << params.midpoint << std::endl;
            res_ss << "#define MOTIVITY " << params.motivity << std::endl;
            res_ss << "#define PRESCALE " << params.preScale << std::endl;
            res_ss << "#define ACCELERATION_MODE " << AccelMode2EnumString(params.accelMode) << std::endl;
            res_ss << "#define USE_SMOOTHING " << params.useSmoothing << std::endl;
            res_ss << "#define ROTATION_ANGLE " << (params.rotation * DEG2RAD) << std::endl;
            res_ss << "#define ANGLE_SNAPPING_THRESHOLD " << (params.asThreshold * DEG2RAD) << std::endl;
            res_ss << "#define ANGLE_SNAPPING_ANGLE " << (params.asAngle * DEG2RAD) << std::endl;
            res_ss << "#define MIN_TIME " << params.minTime << std::endl;
            res_ss << "#define MAX_TIME " << params.maxTime << std::endl;
            res_ss << "#define FIXED_TIME " << params.fixedTime << std::endl;
            res_ss << "#define TRUNCATE_CARRY " << params.truncateCarry << std::endl;
            res_ss << "#define CLOCK_ON_ANY_REPORT " << params.clockOnAnyReport << std::endl;
            res_ss << "#define EXACT_MATH " << params.exactMath << std::endl;
            res_ss << "#define LP_NORM " << params.lpNorm << std::endl;
            res_ss << "#define DOMAIN_X " << params.domainX << std::endl;
            res_ss << "#define DOMAIN_Y " << params.domainY << std::endl;
            res_ss << "#define RANGE_X " << params.rangeX << std::endl;
            res_ss << "#define RANGE_Y " << params.rangeY << std::endl;
            res_ss << "#define BY_COMPONENT " << params.byComponent << std::endl;
            res_ss << "#define INPUT_SMOOTH_HALF_LIFE " << params.inputSmoothHalfLife << std::endl;
            res_ss << "#define SCALE_SMOOTH_HALF_LIFE " << params.scaleSmoothHalfLife << std::endl;
            res_ss << "#define OUTPUT_SMOOTH_HALF_LIFE " << params.outputSmoothHalfLife << std::endl;
            res_ss << "#define AXIS_SNAP " << (params.axisSnap * DEG2RAD) << std::endl;
            res_ss << "#define SPEED_CLAMP " << params.speedClamp << std::endl;
            res_ss << "#define RATIO_LR " << params.ratioLR << std::endl;
            res_ss << "#define RATIO_UD " << params.ratioUD << std::endl;
            res_ss << "#define ACCELERATION_MODE_Y " << AccelMode2EnumString(params.yCurve.accelMode) << std::endl;
            res_ss << "#define ACCELERATION_Y " << params.yCurve.accel << std::endl;
            res_ss << "#define EXPONENT_Y " << params.yCurve.exponent << std::endl;
            res_ss << "#define MIDPOINT_Y " << params.yCurve.midpoint << std::endl;
            res_ss << "#define MOTIVITY_Y " << params.yCurve.motivity << std::endl;
            res_ss << "#define USE_SMOOTHING_Y " << params.yCurve.useSmoothing << std::endl;
            res_ss << "#define INPUT_OFFSET_Y " << params.yCurve.inputOffset << std::endl;
            res_ss << "#define LEGACY_CAP_Y " << params.yCurve.legacyCap << std::endl;
            res_ss << "#define LUT_VELOCITY_Y " << params.yCurve.lutVelocity << std::endl;
            res_ss << "#define LUT_SIZE_Y " << params.yCurve.lutSize << std::endl;
            res_ss << "#define LUT_DATA_Y " << DriverHelper::EncodeLutData(
                params.yCurve.lutDataX, params.yCurve.lutDataY, params.yCurve.lutSize, false) << std::endl;
            res_ss << "#define INPUT_OFFSET " << params.inputOffset << std::endl;
            res_ss << "#define LEGACY_CAP " << params.legacyCap << std::endl;
            res_ss << "#define LUT_VELOCITY " << params.lutVelocity << std::endl;
            res_ss << "#define LUT_SIZE " << params.lutSize << std::endl;
            res_ss << "#define LUT_DATA " << DriverHelper::EncodeLutData(
                params.lutDataX, params.lutDataY, params.lutSize, false) << std::endl;
            res_ss << "#define CC_DATA_AGGREGATE " << params.customCurve.ExportCustomCurve();

            if (save_to_file) {
                auto out_path = ChooseFile("Save Config", true);
                if (!out_path)
                    return "";
                std::ofstream out_file(*out_path);

                if (!out_file.good())
                    return "";

                out_file << res_ss.str();

                out_file.close();
            }
            return res_ss.str();
        } catch (std::exception &ex) {
            printf("Failed Export: %s\n", ex.what());
        }

        return "";
    }

    bool ImportFile(char *lut_data, Parameters &params) {
        auto filepath = ChooseFile("Select a config file", false);

        if (!filepath)
            return false;

        bool is_config_h = false;
        try {
            is_config_h = filepath->size() >= 2 && filepath->compare(filepath->size() - 2, 2, ".h") == 0;

            std::ifstream file(*filepath);

            if (!file.good())
                return {};

            if (auto res = ImportAny(file, lut_data, is_config_h))
                params = res.value();
            else
                return false;

        } catch (std::exception &ex) {
            printf("Import error: %s\n", ex.what());
            return false;
        }

        return true;
    }

    bool ImportClipboard(char *lut_data, const char *clipboard, Parameters &params) {
        if (clipboard == nullptr)
            return false;

        bool is_config_h = false;
        try {
            std::stringstream sstream(clipboard);

            if (auto res = ImportAny(sstream, lut_data, is_config_h))
                params = res.value();
            else
                return false;
        } catch (std::exception &ex) {
            printf("Import error: %s\n", ex.what());
            return false;
        }

        return true;
    }
} // ConfigHelper
