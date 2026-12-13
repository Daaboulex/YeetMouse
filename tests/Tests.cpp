#include "Tests.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <sstream>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "config.h"
#include "TestManager.h"
#include "RawAccelOracle.h"
#include "core/yeetcore.h"
#include "daemon/ipc.h"
#include "daemon/packet.h"
#include "driver/profile_table.h"
#include "gui/ConfigHelper.h"
#include "gui/FunctionHelper.h"
#include "gui/Profiles.h"
#include "gui/RawAccel.h"
#include "tray/TrayModel.h"

//static CachedFunction functions[AccelMode_Count];

void Tests::Initialize() {
    // for (int mode = 1; mode < AccelMode_Count; mode++) {
    //     auto* params = new Parameters;
    //     params->sens = 1;
    //     params->ratioYX = 1;
    //     params->preScale = 1;
    //     params->accelMode = static_cast<AccelMode>(mode);
    //     functions[mode] = CachedFunction(0.1, params);
    //     functions[mode].PreCacheConstants();
    // }
}

bool Tests::TestAccelLinear(float range_min, float range_max) {
    TestSupervisor supervisor{"Linear Mode"};

    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(0.0001f);
        TestManager::SetUseSmoothing(false);
        TestManager::SetMidpoint(0.f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLinear(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(0.0001f);
        TestManager::SetUseSmoothing(true);
        TestManager::SetMidpoint(0.f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLinear(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(0.5f);
        TestManager::SetUseSmoothing(true);
        TestManager::SetMidpoint(2.f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLinear(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(1.f);
        TestManager::SetUseSmoothing(true);
        TestManager::SetMidpoint(1.5f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLinear(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(5.f);
        TestManager::SetUseSmoothing(true);
        TestManager::SetMidpoint(6.f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLinear(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Linear);
        TestManager::SetAcceleration(0.0f);
        TestManager::SetUseSmoothing(true);
        TestManager::SetMidpoint(2.f);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Linear mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelPower(float range_min, float range_max) {
    TestSupervisor supervisor{"Power Mode"};

    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(5.0f);
        TestManager::SetExponent(0.01f);
        TestManager::SetMidpoint(1.0f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);
            //printf("%f, %f, %f\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value));

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(5.0f);
        TestManager::SetExponent(1.0f);
        TestManager::SetMidpoint(5.0f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);
            //printf("%f, %f, %f\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value));

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        // Technically bad values (not possible through GUI)
        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(50.f);
        TestManager::SetExponent(0.001f);
        TestManager::SetMidpoint(5.0f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            fprintf(stderr, "Valid constants (Should be invalid)\n");
            supervisor.result = false;
        }

        // GUI Validation should reject these settings
        if (TestManager::ValidateFunctionGUI())
            supervisor.result = false;

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);

        for (int i = 0; i < BASIC_TEST_STEPS_REDUCED; i++) {
            float t1 = static_cast<float>(i) / BASIC_TEST_STEPS_REDUCED;
            for (int j = 0; j < BASIC_TEST_STEPS_REDUCED; j++) {
                float t2 = static_cast<float>(j) / BASIC_TEST_STEPS_REDUCED;
                float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS_REDUCED;
                auto res = TestManager::AccelPower(value, 1, lerp(0.1f, 1, t1), lerp(0.01f, 8, t2), 0, false);
                // printf("arg_a: %f, arg_b: %f\n", lerp(0.1f, 1, t1), lerp(0.01f, 8, t2));
                // printf("%f, %f, %f\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value));

                // auto modes_const = TestManager::GetModesConstants();
                //printf("offset_x: %f, power_const: %f\n", FP64_ToFloat(modes_const.offset_x), FP64_ToFloat(modes_const.power_constant));

                supervisor.Validate(IsAccelValueGood(res));
                supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            }
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(5.0f);
        TestManager::SetExponent(1.0f);
        TestManager::SetMidpoint(0.1f);
        TestManager::SetMotivity(1.5f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(8.0f);
        TestManager::SetExponent(0.2f);
        TestManager::SetMidpoint(0.1f);
        TestManager::SetMotivity(1.5f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(0.12f);
        TestManager::SetExponent(0.21f);
        TestManager::SetMidpoint(0.9f);
        TestManager::SetMotivity(0.92f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);
            // printf("x: %f, Fixed Point: %f, Floating Point: %f, error: %f, value%i\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value), FP64_ToFloat(res) - TestManager::EvalFloatFunc(value), IsAccelValueGood(res));

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            // printf("Validation: %i\n", supervisor.result);
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(0.12f);
        TestManager::SetExponent(0.21f);
        TestManager::SetMidpoint(0.93f);
        TestManager::SetMotivity(0.92f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(0.12f);
        TestManager::SetExponent(0.21f);
        TestManager::SetMidpoint(0.93f);
        TestManager::SetMotivity(0.92f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (!TestManager::ValidateConstants()) {
            fprintf(stderr, "Invalid constants\n");
            supervisor.result = false;
        }

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);
            // printf("x: %f, Fixed Point: %f, Floating Point: %f, error: %f, value%i\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value), FP64_ToFloat(res) - TestManager::EvalFloatFunc(value), IsAccelValueGood(res));

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            // printf("Validation: %i\n", supervisor.result);
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(0.f);
        TestManager::SetExponent(0.21f);
        TestManager::SetMidpoint(0.93f);
        TestManager::SetMotivity(0.92f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Power);
        TestManager::SetAcceleration(1.25f);
        TestManager::SetExponent(0.15f);
        TestManager::SetMidpoint(20.0f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();
        supervisor.Validate(TestManager::ValidateConstants());
        supervisor.Validate(TestManager::ValidateFunctionGUI());
        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelPower(value);
            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        TestManager::SetExponent(0.05f);
        TestManager::SetMidpoint(4.0f);
        TestManager::UpdateModesConstants();
        supervisor.Validate(!TestManager::ValidateConstants());
        supervisor.Validate(!TestManager::ValidateFunctionGUI());

        supervisor.NextTest();

        auto near = [](FP_LONG actual, double expected) {
            return std::fabs(static_cast<double>(actual) / 4294967296.0 - expected) /
                   std::max(std::fabs(expected), 1e-3) < 1e-4;
        };
        int accepted = 0, refused = 0;
        for (float accel : {0.01f, 0.1f, 1.25f, 10.0f, 1000.0f}) {
            for (float exponent : {0.001f, 0.01f, 0.05f, 0.15f, 0.5f, 1.0f, 2.0f, 4.0f}) {
                for (float midpoint : {0.0f, 0.5f, 2.0f, 4.0f, 20.0f, 100.0f, 10000.0f}) {
                    for (float motivity : {0.0f, 1.0f, 3.0f, 50.0f, 100000.0f}) {
                        for (bool smoothing : {false, true}) {
                            if (smoothing && midpoint >= motivity)
                                continue;
                            Parameters params;
                            params.accelMode = AccelMode_Power;
                            params.accel = accel;
                            params.exponent = exponent;
                            params.midpoint = midpoint;
                            params.motivity = motivity;
                            params.useSmoothing = smoothing;
                            if (!PowerConstantsFit(params)) {
                                refused++;
                                continue;
                            }
                            accepted++;
                            TestManager::ApplyParameters(params);
                            const accel_curve &curve = TestManager::GetProfile().x;
                            double a = accel, e = exponent, m = midpoint, cap = motivity;
                            double offsetX = m != 0 ? std::pow(m / (e + 1), 1 / e) / a : 0;
                            double powerConstant = offsetX * m * e / (e + 1);
                            supervisor.Validate(curve.mode == AccelMode_Power);
                            supervisor.Validate(near(curve.k.offset_x, offsetX) && near(curve.k.power_constant, powerConstant));
                            if (smoothing) {
                                double capX = cap > 0 ? std::pow(cap / (e + 1), 1 / e) / a : 0;
                                double gain = std::pow(a * capX, e) * capX + powerConstant - capX * cap;
                                supervisor.Validate(near(curve.k.cap_x, capX) && near(curve.k.gain_constant, gain));
                            }
                        }
                    }
                }
            }
        }
        supervisor.Validate(accepted > 100 && refused > 100);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Power mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelClassic(float range_min, float range_max) {
    TestSupervisor supervisor{"Classic Mode"};
    try {
        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.01f);
        TestManager::SetExponent(4.f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.01f);
        TestManager::SetExponent(4.f);
        TestManager::SetMidpoint(6.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.1f);
        TestManager::SetExponent(3.f);
        TestManager::SetMidpoint(5.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.1f);
        TestManager::SetExponent(3.f);
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.04f);
        TestManager::SetExponent(9.f);
        TestManager::SetMidpoint(5.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.001f);
        TestManager::SetExponent(4.f);
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelClassic(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.4f);
        TestManager::SetExponent(0.f);
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();
        TestManager::SetAccelMode(AccelMode_Classic);
        TestManager::SetAcceleration(0.4f);
        TestManager::SetExponent(1.f);
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();
        accel_profile still{};
        still.x.mode = AccelMode_Classic;
        still.x.use_smoothing = 1;
        still.x.exponent = FP64_FromInt(2);
        still.x.midpoint = FP64_FromInt(5);
        const char *reason = update_profile_constants(&still);
        supervisor.Validate(reason != nullptr && std::string(reason) == "Classic with Smooth cap needs an Acceleration other than 0");
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Classic mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelMotivity(float range_min, float range_max) {
    TestSupervisor supervisor{"Motivity Mode"};

    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Motivity);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.f);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelMotivity(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Motivity);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(30.f);
        TestManager::UpdateModesConstants();

        for (float value : {0.01f, 1.f, 8.f, 25.f, 30.f, 40.f}) {
            auto res = TestManager::AccelMotivity(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Motivity mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelSynchronous(float range_min, float range_max) {
    TestSupervisor supervisor{"Synchronous Mode"};

    try {
        supervisor.NextTest();

        for (float smoothness : {0.f, 0.02f}) {
            for (bool gain : {false, true}) {
                TestManager::SetAccelMode(AccelMode_Synchronous);
                TestManager::SetExponent(2.f);
                TestManager::SetMidpoint(smoothness);
                TestManager::SetMotivity(1.75f);
                TestManager::SetAcceleration(5.f);
                TestManager::SetUseSmoothing(gain);
                TestManager::UpdateModesConstants();

                for (int i = 1; i <= BASIC_TEST_STEPS; i++) {
                    float x = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
                    auto res = TestManager::AccelSynchronous(x);

                    supervisor.Validate(IsAccelValueGood(res));
                    supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(x)));
                }
            }
        }

        supervisor.NextTest();

        /* Parameter mapping (Rawaccel -> YeetMouse):
         * smooth -> midpoint
         * sync_speed -> accel
         * gamma -> exponent
        */
        TestManager::SetAccelMode(AccelMode_Synchronous);
        TestManager::SetExponent(20.f);
        TestManager::SetMidpoint(4.f);
        TestManager::SetMotivity(1.9f);
        TestManager::SetAcceleration(6.f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        for (int i = 1; i <= BASIC_TEST_STEPS; i++) {
            float x = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelSynchronous(x);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(x)));

            //printf("x: %f, res: %f, float: %f\n", x, FP64_ToFloat(res), TestManager::EvalFloatFunc(x));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Synchronous);
        TestManager::SetExponent(2.f);
        TestManager::SetMidpoint(0.5f);
        TestManager::SetMotivity(1.75f);
        TestManager::SetAcceleration(5.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 1; i <= BASIC_TEST_STEPS; i++) {
            float x = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelSynchronous(x);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(x)));

            //printf("x: %f, res: %f, float: %f\n", x, FP64_ToFloat(res), TestManager::EvalFloatFunc(x));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Synchronous);
        TestManager::SetExponent(20.f);
        TestManager::SetMidpoint(4.f);
        TestManager::SetMotivity(1.9f);
        TestManager::SetAcceleration(6.f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        for (int i = 1; i <= BASIC_TEST_STEPS; i++) {
            float x = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelSynchronous(x);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(x)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Synchronous);
        TestManager::SetExponent(20.f);
        TestManager::SetMidpoint(4.f);
        TestManager::SetMotivity(1.f);
        TestManager::SetAcceleration(6.f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            fprintf(stderr, "Valid constants (Should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Synchronous);
        TestManager::SetExponent(1.5f);
        TestManager::SetMidpoint(3.f);
        TestManager::SetMotivity(10.f);
        TestManager::SetAcceleration(0.02f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 1; i <= BASIC_TEST_STEPS; i++) {
            float x = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelSynchronous(x);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(x)));
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Synchronous mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelNatural(float range_min, float range_max) {
    TestSupervisor supervisor{"Natural Mode"};

    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Natural);
        TestManager::SetAcceleration(1.02f);
        TestManager::SetExponent(5.f);
        TestManager::UpdateModesConstants();
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(false);

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelNatural(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            //printf("res: %f\n", FP64_ToFloat(res));
            //printf("val function: %f\n", TestManager::EvalFloatFunc(value));
        }

        supervisor.NextTest();

        // Test 2
        TestManager::SetAccelMode(AccelMode_Natural);
        TestManager::SetAcceleration(0.041f);
        TestManager::SetExponent(3.f);
        TestManager::SetMidpoint(6.f);
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelNatural(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            // printf("res: %f\n", FP64_ToFloat(res));
            // printf("val function: %f\n", TestManager::EvalFloatFunc(value));
        }

        supervisor.NextTest();

        // Test 3
        TestManager::SetAccelMode(AccelMode_Natural);
        TestManager::SetAcceleration(0.2f);
        TestManager::SetExponent(5.f);
        TestManager::SetMidpoint(0.f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelNatural(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        // Test 4
        TestManager::SetAccelMode(AccelMode_Natural);
        TestManager::SetAcceleration(0.2f);
        TestManager::SetExponent(1.f);
        TestManager::SetMidpoint(0.5f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        // Test 5
        TestManager::SetAccelMode(AccelMode_Natural);
        TestManager::SetAcceleration(0.f);
        TestManager::SetExponent(2.5f);
        TestManager::SetMidpoint(0.5f);
        TestManager::SetUseSmoothing(false);
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Natural mode\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelJump(float range_min, float range_max) {
    TestSupervisor supervisor{"Jump Mode"};

    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.01f);
        TestManager::SetExponent(0.95f); // Smoothness
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelJump(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.01f);
        TestManager::SetExponent(0.01f); // Smoothness
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelJump(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.00f);
        TestManager::SetExponent(0.01f); // Smoothness
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.01f);
        TestManager::SetExponent(0.0f); // Smoothness
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelJump(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.01f);
        TestManager::SetExponent(0.0f); // Smoothness
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelJump(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Jump);
        TestManager::SetAcceleration(4.f);
        TestManager::SetMidpoint(0.01f);
        TestManager::SetExponent(0.0f); // Smoothness
        TestManager::SetUseSmoothing(true);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelJump(value);

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        for (int i = 0; i < BASIC_TEST_STEPS_REDUCED; i++) {
            float t1 = static_cast<float>(i) / BASIC_TEST_STEPS_REDUCED;
            for (int j = 0; j < BASIC_TEST_STEPS_REDUCED; j++) {
                float t2 = static_cast<float>(j) / BASIC_TEST_STEPS_REDUCED;
                float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS_REDUCED;

                auto res = TestManager::AccelJump(value, 5, LERP(0, 1, t1), LERP(0.01, 50, t2), i % 2 == 0);

                // printf("exp = %f, midpoint = %f\n", LERP(0, 1, t1), LERP(0.01, 50, t2));
                // printf("x: %f, res: %f, float: %f\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value));

                supervisor.Validate(IsAccelValueGood(res));
                supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
            }
        }

        supervisor.NextTest();

        TestManager::AccelJump(5.f, 3.f, 0.f, 5.f, false);
        supervisor.Validate(accel_jump(&TestManager::GetProfile().x, FP64_FromInt(5)) == FP64_FromInt(3));
        supervisor.Validate(accel_jump(&TestManager::GetProfile().x, FP64_FromDouble(4.99)) == FP64_1);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in Jump mode\n", ex.what());
        return false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelLUT(float range_min, float range_max) {
    TestSupervisor supervisor{"LUT Mode"};
    try {
        supervisor.NextTest();

        TestManager::SetAccelMode(AccelMode_Lut);
        float values_x[4] = {1, 20, 20, 40};
        float values_y[4] = {1, 1, 2, 2};
        TestManager::SetLutData(values_x, values_y, 4);
        TestManager::UpdateModesConstants();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float value = range_min + static_cast<float>(i) * (range_max - range_min) / BASIC_TEST_STEPS;
            auto res = TestManager::AccelLUT(value);

            //printf("%f, %f, %f\n", value, FP64_ToFloat(res), TestManager::EvalFloatFunc(value));

            supervisor.Validate(IsAccelValueGood(res));
            supervisor.Validate(IsCloseEnoughRelative(res, TestManager::EvalFloatFunc(value)));
        }

        supervisor.NextTest();

        float values_x2[] = {1, 20, 20, 40, 40};
        float values_y2[] = {1, 1, 2, 2, 3};
        TestManager::SetAccelMode(AccelMode_Lut);
        TestManager::SetLutData(values_x2, values_y2, sizeof(values_x2) / sizeof(float));
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        float values_x3[] = {1, 20, 20, 40, 40};
        float values_y3[] = {1, 1, 2, 2, 2};
        TestManager::SetAccelMode(AccelMode_Lut);
        TestManager::SetLutData(values_x3, values_y3, sizeof(values_x3) / sizeof(float));
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        float values_x4[] = {1, 20, 40, 20, 40};
        float values_y4[] = {1, 1, 3, 2, 2};
        TestManager::SetAccelMode(AccelMode_Lut);
        TestManager::SetLutData(values_x4, values_y4, sizeof(values_x4) / sizeof(float));
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }

        supervisor.NextTest();

        float values_x5[] = {1};
        float values_y5[] = {2};
        TestManager::SetAccelMode(AccelMode_Lut);
        TestManager::SetLutData(values_x5, values_y5, sizeof(values_x5) / sizeof(float));
        TestManager::UpdateModesConstants();

        if (TestManager::ValidateConstants()) {
            // Should be invalid!
            fprintf(stderr, "Valid constants (should be invalid)\n");
            supervisor.result = false;
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s, in LUT mode\n", ex.what());
        return false;
    }

    return supervisor.GetResult();
}

bool Tests::TestAccelMode(AccelMode mode, float range_min, float range_max) {
    static_assert(AccelMode_Count == 10);

    // Just some random global parameters to make sure all the curves work with them (this might make debugging a hell)
    TestManager::SetSensitivity(0.75f);
    TestManager::SetOffset(2.f);
    TestManager::SetPreScale(0.9f);

    switch (mode) {
        case AccelMode_Linear:
            return TestAccelLinear(range_min, range_max);
        case AccelMode_Power:
            return TestAccelPower(range_min, range_max);
        case AccelMode_Classic:
            return TestAccelClassic(range_min, range_max);
        case AccelMode_Motivity:
            return TestAccelMotivity(range_min, range_max);
        case AccelMode_Synchronous:
            return TestAccelSynchronous(range_min, range_max);
        case AccelMode_Natural:
            return TestAccelNatural(range_min, range_max);
        case AccelMode_Jump:
            return TestAccelJump(range_min, range_max);
        case AccelMode_Lut:
            return TestAccelLUT(range_min, range_max);
        case AccelMode_CustomCurve:
            return true; // Can't really test custom curves on the driver side, as it's just a LUT
        default:
            fprintf(stderr, "Unknown mode (%i), skipping!\n", mode);
    }

    return true;
}

std::array<bool, AccelMode_Count> Tests::TestAllBasic(float range_min, float range_max) {
    std::array<bool, AccelMode_Count> results{true}; // AccelMode_Current is always true

    for (int mode = 1; mode < AccelMode_Count; mode++) {
        results[mode] = TestAccelMode(static_cast<AccelMode>(mode), range_min, range_max);
    }

    return results;
}

bool Tests::TestFixedPointArithmetic() {
    TestSupervisor supervisor{"Arithmetic Test"};

    try {
        supervisor.NextTest();
        FP_LONG parsed = 0;
        supervisor.Validate(FP64_FromString("2147483647.5", &parsed) > 0 &&
                            parsed == (2147483647ll << FP64_Shift) + (1ll << (FP64_Shift - 1)));
        supervisor.Validate(FP64_FromString("-0.25\n", &parsed) > 0 && parsed == -(1ll << (FP64_Shift - 2)));
        for (const char *text : {"2147483648", "-3000000000", "", "1e-05", "0x10", "1.5abc"})
            supervisor.Validate(FP64_FromString(text, &parsed) == 0);

        supervisor.NextTest();

        for (int i = -4000; i <= 4000; i++) {
            double x = i * 0.005;
            FP_LONG angle = FP64_FromDouble(x);
            double sine = static_cast<double>(FP64_Sin(angle)) / 4294967296.0;
            double cosine = static_cast<double>(FP64_Cos(angle)) / 4294967296.0;
            supervisor.Validate(std::fabs(sine - std::sin(x)) < 1e-7 && std::fabs(cosine - std::cos(x)) < 1e-7);
        }

        supervisor.NextTest();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float x = -30 + static_cast<float>(i) * 60 / BASIC_TEST_STEPS; // Range -10, 10
            auto val = FP64_Tanh(FP64_FromFloat(x));

            supervisor.Validate(IsCloseEnough(val, std::tanh(x), 1e-4));

            //printf("%f, %f,%f,%f\n", x, FP64_ToFloat(val), std::tanh(x), FP64_ToFloat(val) - std::tanh(x));
        }
        supervisor.Validate(FP64_Tanh(FP64_FromInt(1 << 30)) == One && FP64_Tanh(-FP64_FromInt(1 << 30)) == -One);
        supervisor.Validate(std::fabs(FP64_ToFloat(FP64_Log2(FP64_FromDouble(0.25))) + 2) < 1e-6);

        for (double v = -31.9; v < 30.9; v += 0.001237) {
            FP_LONG exponent = FP64_FromDouble(v);
            double truth = std::exp2(static_cast<double>(exponent) / 4294967296.0) * 4294967296.0;
            supervisor.Validate(std::fabs(static_cast<double>(FP64_Exp2Precise(exponent)) - truth) <= 0.5 + truth * 2e-12);
        }
        for (double v = 1e-6; v < 2e9; v *= 1.0137) {
            FP_LONG value = FP64_FromDouble(v);
            double truth = std::log2(static_cast<double>(value) / 4294967296.0);
            supervisor.Validate(std::fabs(static_cast<double>(FP64_Log2Precise(value)) / 4294967296.0 - truth) < 1.5e-9);
        }

        {
            static FP_LONG lut_x[MAX_LUT_ARRAY_SIZE], lut_y[MAX_LUT_ARRAY_SIZE];
            std::vector<double> xs, ys;
            std::mt19937 text_rng(20261008);
            double x = 0.5;
            for (int i = 0; i < MAX_LUT_ARRAY_SIZE; i++) {
                xs.push_back(static_cast<float>(x));
                ys.push_back(static_cast<float>(0.25 + static_cast<double>(text_rng() % 100000) / 9973));
                x += 0.1 + static_cast<double>(text_rng() % 10000) / 997;
            }
            std::string text = DriverHelper::EncodeLutData(xs.data(), ys.data(), xs.size()), first, second;
            supervisor.Validate(text.size() >= MAX_LUT_BUF_LEN);
            supervisor.Validate(DriverHelper::SplitLutText(text, first, second));
            supervisor.Validate(first.size() < MAX_LUT_BUF_LEN && second.size() < MAX_LUT_BUF_LEN && first + second == text);
            supervisor.Validate(accel_lut_parse(first.c_str(), second.c_str(), MAX_LUT_ARRAY_SIZE, lut_x, lut_y) == MAX_LUT_ARRAY_SIZE);
            bool exact = true;
            for (int i = 0; i < MAX_LUT_ARRAY_SIZE; i++)
                exact &= std::llabs(lut_x[i] - FP64_FromDouble(xs[i])) <= 1 && std::llabs(lut_y[i] - FP64_FromDouble(ys[i])) <= 1;
            supervisor.Validate(exact);
            supervisor.Validate(accel_lut_parse("1,2;3,4", "5,6;", 3, lut_x, lut_y) == 3 && lut_x[2] == FP64_FromInt(5) && lut_y[2] == FP64_FromInt(6));
            supervisor.Validate(accel_lut_parse("1,2;3,4;", ";", 3, lut_x, lut_y) == 0);
            supervisor.Validate(accel_lut_parse("1,2;x,4;", "", 2, lut_x, lut_y) == 0);

            static double user_x[MAX_LUT_ARRAY_SIZE], user_y[MAX_LUT_ARRAY_SIZE];
            char duplicated[] = "3,1;1,2;3,1;2,5";
            supervisor.Validate(DriverHelper::ParseUserLutData(duplicated, user_x, user_y, MAX_LUT_ARRAY_SIZE) == 3 &&
                                user_x[0] == 1 && user_y[0] == 2 && user_x[1] == 2 && user_y[1] == 5 &&
                                user_x[2] == 3 && user_y[2] == 1);
            std::string tied;
            for (int i = 0; i < 40; i++)
                tied += std::to_string(20 - i % 20) + "," + std::to_string(i) + ";";
            std::vector<char> tied_text(tied.begin(), tied.end());
            tied_text.push_back('\0');
            bool kept_order = DriverHelper::ParseUserLutData(tied_text.data(), user_x, user_y, MAX_LUT_ARRAY_SIZE) == 40;
            for (int i = 0; kept_order && i < 40; i++)
                kept_order = user_x[i] == 1 + i / 2 && user_y[i] == 19 - i / 2 + (i % 2) * 20;
            supervisor.Validate(kept_order);
            supervisor.Validate(accel_lut_parse("1,2;3,4;", "", MAX_LUT_ARRAY_SIZE + 1, lut_x, lut_y) == 0);
            supervisor.Validate(accel_lut_parse("1,2;3,4;5,6;", ";", 2, lut_x, lut_y) == 2 && lut_y[1] == FP64_FromInt(4));
        }

        for (double v = 0.01; v < 2e9; v *= 1.0137) {
            FP_LONG square = FP64_FromDouble(v);
            double truth = std::sqrt(static_cast<double>(square) / 4294967296.0);
            double root = static_cast<double>(FP64_SqrtPrecise(square)) / 4294967296.0;
            supervisor.Validate(std::fabs(root - truth) / truth < 1e-8);
        }

        for (FP_LONG (*atan2)(FP_LONG, FP_LONG) : {FP64_Atan2, FP64_Atan2Fast, FP64_Atan2Fastest}) {
            for (float y = -3; y <= 3; y += 0.25f) {
                for (float x = -3; x <= 3; x += 0.25f) {
                    if (x != 0 || y != 0)
                        supervisor.Validate(IsCloseEnough(atan2(FP64_FromFloat(y), FP64_FromFloat(x)), std::atan2(y, x), 1e-3f));
                }
            }
            supervisor.Validate(IsCloseEnough(atan2(0, -1), std::atan2(0.f, -1.f), 1e-6f));
            supervisor.Validate(IsCloseEnough(atan2(-1, -1), std::atan2(-1.f, -1.f), 1e-6f));
        }
        supervisor.Validate(FP64_Tanh(FP64_FromDouble(10.8)) == One && FP64_Tanh(FP64_FromDouble(10.5)) < One &&
                            FP64_Tanh(FP64_FromDouble(-10.8)) > -One && FP64_Tanh(FP64_FromInt(-12)) == -One);
        supervisor.Validate(FP64_Exp2(FP64_FromDouble(31.5)) == MaxValue && FP64_Exp2Fast(FP64_FromDouble(31.5)) == MaxValue &&
                            Exp2Fastest(FP64_FromDouble(31.5)) == MaxValue);
        supervisor.Validate(IsCloseEnoughRelative(FP64_Exp2(FP64_FromDouble(30.5)), std::exp2(30.5f), 1e-4f));
        for (FP_LONG (*exp)(FP_LONG) : {FP64_Exp, FP64_ExpFast, FP64_ExpFastest}) {
            supervisor.Validate(exp(FP64_FromDouble(21.6)) == MaxValue && exp(FP64_FromInt(2000000000)) == MaxValue);
            supervisor.Validate(exp(FP64_FromInt(-2000000000)) == 0 && exp(FP64_FromDouble(-30)) == 0);
            supervisor.Validate(IsCloseEnoughRelative(exp(FP64_FromDouble(21.4)), std::exp(21.4f), 1e-3f));
        }

        supervisor.NextTest();

        for (int i = 0; i < BASIC_TEST_STEPS; i++) {
            float x = -375 + static_cast<float>(i) * 750 / BASIC_TEST_STEPS;

            auto val = FP64_Ilogb(FP64_FromFloat(x));

            supervisor.Validate(IsCloseEnough(FP64_FromInt(val), std::ilogb(x), 1e-1));

            //printf("%f, %i,%i,%i\n", x, val, std::ilogb(x), val - std::ilogb(x));
        }

        supervisor.NextTest();

        for (int i = 0; i < BASIC_TEST_STEPS_REDUCED; i++) {
            float x1 = -1000 + static_cast<float>(i) * 2000 / BASIC_TEST_STEPS_REDUCED;
            for (int j = 0; j < 20; j++) {
                int x2 = -10 + j * 20 / 20;
                auto val = FP64_Scalbn(FP64_FromFloat(x1), x2);

                //supervisor.Validate(IsAccelValueGood(val));
                supervisor.Validate(IsCloseEnough(val, std::scalbln(x1, x2), 1e-4));

                //printf("(%f, %i), %f,%f,%f\n", x1, x2, FP64_ToFloat(val), std::scalbln(x1, x2), FP64_ToFloat(val) - std::scalbln(x1, x2));
            }
        }

        supervisor.NextTest();

        const char *stress = std::getenv("YEETMOUSE_STRESS");
        const long scale = (stress != nullptr && stress[0] == '1') ? 10000 : 1;

        auto expected_division = [](FP_LONG a, FP_LONG b) -> FP_LONG {
            bool negative = (a ^ b) < 0;
            if (b == 0)
                return negative ? INT64_MIN : INT64_MAX;
            __int128 exact = (static_cast<__int128>(a) * 4294967296) / b;
            if (exact > INT64_MAX)
                return INT64_MAX;
            if (exact < INT64_MIN)
                return INT64_MIN;
            return static_cast<FP_LONG>(exact);
        };

        auto check_division = [&](FP_LONG a, FP_LONG b) {
            FP_LONG expected = expected_division(a, b);
            supervisor.Validate(FP64_DivPrecise(a, b) == expected);
            supervisor.Validate(FP64_DivPreciseSoft(a, b) == expected);
        };

        std::mt19937_64 rng(20261007);
        for (long i = 0; i < 200000 * scale; i++)
            check_division(static_cast<FP_LONG>(rng()) >> (rng() % 63), static_cast<FP_LONG>(rng()) >> (rng() % 63));

        for (long i = 0; i < 20000 * scale; i++) {
            FP_LONG b = static_cast<FP_LONG>(rng()) >> (32 + rng() % 31);
            if (b == 0)
                continue;
            __int128 edge = static_cast<__int128>(b) * 2147483648;
            for (int sign : {1, -1})
                for (int step = -2; step <= 2; step++) {
                    __int128 a = sign * edge + step;
                    if (a >= INT64_MIN && a <= INT64_MAX)
                        check_division(static_cast<FP_LONG>(a), b);
                }
        }

        for (long i = 0; i < 2000 * scale; i++) {
            for (int zeros = 0; zeros < 64; zeros++) {
                FP_ULONG magnitude = (zeros == 0) ? (FP_ULONG) 1 << 63 : (rng() >> zeros) | ((FP_ULONG) 1 << (63 - zeros));
                FP_LONG b = (zeros == 0) ? INT64_MIN : static_cast<FP_LONG>(magnitude) * ((rng() & 1) ? 1 : -1);
                FP_LONG a = static_cast<FP_LONG>(rng()) >> (rng() % 63);
                check_division(a, b);

                __int128 boundary = (static_cast<__int128>(INT64_MAX) * (b < 0 ? -static_cast<__int128>(b) : b)) >> 32;
                for (int delta = -2; delta <= 2; delta++) {
                    __int128 near = boundary + delta;
                    if (near <= INT64_MAX && near >= INT64_MIN) {
                        check_division(static_cast<FP_LONG>(near), b);
                        check_division(static_cast<FP_LONG>(-near), b);
                    }
                }
            }
        }

        const FP_LONG edges[] = {0, 1, -1, 2, -2, INT64_MAX, INT64_MIN, INT64_MAX - 1, INT64_MIN + 1,
                                 (FP_LONG) 1 << 32, -((FP_LONG) 1 << 32), (FP_LONG) 1 << 31, ((FP_LONG) 1 << 62) + 1};
        for (FP_LONG a : edges)
            for (FP_LONG b : edges)
                check_division(a, b);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during arithmetic\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestTimingAndRounding() {
    TestSupervisor supervisor{"Timing and Rounding"};

    try {
        supervisor.NextTest();

        accel_device device{};
        device.min_time = FP64_1;
        device.max_time = FP64_100;
        supervisor.Validate(accel_time(&device, FP64_FromDouble(0.25)) == FP64_1);
        supervisor.Validate(accel_time(&device, FP64_FromDouble(2.5)) == FP64_FromDouble(2.5));
        supervisor.Validate(accel_time(&device, FP64_FromInt(150)) == FP64_100);
        device.fixed_time = 1;
        supervisor.Validate(accel_time(&device, FP64_FromInt(7)) == FP64_1);
        device.fixed_time = 0;
        device.min_time = FP64_FromInt(5);
        device.max_time = FP64_FromInt(3);
        supervisor.Validate(accel_time(&device, FP64_FromInt(4)) == FP64_FromInt(3));
        accel_profile profile{};

        supervisor.NextTest();

        accel_state state{};
        int x = 0, y = 0;
        profile.truncate_carry = 1;
        accel_round(&profile, &state, FP64_FromDouble(2.75), FP64_FromDouble(-2.75), &x, &y);
        supervisor.Validate(x == 2 && y == -2);
        accel_round(&profile, &state, FP64_FromDouble(0.25), FP64_FromDouble(-0.25), &x, &y);
        supervisor.Validate(x == 1 && y == -1);

        state = {};
        profile.truncate_carry = 0;
        accel_round(&profile, &state, FP64_FromDouble(2.75), FP64_FromDouble(-2.75), &x, &y);
        supervisor.Validate(x == 3 && y == -3);
        accel_round(&profile, &state, FP64_FromDouble(0.25), FP64_FromDouble(0.25), &x, &y);
        supervisor.Validate(x == 0 && y == 1);

        supervisor.NextTest();

        accel_profile linear{};
        linear.x.mode = AccelMode_Linear;
        linear.x.acceleration = FP64_FromInt(1000);
        linear.sensitivity = FP64_1;
        linear.ratio_yx = FP64_1;
        linear.lp_norm = FP64_FromInt(2);
        linear.domain_x = FP64_1;
        linear.domain_y = FP64_1;
        linear.range_x = FP64_1;
        linear.range_y = FP64_1;
        linear.ratio_lr = FP64_1;
        linear.ratio_ud = FP64_1;
        linear.exact_math = 1;
        update_profile_constants(&linear);
        accel_device unscaled{FP64_1, 0, 0, 0};
        for (int dx = -300; dx <= 300; dx += 7) {
            for (int dy = -300; dy <= 300; dy += 11) {
                if (dx == 0 && dy == 0)
                    continue;
                FP_LONG out_x = FP64_FromInt(dx), out_y = FP64_FromInt(dy);
                accel_state linear_state{};
                accel_packet(&linear, &unscaled, &linear_state, &out_x, &out_y, FP64_1);
                double factor = 1 + 1000 * std::hypot(dx, dy);
                supervisor.Validate(std::fabs(static_cast<double>(out_x) / 4294967296.0 - dx * factor) <= 1e-8 * std::fabs(dx * factor) + 1e-6);
            }
        }

        supervisor.NextTest();

        state = {};
        accel_elapsed(&state, 5000000);
        supervisor.Validate(accel_elapsed(&state, 6000000) == FP64_1);
        supervisor.Validate(accel_elapsed(&state, 3006000000ll) == FP64_FromInt(3000));
        supervisor.Validate(accel_elapsed(&state, 3005750000ll) == 0);
        supervisor.Validate(accel_elapsed(&state, 3005750000ll + 1000000000000000ll) == FP64_FromInt(1000000000));
        state = {};
        accel_elapsed(&state, 1000000);
        accel_report(&state, 7000000);
        supervisor.Validate(accel_elapsed(&state, 7250000) == FP64_FromDouble(0.25));
        static accel_profile clock_profile;
        static profile_table clock_table;
        static accel_mouse clock_mouse;
        clock_profile = {};
        clock_table = {};
        clock_table.default_profile = &clock_profile;
        clock_table.generation = 1;
        auto idle = [&]() {
            clock_mouse = {};
            accel_elapsed(&clock_mouse.state, 1000000);
            if (accel_mouse_idle_clock(&clock_mouse, &clock_table))
                accel_report(&clock_mouse.state, 7000000);
            return accel_elapsed(&clock_mouse.state, 7250000);
        };
        supervisor.Validate(idle() == FP64_FromDouble(6.25));
        clock_profile.clock_on_any_report = 1;
        supervisor.Validate(idle() == FP64_FromDouble(0.25));
        state = {};
        supervisor.Validate(accel_elapsed(&state, LLONG_MAX) == FP64_FromInt(INT_MAX));

        std::mt19937_64 rng(20261008);
        std::uniform_int_distribution<long long> below_int(0, INT_MAX);
        std::array<long long, 6> edges{0, 1, 999999, 1000000, 1000001, INT_MAX};
        for (int i = 0; i < 1000000; i++) {
            long long elapsed = i < (int) edges.size() ? edges[i] : below_int(rng);
            state = {};
            supervisor.Validate(accel_elapsed(&state, elapsed) ==
                                FP64_DivPrecise(FP64_FromInt((FP_INT) elapsed), FP64_FromInt(1000000)));
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during timing and rounding\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestRawAccelSettings() {
    TestSupervisor supervisor{"Raw Accel Settings"};

    auto refused = [](const std::string &text) {
        std::istringstream stream(text);
        try {
            RawAccel::Read(stream);
        } catch (const RawAccel::Refused &) {
            return true;
        }
        return false;
    };

    try {
        supervisor.NextTest();

        std::ifstream file(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        RawAccel::Settings settings = RawAccel::Read(file);
        supervisor.Validate(settings.version == "1.7.0");
        supervisor.Validate(settings.profiles.size() == 1 && settings.devices.size() == 1);
        const RawAccel::Profile &profile = settings.profiles.at(0);
        supervisor.Validate(profile.name == "default");
        supervisor.Validate(profile.x.mode == RawAccel::Mode::Power && !profile.x.gain);
        supervisor.Validate(profile.x.exponentPower == 0.15 && profile.x.scale == 1.0);
        supervisor.Validate(profile.x.cap.x == 15.0 && profile.x.cap.y == 1.5);
        supervisor.Validate(profile.x.capMode == RawAccel::CapMode::Output);
        supervisor.Validate(profile.y.mode == RawAccel::Mode::NoAccel && profile.y.gain);
        supervisor.Validate(profile.speed.whole && profile.speed.lpNorm == 2.0);
        supervisor.Validate(profile.outputDpi == 500.0 && profile.ratioYX == 1.0);
        const RawAccel::Device &device = settings.devices.at(0);
        supervisor.Validate(device.profile == "default" && device.id == "HID\\VID_046D&PID_C539&MI_01&Col01");
        supervisor.Validate(device.config.dpi == 800 && device.config.pollingRate == 1000);
        supervisor.Validate(!device.config.pollTimeLock && !device.config.disable);
        supervisor.Validate(device.config.minimumTime == RawAccel::DefaultMinimumTime);
        supervisor.Validate(device.config.maximumTime == RawAccel::DefaultMaximumTime);

        supervisor.NextTest();

        std::istringstream written(RawAccel::Write(settings));
        RawAccel::Settings again = RawAccel::Read(written);
        supervisor.Validate(RawAccel::Write(again) == RawAccel::Write(settings));

        supervisor.NextTest();

        std::ifstream source(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        std::string original((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());
        auto replaced = [&](const std::string &from, const std::string &to) {
            std::string text = original;
            text.replace(text.find(from), from.size(), to);
            return text;
        };

        supervisor.Validate(!refused(original));
        supervisor.Validate(refused("{ not json"));
        supervisor.Validate(refused("[]"));
        supervisor.Validate(refused(replaced("\"version\": \"1.7.0\",", "")));
        supervisor.Validate(refused(replaced("\"version\": \"1.7.0\"", "\"version\": \"1.6.1\"")));
        supervisor.Validate(refused(replaced("\"exponentPower\": 0.15,", "")));
        supervisor.Validate(refused(replaced("\"Output DPI\": 500.0", "\"Output DPI\": \"500\"")));
        supervisor.Validate(refused(replaced("\"mode\": \"power\"", "\"mode\": \"motivity\"")));
        supervisor.Validate(refused(replaced("\"data\": []", "\"data\": [1.0, 2.0, 3.0]")));
        supervisor.Validate(refused(replaced("\"Polling rate Hz (keep at 0 for automatic adjustment)\": 1000",
                                             "\"Polling rate Hz (keep at 0 for automatic adjustment)\": 1000.5")));

        supervisor.NextTest();

        RawAccel::Settings mapped = settings;
        RawAccel::Profile second = settings.profiles.at(0);
        second.name = "second";
        second.outputDpi = 2000;
        mapped.profiles.push_back(second);
        mapped.defaultDeviceConfig.dpi = 500;
        RawAccel::Device named = settings.devices.at(0);
        named.id = "named";
        named.profile = "second";
        named.config.dpi = 1600;
        RawAccel::Device unnamed = named;
        unnamed.id = "unnamed";
        unnamed.profile = "";
        unnamed.config.dpi = 400;
        RawAccel::Device dangling = named;
        dangling.id = "dangling";
        dangling.profile = "missing";
        mapped.devices = {named, unnamed, dangling};
        auto selection_refused = [&](const std::string &id) {
            try {
                RawAccel::ToParameters(mapped, id);
            } catch (const RawAccel::Refused &) {
                return true;
            }
            return false;
        };
        Parameters unlisted = RawAccel::ToParameters(mapped, "");
        supervisor.Validate(unlisted.sens == 0.5f && unlisted.preScale == 2.0f);
        Parameters chosen = RawAccel::ToParameters(mapped, "named");
        supervisor.Validate(chosen.sens == 2.0f && chosen.preScale == 0.625f);
        Parameters first = RawAccel::ToParameters(mapped, "unnamed");
        supervisor.Validate(first.sens == 0.5f && first.preScale == 2.5f);
        supervisor.Validate(selection_refused("dangling") && selection_refused("absent"));
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during Raw Accel settings\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

static bool Close(FP_LONG actual, double expected, double tolerance) {
    double value = FP64_ToFloat(actual);
    double scale = std::max(std::fabs(expected), 1.0);
    return std::fabs(value - expected) / scale < tolerance;
}

static bool VectorsMatch(const Parameters &params, const RawAccel::Profile &profile, const RawAccel::DeviceConfig &device,
                         double tolerance) {
    TestManager::ApplyParameters(params);
    RawAccelOracle oracle(profile, device);
    accel_state smoothing_state{};
    bool good = true;
    for (int dx = -300; dx <= 300; dx += 7) {
        for (int dy = -300; dy <= 300; dy += 11) {
            if (dx == 0 && dy == 0)
                continue;
            RawAccelOracle::Output expected = oracle.Packet(dx, dy, 1.0);
            FP_LONG x = FP64_FromInt(dx);
            FP_LONG y = FP64_FromInt(dy);
            accel_packet(&TestManager::GetProfile(), &TestManager::GetDevice(), &smoothing_state, &x, &y, FP64_1);
            good &= Close(x, expected.x, tolerance) && Close(y, expected.y, tolerance);
        }
    }
    return good;
}

static bool CountsMatch(const Parameters &params, const RawAccel::Profile &profile, const RawAccel::DeviceConfig &device,
                        unsigned seed) {
    const double intervals[] = {0.05, 0.3, 0.9, 1.0, 1.4, 2.0, 8.0, 30.0, 150.0};
    bool good = true;

    for (bool synchronised : {false, true}) {
        TestManager::ApplyParameters(params);
        RawAccelOracle oracle(profile, device);
        std::mt19937 rng(seed);
        long sum_x = 0, sum_y = 0, raw_x = 0, raw_y = 0;
        for (int i = 0; i < 20000; i++) {
            int dx = static_cast<int>(rng() % 161) - 80;
            int dy = static_cast<int>(rng() % 161) - 80;
            if (dx == 0 && dy == 0)
                continue;
            double ms = intervals[rng() % (sizeof(intervals) / sizeof(intervals[0]))];
            double carry_x = 0, carry_y = 0;
            oracle.Carry(carry_x, carry_y);
            if (synchronised)
                TestManager::SetCarry(carry_x, carry_y);
            RawAccelOracle::Output expected = oracle.Packet(dx, dy, ms);
            int out_x = 0, out_y = 0;
            TestManager::Step(dx, dy, ms, out_x, out_y);
            if (synchronised) {
                auto near_integer = [](double value) { return std::fabs(value - std::round(value)) < 1e-6 * std::max(std::fabs(value), 1.0); };
                good &= out_x == expected.countsX || near_integer(expected.x + carry_x);
                good &= out_y == expected.countsY || near_integer(expected.y + carry_y);
            } else {
                sum_x += out_x;
                sum_y += out_y;
                raw_x += expected.countsX;
                raw_y += expected.countsY;
                good &= std::labs(sum_x - raw_x) <= 1 && std::labs(sum_y - raw_y) <= 1;
            }
        }
    }
    return good;
}

bool Tests::TestRawAccelParity() {
    TestSupervisor supervisor{"Raw Accel Parity"};

    auto vectors_match = [](const RawAccel::Profile &profile, const RawAccel::DeviceConfig &device,
                            double tolerance = 1e-6) {
        return VectorsMatch(RawAccel::ToParameters(profile, device), profile, device, tolerance);
    };

    auto counts_match = [](const RawAccel::Profile &profile, const RawAccel::DeviceConfig &device, unsigned seed) {
        return CountsMatch(RawAccel::ToParameters(profile, device), profile, device, seed);
    };

    auto refused = [](const RawAccel::Profile &profile, const RawAccel::DeviceConfig &device) {
        try {
            RawAccel::ToParameters(profile, device);
        } catch (const RawAccel::Refused &) {
            return true;
        }
        return false;
    };

    try {
        std::ifstream file(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        RawAccel::Settings settings = RawAccel::Read(file);
        const RawAccel::Profile owner = settings.profiles.at(0);
        const RawAccel::DeviceConfig device = settings.devices.at(0).config;

        supervisor.NextTest();
        supervisor.Validate(vectors_match(owner, device));
        supervisor.Validate(RawAccel::ToParameters(owner, device).clockOnAnyReport);

        supervisor.NextTest();
        RawAccel::DeviceConfig locked = device;
        locked.pollTimeLock = true;
        RawAccel::DeviceConfig automatic = device;
        automatic.pollingRate = 0;
        RawAccel::DeviceConfig short_max = device;
        short_max.maximumTime = 30;
        supervisor.Validate(counts_match(owner, device, 1));
        supervisor.Validate(counts_match(owner, locked, 2));
        supervisor.Validate(counts_match(owner, automatic, 3));
        supervisor.Validate(counts_match(owner, short_max, 4));

        supervisor.NextTest();
        int converted = 0;
        for (bool gain : {false, true}) {
            for (RawAccel::CapMode cap_mode : {RawAccel::CapMode::Output, RawAccel::CapMode::Input, RawAccel::CapMode::InOut}) {
                for (double offset : {0.0, 0.5}) {
                    for (double exponent : {0.05, 0.15, 0.4}) {
                        for (double scale : {0.5, 1.0, 2.0}) {
                            RawAccel::Profile profile = owner;
                            profile.x.gain = gain;
                            profile.x.capMode = cap_mode;
                            profile.x.outputOffset = offset;
                            profile.x.exponentPower = exponent;
                            profile.x.scale = scale;
                            profile.x.cap = {10, 2};
                            bool refused_here = refused(profile, device);
                            if (!refused_here) {
                                converted++;
                                supervisor.Validate(vectors_match(profile, device));
                            }
                        }
                    }
                }
            }
        }
        supervisor.Validate(converted > 60);

        supervisor.NextTest();
        RawAccel::Profile lookup = owner;
        lookup.x.mode = RawAccel::Mode::Lut;
        lookup.x.gain = true;
        lookup.x.data = {0, 1, 10, 2};
        supervisor.Validate(refused(lookup, device));
        RawAccel::Profile stretched = owner;
        stretched.domain = {1, 2};
        supervisor.Validate(!refused(stretched, device) && vectors_match(stretched, device));
        stretched.speed.lpNorm = 0.5;
        supervisor.Validate(refused(stretched, device));
        RawAccel::Profile anisotropic = owner;
        anisotropic.ratioYX = 2;
        supervisor.Validate(!refused(anisotropic, device) && vectors_match(anisotropic, device));
        RawAccel::DeviceConfig disabled = device;
        disabled.disable = true;
        supervisor.Validate(refused(owner, disabled));
        supervisor.Validate(!refused(owner, device));
        RawAccel::DeviceConfig inverted_times = device;
        inverted_times.maximumTime = inverted_times.minimumTime / 2;
        supervisor.Validate(refused(owner, inverted_times));
        RawAccel::Profile invalid_y = owner;
        invalid_y.y.cap = {-1, 0};
        supervisor.Validate(!refused(invalid_y, device));
        invalid_y.speed.whole = false;
        supervisor.Validate(refused(invalid_y, device));
        RawAccel::Profile cap_below_offset = owner;
        cap_below_offset.x.outputOffset = 2;
        cap_below_offset.x.cap = {0, 1.5};
        supervisor.Validate(refused(cap_below_offset, device));
        RawAccel::Profile zero_ratio = owner;
        zero_ratio.ratioYX = 0;
        supervisor.Validate(refused(zero_ratio, device));

        supervisor.NextTest();
        RawAccel::Profile large_offset = owner;
        large_offset.x.gain = true;
        large_offset.x.cap = {0, 0};
        large_offset.x.exponentPower = 0.15;
        large_offset.x.scale = 1;
        large_offset.x.outputOffset = 20;
        supervisor.Validate(!refused(large_offset, device) && vectors_match(large_offset, device));
        RawAccel::Profile overflowing_offset = large_offset;
        overflowing_offset.x.exponentPower = 0.05;
        overflowing_offset.x.outputOffset = 4;
        supervisor.Validate(refused(overflowing_offset, device));

        supervisor.NextTest();
        int classic_converted = 0;
        for (bool gain : {false, true}) {
            for (RawAccel::CapMode cap_mode : {RawAccel::CapMode::Output, RawAccel::CapMode::Input, RawAccel::CapMode::InOut}) {
                for (double offset : {0.0, 3.0}) {
                    for (double exponent : {1.5, 2.0, 3.0}) {
                        for (RawAccel::Vec2 cap : {RawAccel::Vec2{0, 0}, RawAccel::Vec2{20, 1.8}, RawAccel::Vec2{25, 0.6}}) {
                            RawAccel::Profile profile = owner;
                            profile.x.mode = RawAccel::Mode::Classic;
                            profile.x.gain = gain;
                            profile.x.capMode = cap_mode;
                            profile.x.inputOffset = offset;
                            profile.x.exponentClassic = exponent;
                            profile.x.acceleration = 0.01;
                            profile.x.cap = cap;
                            if (refused(profile, device))
                                continue;
                            classic_converted++;
                            supervisor.Validate(vectors_match(profile, device));
                        }
                    }
                }
            }
        }
        supervisor.Validate(classic_converted > 80);
        RawAccel::Profile classic_owner = owner;
        classic_owner.x.mode = RawAccel::Mode::Classic;
        classic_owner.x.gain = false;
        classic_owner.x.inputOffset = 2;
        classic_owner.x.exponentClassic = 2;
        classic_owner.x.acceleration = 0.02;
        classic_owner.x.cap = {0, 0.7};
        supervisor.Validate(!refused(classic_owner, device) && counts_match(classic_owner, device, 5));

        supervisor.NextTest();
        for (bool gain : {false, true}) {
            for (double offset : {0.0, 4.0}) {
                for (double limit : {0.5, 1.5, 3.0}) {
                    for (double decay : {0.05, 0.3}) {
                        RawAccel::Profile profile = owner;
                        profile.x.mode = RawAccel::Mode::Natural;
                        profile.x.gain = gain;
                        profile.x.inputOffset = offset;
                        profile.x.limit = limit;
                        profile.x.decayRate = decay;
                        supervisor.Validate(!refused(profile, device));
                        supervisor.Validate(vectors_match(profile, device));
                    }
                }
            }
        }
        RawAccel::Profile flat_natural = owner;
        flat_natural.x.mode = RawAccel::Mode::Natural;
        flat_natural.x.limit = 1;
        supervisor.Validate(!refused(flat_natural, device) && vectors_match(flat_natural, device));
        flat_natural.x.decayRate = 0;
        supervisor.Validate(refused(flat_natural, device));
        RawAccel::Profile natural_owner = owner;
        natural_owner.x.mode = RawAccel::Mode::Natural;
        natural_owner.x.gain = true;
        natural_owner.x.inputOffset = 3;
        natural_owner.x.limit = 2;
        natural_owner.x.decayRate = 0.1;
        supervisor.Validate(counts_match(natural_owner, device, 6));

        supervisor.NextTest();
        int jump_converted = 0, jump_refused = 0;
        for (bool gain : {false, true}) {
            for (double smooth : {0.0, 0.3, 0.5, 1.0}) {
                for (double step_x : {4.0, 20.0, 60.0}) {
                    for (double step_y : {0.5, 1.5, 3.0}) {
                        RawAccel::Profile profile = owner;
                        profile.x.mode = RawAccel::Mode::Jump;
                        profile.x.gain = gain;
                        profile.x.smooth = smooth;
                        profile.x.cap = {step_x, step_y};
                        if (refused(profile, device)) {
                            jump_refused++;
                            continue;
                        }
                        jump_converted++;
                        supervisor.Validate(vectors_match(profile, device));
                    }
                }
            }
        }
        supervisor.Validate(jump_converted == 72 && jump_refused == 0);
        RawAccel::Profile jump_boundary = owner;
        jump_boundary.x.mode = RawAccel::Mode::Jump;
        jump_boundary.x.smooth = 0.5;
        jump_boundary.x.cap = {2, 1.5};
        supervisor.Validate(!refused(jump_boundary, device) && vectors_match(jump_boundary, device));
        jump_boundary.x.smooth = 0.3;
        jump_boundary.x.cap = {1 / 0.3, 1.5};
        supervisor.Validate(refused(jump_boundary, device));
        RawAccel::Profile jump_owner = owner;
        jump_owner.x.mode = RawAccel::Mode::Jump;
        jump_owner.x.gain = true;
        jump_owner.x.smooth = 0.5;
        jump_owner.x.cap = {12, 2};
        supervisor.Validate(counts_match(jump_owner, device, 7));

        supervisor.NextTest();
        for (bool gain : {false, true}) {
            for (double smooth : {0.0, 0.25, 0.5, 1.0}) {
                for (double sync : {2.0, 5.0, 30.0}) {
                    for (double gamma : {0.5, 1.0, 3.0}) {
                        RawAccel::Profile profile = owner;
                        profile.x.mode = RawAccel::Mode::Synchronous;
                        profile.x.gain = gain;
                        profile.x.smooth = smooth;
                        profile.x.syncSpeed = sync;
                        profile.x.gamma = gamma;
                        profile.x.motivity = 1.5;
                        supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
                    }
                }
            }
        }
        RawAccel::Profile synchronous_owner = owner;
        synchronous_owner.x.mode = RawAccel::Mode::Synchronous;
        synchronous_owner.x.gain = false;
        synchronous_owner.x.smooth = 0.5;
        synchronous_owner.x.syncSpeed = 8;
        synchronous_owner.x.gamma = 1;
        synchronous_owner.x.motivity = 2;
        supervisor.Validate(counts_match(synchronous_owner, device, 8));
        synchronous_owner.x.gain = true;
        supervisor.Validate(counts_match(synchronous_owner, device, 10));

        supervisor.NextTest();
        for (RawAccel::Vec2 domain : {RawAccel::Vec2{1, 1}, RawAccel::Vec2{1, 2}, RawAccel::Vec2{0.5, 1.5}}) {
            for (RawAccel::Vec2 range : {RawAccel::Vec2{1, 1}, RawAccel::Vec2{1, 0.5}, RawAccel::Vec2{0.3, 2}, RawAccel::Vec2{0, 1}}) {
                for (double norm : {2.0, 1.0, 1.5, 3.0, 16.0, 64.0}) {
                    RawAccel::Profile profile = owner;
                    profile.domain = domain;
                    profile.range = range;
                    profile.speed.lpNorm = norm;
                    profile.rotation = norm == 3.0 ? 12 : 0;
                    supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
                }
            }
        }
        RawAccel::Profile weighted_owner = owner;
        weighted_owner.domain = {1, 1.5};
        weighted_owner.range = {1, 0.6};
        weighted_owner.speed.lpNorm = 3;
        supervisor.Validate(counts_match(weighted_owner, device, 12));

        supervisor.NextTest();
        RawAccel::AccelArgs classic_y = owner.x;
        classic_y.mode = RawAccel::Mode::Classic;
        classic_y.gain = true;
        classic_y.acceleration = 0.02;
        classic_y.exponentClassic = 2.5;
        classic_y.capMode = RawAccel::CapMode::Output;
        classic_y.cap = {0, 3};
        RawAccel::AccelArgs jump_y = owner.x;
        jump_y.mode = RawAccel::Mode::Jump;
        jump_y.gain = false;
        jump_y.smooth = 0.5;
        jump_y.cap = {10, 2};
        RawAccel::AccelArgs flat_y = owner.x;
        flat_y.mode = RawAccel::Mode::NoAccel;
        for (const RawAccel::AccelArgs &vertical : {classic_y, jump_y, flat_y, owner.x}) {
            for (RawAccel::Vec2 domain : {RawAccel::Vec2{1, 1}, RawAccel::Vec2{0.5, 1.5}}) {
                for (RawAccel::Vec2 range : {RawAccel::Vec2{1, 1}, RawAccel::Vec2{0.4, 1.8}}) {
                    RawAccel::Profile profile = owner;
                    profile.speed.whole = false;
                    profile.y = vertical;
                    profile.domain = domain;
                    profile.range = range;
                    supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
                }
            }
        }
        RawAccel::Profile component_owner = owner;
        component_owner.speed.whole = false;
        component_owner.y = classic_y;
        component_owner.range = {1, 0.7};
        supervisor.Validate(counts_match(component_owner, device, 13));

        supervisor.NextTest();
        for (bool whole : {true, false}) {
            for (std::array<double, 3> half_lives : {std::array<double, 3>{2, 0, 0}, std::array<double, 3>{0, 3, 0},
                                                      std::array<double, 3>{0, 0, 1.5}, std::array<double, 3>{0.5, 4, 2},
                                                      std::array<double, 3>{0.01, 0, 0}}) {
                RawAccel::Profile profile = owner;
                profile.speed.whole = whole;
                profile.y = classic_y;
                profile.speed.inputHalfLife = half_lives[0];
                profile.speed.scaleHalfLife = half_lives[1];
                profile.speed.outputHalfLife = half_lives[2];
                supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
                supervisor.Validate(counts_match(profile, device, 14));
            }
        }
        RawAccel::AccelArgs natural_y = owner.x;
        natural_y.mode = RawAccel::Mode::Natural;
        natural_y.gain = false;
        natural_y.limit = 2;
        natural_y.decayRate = 0.2;
        RawAccel::AccelArgs synchronous_y = owner.x;
        synchronous_y.mode = RawAccel::Mode::Synchronous;
        synchronous_y.gain = false;
        synchronous_y.syncSpeed = 6;
        synchronous_y.motivity = 1.8;
        synchronous_y.smooth = 0.5;
        RawAccel::AccelArgs synchronous_gain_y = synchronous_y;
        synchronous_gain_y.gain = true;
        RawAccel::AccelArgs table_y = owner.x;
        table_y.mode = RawAccel::Mode::Lut;
        table_y.gain = false;
        table_y.data = {2, 1, 10, 1.4f, 30, 2.2f, 80, 2.6f};
        for (const RawAccel::AccelArgs &vertical : {jump_y, natural_y, synchronous_y, synchronous_gain_y, table_y}) {
            RawAccel::Profile profile = owner;
            profile.speed.whole = false;
            profile.y = vertical;
            profile.speed.inputHalfLife = 0.5;
            profile.speed.scaleHalfLife = 3;
            supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
            supervisor.Validate(counts_match(profile, device, 15));
        }

        supervisor.NextTest();
        for (bool whole : {true, false}) {
            for (double snap : {0.0, 10.0, 30.0, 45.0}) {
                for (double cap : {0.0, 40.0}) {
                    for (RawAccel::Vec2 ratios : {RawAccel::Vec2{1, 1}, RawAccel::Vec2{0.5, 1.5}}) {
                        RawAccel::Profile profile = owner;
                        profile.speed.whole = whole;
                        profile.y = classic_y;
                        profile.snap = snap;
                        profile.speedMax = cap;
                        profile.ratioLR = ratios.x;
                        profile.ratioUD = ratios.y;
                        profile.rotation = snap == 30.0 ? 8 : 0;
                        supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
                    }
                }
            }
        }
        RawAccel::Profile clamped_rising = owner;
        clamped_rising.x.mode = RawAccel::Mode::Classic;
        clamped_rising.x.gain = false;
        clamped_rising.x.acceleration = 0.02;
        clamped_rising.x.exponentClassic = 2;
        clamped_rising.x.cap = {0, 0};
        clamped_rising.speedMax = 20;
        supervisor.Validate(!refused(clamped_rising, device) && vectors_match(clamped_rising, device));
        RawAccel::Profile snapped_owner = owner;
        snapped_owner.snap = 20;
        snapped_owner.speedMax = 60;
        snapped_owner.ratioLR = 0.8;
        snapped_owner.ratioUD = 1.2;
        supervisor.Validate(counts_match(snapped_owner, device, 16));
        snapped_owner.snap = 46;
        supervisor.Validate(refused(snapped_owner, device));

        supervisor.NextTest();
        std::mt19937 table_rng(20261008);
        for (int points : {2, 3, 8, 50, 128, 200, 257}) {
            for (int round = 0; round < 6; round++) {
                RawAccel::Profile profile = owner;
                profile.x.mode = RawAccel::Mode::Lut;
                profile.x.gain = round % 2 == 1;
                float x = 0.5f + static_cast<float>(table_rng() % 100) / 50;
                float step = 700.0f / static_cast<float>(points - 1);
                for (int i = 0; i < points; i++) {
                    float sensitivity = 0.5f + static_cast<float>(table_rng() % 1000) / 250;
                    profile.x.data.push_back(x);
                    profile.x.data.push_back(profile.x.gain ? x * sensitivity : sensitivity);
                    x += step * (0.75f + static_cast<float>(table_rng() % 500) / 1000);
                }
                supervisor.Validate(!refused(profile, device) && vectors_match(profile, device));
            }
        }
        RawAccel::Profile table_owner = owner;
        table_owner.x.mode = RawAccel::Mode::Lut;
        table_owner.x.gain = false;
        table_owner.x.data = {2, 1, 10, 1.4f, 30, 2.2f, 80, 2.6f};
        supervisor.Validate(counts_match(table_owner, device, 9));
        RawAccel::Profile velocity_owner = table_owner;
        velocity_owner.x.gain = true;
        velocity_owner.x.data = {2, 2, 10, 14, 30, 66, 80, 208};
        supervisor.Validate(counts_match(velocity_owner, device, 11));
        RawAccel::Profile bad_table = table_owner;
        bad_table.x.data = {2, 1, 10, 1.4f, 10, 2.2f};
        supervisor.Validate(refused(bad_table, device));
        bad_table.x.data = {2, 1, 10};
        supervisor.Validate(refused(bad_table, device));
        bad_table.x.data.clear();
        for (int i = 0; i < 258; i++) {
            bad_table.x.data.push_back(static_cast<float>(i + 1));
            bad_table.x.data.push_back(1);
        }
        supervisor.Validate(refused(bad_table, device));

        supervisor.NextTest();
        auto round_trips = [](const RawAccel::Profile &profile, const RawAccel::DeviceConfig &config, unsigned seed) {
            Parameters params = RawAccel::ToParameters(profile, config);
            RawAccel::Settings again = RawAccel::FromParameters(params);
            return VectorsMatch(params, again.profiles.at(0), again.defaultDeviceConfig, 1e-6) &&
                   CountsMatch(params, again.profiles.at(0), again.defaultDeviceConfig, seed);
        };
        for (const RawAccel::DeviceConfig &config : {device, locked, automatic, short_max})
            supervisor.Validate(round_trips(owner, config, 17));
        snapped_owner.snap = 20;
        for (const RawAccel::Profile &profile : {classic_owner, natural_owner, jump_owner, synchronous_owner, table_owner,
                                                 velocity_owner, component_owner, weighted_owner, snapped_owner})
            supervisor.Validate(round_trips(profile, device, 18));
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during Raw Accel parity\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestRawAccelExport() {
    TestSupervisor supervisor{"Raw Accel Export"};

    auto exported_matches = [](const Parameters &params, unsigned seed = 0) {
        RawAccel::Settings settings = RawAccel::FromParameters(params);
        const RawAccel::Profile &profile = settings.profiles.at(0);
        const RawAccel::DeviceConfig &device = settings.defaultDeviceConfig;
        return VectorsMatch(params, profile, device, 1e-6) && (seed == 0 || CountsMatch(params, profile, device, seed));
    };

    auto refusal = [](const Parameters &params) {
        try {
            RawAccel::FromParameters(params);
        } catch (const RawAccel::Refused &refused) {
            return std::string(refused.what());
        }
        return std::string();
    };

    auto refused = [&](const Parameters &params) { return !refusal(params).empty(); };

    Parameters ready;
    ready.minTime = static_cast<float>(RawAccel::DefaultMinimumTime);
    ready.truncateCarry = true;
    ready.clockOnAnyReport = true;
    ready.exactMath = true;

    try {
        supervisor.NextTest();
        std::string upstream = refusal(Parameters{});
        supervisor.Validate(upstream.find("minTime") != std::string::npos &&
                            upstream.find("truncateCarry") != std::string::npos &&
                            upstream.find("clockOnAnyReport") != std::string::npos &&
                            upstream.find("exactMath") != std::string::npos);
        supervisor.Validate(!refused(ready) && exported_matches(ready, 21));

        supervisor.NextTest();
        Parameters linear = ready;
        linear.accelMode = AccelMode_Linear;
        linear.accel = 0.05f;
        for (bool smoothing : {false, true}) {
            for (float cap : {1.8f, 0.6f}) {
                linear.useSmoothing = smoothing;
                linear.midpoint = cap;
                supervisor.Validate(!refused(linear) && exported_matches(linear));
            }
        }
        linear.midpoint = 0;
        supervisor.Validate(refused(linear));
        Parameters classic = ready;
        classic.accelMode = AccelMode_Classic;
        classic.accel = 0.01f;
        for (bool smoothing : {false, true}) {
            for (float exponent : {1.5f, 2.0f, 3.0f}) {
                for (float offset : {0.0f, 3.0f}) {
                    for (float cap : {0.0f, 1.8f, 0.6f}) {
                        classic.useSmoothing = smoothing;
                        classic.exponent = exponent;
                        classic.inputOffset = offset;
                        classic.midpoint = cap;
                        classic.legacyCap = cap;
                        if (smoothing && cap == 0) {
                            supervisor.Validate(refused(classic));
                            continue;
                        }
                        supervisor.Validate(!refused(classic) && exported_matches(classic));
                    }
                }
            }
        }

        supervisor.NextTest();
        Parameters power = ready;
        power.accelMode = AccelMode_Power;
        power.motivity = 3;
        int power_exported = 0;
        for (float scale : {0.5f, 1.0f, 2.0f}) {
            for (float exponent : {0.15f, 0.4f}) {
                for (float offset : {0.0f, 0.5f}) {
                    for (int cap : {0, 1, 2}) {
                        power.accel = scale;
                        power.exponent = exponent;
                        power.midpoint = offset;
                        power.useSmoothing = cap == 1;
                        power.legacyCap = cap == 2 ? 2.5f : 0;
                        if (refused(power))
                            continue;
                        power_exported++;
                        supervisor.Validate(exported_matches(power));
                    }
                }
            }
        }
        supervisor.Validate(power_exported == 36);
        power.useSmoothing = true;
        power.midpoint = 0;
        power.motivity = 0;
        supervisor.Validate(refused(power));

        supervisor.NextTest();
        Parameters natural = ready;
        natural.accelMode = AccelMode_Natural;
        for (bool smoothing : {false, true}) {
            for (float decay : {0.05f, 0.3f}) {
                for (float limit : {0.5f, 1.0f, 1.5f, 3.0f}) {
                    for (float offset : {0.0f, 4.0f}) {
                        natural.useSmoothing = smoothing;
                        natural.accel = decay;
                        natural.exponent = limit;
                        natural.midpoint = offset;
                        supervisor.Validate(!refused(natural) && exported_matches(natural));
                    }
                }
            }
        }
        Parameters jump = ready;
        jump.accelMode = AccelMode_Jump;
        for (bool smoothing : {false, true}) {
            for (float smooth : {0.0f, 0.25f, 0.5f, 1.0f}) {
                for (float step : {4.0f, 20.0f}) {
                    for (float output : {0.5f, 3.0f}) {
                        jump.useSmoothing = smoothing;
                        jump.exponent = smooth;
                        jump.midpoint = step;
                        jump.accel = output;
                        supervisor.Validate(!refused(jump) && exported_matches(jump));
                    }
                }
            }
        }
        jump.exponent = 0.3f;
        jump.midpoint = 1 / 0.3f;
        supervisor.Validate(refused(jump));
        Parameters synchronous = ready;
        synchronous.accelMode = AccelMode_Synchronous;
        synchronous.motivity = 1.5f;
        for (bool smoothing : {false, true}) {
            for (float smooth : {0.0f, 0.5f, 1.0f}) {
                for (float speed : {2.0f, 30.0f}) {
                    for (float gamma : {0.5f, 3.0f}) {
                        synchronous.useSmoothing = smoothing;
                        synchronous.midpoint = smooth;
                        synchronous.accel = speed;
                        synchronous.exponent = gamma;
                        supervisor.Validate(!refused(synchronous) && exported_matches(synchronous));
                    }
                }
            }
        }
        synchronous.motivity = 1;
        supervisor.Validate(refused(synchronous));

        supervisor.NextTest();
        Parameters table = ready;
        table.accelMode = AccelMode_Lut;
        const double speeds[] = {2, 10, 30, 80}, scales[] = {1, 1.4, 2.2, 2.6};
        table.lutSize = 4;
        for (bool velocity : {false, true}) {
            for (int i = 0; i < table.lutSize; i++) {
                table.lutDataX[i] = speeds[i];
                table.lutDataY[i] = velocity ? speeds[i] * scales[i] : scales[i];
            }
            table.lutVelocity = velocity;
            table.accelMode = AccelMode_Lut;
            supervisor.Validate(!refused(table) && exported_matches(table, 26));
            table.accelMode = AccelMode_CustomCurve;
            supervisor.Validate(!refused(table) && exported_matches(table));
        }
        table.lutDataX[2] = table.lutDataX[1];
        supervisor.Validate(refused(table));
        Parameters motivity = ready;
        motivity.accelMode = AccelMode_Motivity;
        supervisor.Validate(refused(motivity));

        supervisor.NextTest();
        Parameters global = power;
        global.accel = 1;
        global.exponent = 0.4f;
        global.midpoint = 0;
        global.motivity = 3;
        global.sens = 1.5f;
        global.preScale = 1.25f;
        global.useAnisotropy = true;
        global.ratioYX = 2;
        global.rotation = 10;
        global.lpNorm = 3;
        global.domainY = 1.5f;
        global.rangeY = 0.6f;
        global.inputSmoothHalfLife = 0.5f;
        global.scaleSmoothHalfLife = 3;
        global.outputSmoothHalfLife = 2;
        global.axisSnap = 20;
        global.speedClamp = 60;
        global.ratioLR = 0.8f;
        global.ratioUD = 1.2f;
        supervisor.Validate(!refused(global) && exported_matches(global, 22));
        std::istringstream written(RawAccel::Write(RawAccel::FromParameters(global)));
        RawAccel::Settings reread = RawAccel::Read(written);
        supervisor.Validate(VectorsMatch(global, reread.profiles.at(0), reread.defaultDeviceConfig, 1e-6));
        supervisor.Validate(reread.defaultDeviceConfig.dpi == 800);
        Parameters fixed = global;
        fixed.fixedTime = true;
        fixed.minTime = 1;
        supervisor.Validate(!refused(fixed) && exported_matches(fixed, 23));
        supervisor.Validate(RawAccel::FromParameters(fixed).defaultDeviceConfig.pollingRate == 1000);
        Parameters short_max = global;
        short_max.maxTime = 30;
        supervisor.Validate(!refused(short_max) && exported_matches(short_max, 24));
        Parameters component = global;
        component.byComponent = true;
        component.yCurve.accelMode = AccelMode_Classic;
        component.yCurve.useSmoothing = true;
        component.yCurve.accel = 0.02f;
        component.yCurve.exponent = 2.5f;
        component.yCurve.midpoint = 3;
        supervisor.Validate(!refused(component) && exported_matches(component, 25));
        component.yCurve.accelMode = AccelMode_Motivity;
        supervisor.Validate(refused(component));

        supervisor.NextTest();
        Parameters odd_dpi = ready;
        odd_dpi.preScale = 0.8f;
        supervisor.Validate(!refused(odd_dpi) && RawAccel::FromParameters(odd_dpi).defaultDeviceConfig.dpi == 1250);
        odd_dpi.preScale = 0.7f;
        supervisor.Validate(refused(odd_dpi));
        Parameters odd_rate = ready;
        odd_rate.fixedTime = true;
        odd_rate.minTime = 0.3f;
        supervisor.Validate(refused(odd_rate));
        Parameters inverted = ready;
        inverted.maxTime = 0.01f;
        supervisor.Validate(refused(inverted));
        for (float Parameters::*field : {&Parameters::outCap, &Parameters::inCap, &Parameters::offset,
                                          &Parameters::asThreshold}) {
            Parameters own = ready;
            own.*field = 2;
            supervisor.Validate(refused(own));
        }
        Parameters still = ready;
        still.sens = 0;
        supervisor.Validate(refused(still));
        Parameters unreadable = ready;
        unreadable.useAnisotropy = true;
        unreadable.ratioYX = NAN;
        supervisor.Validate(refused(unreadable));
        unreadable.useAnisotropy = false;
        supervisor.Validate(!refused(unreadable));
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during Raw Accel export\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestProfileTable() {
    TestSupervisor supervisor{"Profile Table"};

    static accel_profile profiles[YEETMOUSE_MAX_PROFILES + 1];
    static yeetmouse_profile_args args;

    auto same_packets = [](const accel_profile &a, const accel_profile &b, const accel_device &device) {
        bool same = true;
        accel_state state_a{}, state_b{};
        for (int dx = -150; dx <= 150; dx += 13) {
            for (int dy = -150; dy <= 150; dy += 17) {
                FP_LONG ax = FP64_FromInt(dx), ay = FP64_FromInt(dy), bx = ax, by = ay;
                accel_packet(&a, &device, &state_a, &ax, &ay, FP64_1);
                accel_packet(&b, &device, &state_b, &bx, &by, FP64_1);
                auto exact = [](FP_LONG value) { return static_cast<double>(value) / 4294967296.0; };
                double scale = std::max(std::fabs(exact(bx)) + std::fabs(exact(by)), 1.0);
                same &= std::fabs(exact(ax) - exact(bx)) <= 1e-8 * scale && std::fabs(exact(ay) - exact(by)) <= 1e-8 * scale;
            }
        }
        return same;
    };

    auto loaded = [&](const Parameters &params, accel_profile &profile) {
        return DriverHelper::ProfileArgs(params, "probe", args) && profile_from_args(&profile, &args) == nullptr;
    };

    try {
        supervisor.NextTest();
        for (const char *name : {"power", "jump.v2", "a-b_c", "0"})
            supervisor.Validate(yeetmouse_name_valid(name));
        for (const char *name : {"", ".hidden", "-x", "a/b", "a b", "\xc3\xa9"})
            supervisor.Validate(!yeetmouse_name_valid(name));
        std::string longest(YEETMOUSE_NAME_LEN - 1, 'p'), overlong(YEETMOUSE_NAME_LEN, 'p');
        supervisor.Validate(yeetmouse_name_valid(longest.c_str()) && !yeetmouse_name_valid(overlong.c_str()));

        supervisor.NextTest();
        std::ifstream file(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        RawAccel::Settings settings = RawAccel::Read(file);
        Parameters owner = RawAccel::ToParameters(settings.profiles.at(0), settings.devices.at(0).config);
        Parameters linear;
        linear.accelMode = AccelMode_Linear;
        linear.accel = 0.05f;
        linear.useSmoothing = false;
        Parameters motivity;
        motivity.accelMode = AccelMode_Motivity;
        Parameters synchronous;
        synchronous.accelMode = AccelMode_Synchronous;
        synchronous.accel = 8;
        synchronous.exponent = 1;
        synchronous.motivity = 2;
        synchronous.midpoint = 0.5f;
        Parameters component = owner;
        component.byComponent = true;
        component.yCurve.accelMode = AccelMode_Classic;
        component.yCurve.accel = 0.02f;
        component.yCurve.exponent = 2.5f;
        component.yCurve.midpoint = 3;
        component.inputSmoothHalfLife = 0.5f;
        component.axisSnap = 20;
        component.rotation = 8;
        component.useAnisotropy = true;
        component.ratioYX = 1.3f;
        component.domainY = 1.5f;
        Parameters table = owner;
        table.accelMode = AccelMode_Lut;
        table.lutVelocity = true;
        table.lutSize = 4;
        const double speeds[] = {2, 10, 30, 80}, scales[] = {1, 1.4, 2.2, 2.6};
        for (int i = 0; i < 4; i++) {
            table.lutDataX[i] = speeds[i];
            table.lutDataY[i] = speeds[i] * scales[i];
        }
        for (const Parameters &params : {owner, linear, motivity, synchronous, component, table}) {
            TestManager::ApplyParameters(params);
            supervisor.Validate(loaded(params, profiles[0]) &&
                                same_packets(profiles[0], TestManager::GetProfile(), TestManager::GetDevice()));
        }

        supervisor.NextTest();
        supervisor.Validate(DriverHelper::ProfileArgs(owner, "probe", args));
        yeetmouse_profile_args good = args;
        auto refused = [&](const std::function<void(yeetmouse_profile_args &)> &spoil) {
            args = good;
            spoil(args);
            return profile_from_args(&profiles[0], &args) != nullptr;
        };
        auto reason = [&](const std::function<void(yeetmouse_profile_args &)> &spoil) {
            args = good;
            spoil(args);
            const char *problem = profile_from_args(&profiles[0], &args);
            return std::string(problem ? problem : "");
        };
        supervisor.Validate(profile_from_args(&profiles[0], &good) == nullptr &&
                            profiles[0].digest == yeetmouse_digest(&good, sizeof(good)));
        args = good;
        args.sensitivity += 1;
        supervisor.Validate(profile_from_args(&profiles[1], &args) == nullptr && profiles[1].digest != profiles[0].digest);
        supervisor.Validate(reason([](yeetmouse_profile_args &a) { a.lp_norm = FP64_FromDouble(0.5); }).find("Lp Norm") == 0);
        supervisor.Validate(reason([](yeetmouse_profile_args &a) {
            a.x.mode = AccelMode_Linear;
            a.x.acceleration = 0;
        }).find("Linear needs") != std::string::npos);
        supervisor.Validate(reason([](yeetmouse_profile_args &a) {
            a.x.mode = AccelMode_Natural;
            a.x.exponent = FP64_1;
            a.x.acceleration = 0;
        }).find("Limit other than 1") != std::string::npos);
        supervisor.Validate(reason([](yeetmouse_profile_args &a) {
            a.x.mode = AccelMode_Lut;
            a.x.lut_size = 1;
        }).find("two points or more") != std::string::npos);
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.name[0] = '.'; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.x.mode = AccelMode_Count; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.y.lut_size = YEETMOUSE_LUT_POINTS + 1; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.x.use_smoothing = 2; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.reserved[3] = 1; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.lp_norm = FP64_FromDouble(0.5); }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.exact_math = 2; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.ratio_lr = 0; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.axis_snap = FP64_1; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) { a.input_half_life = -FP64_1; }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) {
            a.x.mode = AccelMode_Synchronous;
            a.x.motivity = FP64_1;
        }));
        supervisor.Validate(refused([](yeetmouse_profile_args &a) {
            a.by_component = 1;
            a.y.mode = AccelMode_Lut;
            a.y.lut_size = 1;
        }));
        Parameters unreadable = owner;
        unreadable.sens = NAN;
        supervisor.Validate(!DriverHelper::ProfileArgs(unreadable, "probe", args));
        supervisor.Validate(!DriverHelper::ProfileArgs(owner, std::string(YEETMOUSE_NAME_LEN, 'p'), args));

        Parameters timing = owner;
        timing.fixedTime = true;
        timing.minTime = 0;
        supervisor.Validate(!Profiles::DefaultRefusal(owner) && !Profiles::DriverRefusal(timing, "default") &&
                            Profiles::DefaultRefusal(timing).value_or("").find("Fixed time") != std::string::npos);
        timing = owner;
        timing.preScale = 0;
        supervisor.Validate(Profiles::DefaultRefusal(timing).value_or("").find("Pre-Scale") != std::string::npos);

        Parameters stale = owner;
        stale.lutSize = 2;
        stale.lutDataX[0] = 3;
        stale.lutDataY[0] = 4;
        stale.yCurve.lutSize = 2;
        stale.yCurve.lutDataX[1] = 5;
        yeetmouse_profile_args clean_args{}, stale_args{};
        supervisor.Validate(owner.accelMode != AccelMode_Lut && !owner.byComponent &&
                            DriverHelper::ProfileArgs(owner, "probe", clean_args) &&
                            DriverHelper::ProfileArgs(stale, "probe", stale_args) &&
                            yeetmouse_digest(&clean_args, sizeof(clean_args)) ==
                                yeetmouse_digest(&stale_args, sizeof(stale_args)));
        stale.accelMode = AccelMode_Lut;
        supervisor.Validate(DriverHelper::ProfileArgs(stale, "probe", stale_args) && stale_args.x.lut_size == 2 &&
                            stale_args.x.lut_x[0] == FP64_FromInt(3) && stale_args.y.lut_size == 0);

        supervisor.NextTest();
        static profile_table state;
        static accel_profile fallback;
        state = {};
        state.default_profile = &fallback;
        accel_profile *replaced = nullptr;
        for (int i = 0; i < YEETMOUSE_MAX_PROFILES; i++)
            supervisor.Validate(table_load(&state, ("p" + std::to_string(i)).c_str(), &profiles[i], &replaced) == 0 &&
                                replaced == nullptr);
        supervisor.Validate(table_load(&state, "extra", &profiles[YEETMOUSE_MAX_PROFILES], &replaced) == -ENOSPC);
        supervisor.Validate(table_load(&state, "p3", &profiles[YEETMOUSE_MAX_PROFILES], &replaced) == 0 &&
                            replaced == &profiles[3]);
        supervisor.Validate(table_find(&state, "p3") == 3 && table_find(&state, "missing") == -1);
        supervisor.Validate(table_load(&state, "bad/name", &profiles[0], &replaced) == -EINVAL);

        supervisor.NextTest();
        static yeetmouse_devices_args devices;
        auto line = [](yeetmouse_device_args &device, __u16 vendor, __u16 product, const char *profile) {
            device = {};
            std::strncpy(device.profile, profile, YEETMOUSE_NAME_LEN - 1);
            device.vendor = vendor;
            device.product = product;
            device.pre_scale = FP64_FromDouble(0.625);
            device.min_time = FP64_1;
            device.max_time = FP64_100;
        };
        devices = {};
        devices.count = 3;
        line(devices.devices[0], 0x046d, 0xc539, "p1");
        line(devices.devices[1], 0x1532, 0x0084, "p2");
        line(devices.devices[2], 0x045e, 0x0040, "");
        devices.devices[2].disabled = 1;
        supervisor.Validate(table_set_devices(&state, &devices) == 0);
        auto through = [&](__u16 vendor, __u16 product, bool paired, __u16 receiver_vendor, __u16 receiver_product) {
            device_path path = {vendor, product, paired, receiver_vendor, receiver_product, ""};
            return table_resolve(&state, &path);
        };
        auto resolve = [&](__u16 vendor, __u16 product) { return through(vendor, product, false, 0, 0); };
        table_choice unlisted = resolve(0x1234, 0x5678);
        supervisor.Validate(!unlisted.disabled && !unlisted.claimed && unlisted.profile == &fallback &&
                            unlisted.device == &state.default_device && unlisted.slot == -1 && unlisted.line == nullptr);
        table_choice g502 = resolve(0x046d, 0xc539);
        supervisor.Validate(!g502.disabled && g502.profile == &profiles[1] && g502.slot == 1 && g502.line == &state.devices[0] &&
                            g502.device == &state.devices[0].device &&
                            g502.device->pre_scale == FP64_FromDouble(0.625) && g502.device->min_time == FP64_1);
        table_choice raw = resolve(0x045e, 0x0040);
        supervisor.Validate(raw.disabled && raw.profile == nullptr && raw.device == nullptr && raw.line == &state.devices[2]);
        table_choice paired = through(0x046d, 0x407f, true, 0x046d, 0xc539);
        supervisor.Validate(!paired.disabled && paired.profile == &profiles[1] && paired.line == &state.devices[0] &&
                            paired.device->pre_scale == FP64_FromDouble(0.625));
        supervisor.Validate(through(0x1532, 0x0084, true, 0x046d, 0xc539).profile == &profiles[2]);
        supervisor.Validate(through(0x1234, 0x5678, true, 0x045e, 0x0040).disabled);
        table_choice stray = through(0x1234, 0x5678, true, 0x1050, 0x0407);
        supervisor.Validate(!stray.disabled && stray.profile == &fallback && stray.device == &state.default_device &&
                            stray.line == nullptr);
        table_choice unpaired = through(0x046d, 0x407f, false, 0x046d, 0xc539);
        supervisor.Validate(unpaired.profile == &fallback && unpaired.device == &state.default_device && unpaired.line == nullptr);

        // Hardware serial (uniq) matching across wired vs wireless transport IDs and distinct identical mice:
        yeetmouse_devices_args uniq_devices = {};
        uniq_devices.count = 2;
        line(uniq_devices.devices[0], 0x046d, 0x407f, "p1");
        yeetmouse_copy_uniq(uniq_devices.devices[0].uniq, "59-e8-1a-79");
        line(uniq_devices.devices[1], 0x046d, 0x407f, "p2");
        yeetmouse_copy_uniq(uniq_devices.devices[1].uniq, "aa-bb-cc-dd");
        supervisor.Validate(table_set_devices(&state, &uniq_devices) == 0);
        device_path wired_same = {0x046d, 0xc08d, false, 0, 0, ""};
        yeetmouse_copy_uniq(wired_same.uniq, "59-e8-1a-79");
        device_path second_same = {0x046d, 0x407f, true, 0x046d, 0xc539, ""};
        yeetmouse_copy_uniq(second_same.uniq, "aa-bb-cc-dd");
        supervisor.Validate(table_resolve(&state, &wired_same).profile == &profiles[1]);
        supervisor.Validate(table_resolve(&state, &second_same).profile == &profiles[2]);
        char bad_uniq[YEETMOUSE_UNIQ_LEN];
        yeetmouse_copy_uniq(bad_uniq, "00:00:00:00:00:00");
        supervisor.Validate(bad_uniq[0] == '\0');
        char phys_out[YEETMOUSE_PHYS_LEN];
        yeetmouse_copy_phys_group(phys_out, "usb-0000:7c:00.4-2/input2:1");
        supervisor.Validate(std::string(phys_out) == "usb-0000:7c:00.4-2");
        supervisor.Validate(table_set_devices(&state, &devices) == 0);

        auto set_refused = [&](int error, const std::function<void(yeetmouse_devices_args &)> &spoil) {
            yeetmouse_devices_args spoiled = devices;
            spoil(spoiled);
            bool result = table_set_devices(&state, &spoiled) == error;
            return result && resolve(0x046d, 0xc539).profile == &profiles[1] && state.device_count == 3;
        };
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.devices[1].vendor = 0x046d; d.devices[1].product = 0xc539; }));
        supervisor.Validate(set_refused(-ENOENT, [](yeetmouse_devices_args &d) { std::strcpy(d.devices[0].profile, "missing"); }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { std::strcpy(d.devices[2].profile, "p1"); }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.devices[0].min_time = -FP64_1; }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.devices[0].pre_scale = 0; }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.devices[0].fixed_time = 1; d.devices[0].min_time = 0; }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.count = YEETMOUSE_MAX_DEVICES + 1; }));
        supervisor.Validate(set_refused(-EINVAL, [](yeetmouse_devices_args &d) { d.devices[0].reserved[1] = 1; }));

        supervisor.NextTest();
        supervisor.Validate(table_claim(&state, 1, "p5") == 0);
        supervisor.Validate(resolve(0x046d, 0xc539).profile == &profiles[5] && resolve(0x046d, 0xc539).claimed &&
                            resolve(0x046d, 0xc539).slot == 5 &&
                            resolve(0x046d, 0xc539).device->pre_scale == FP64_FromDouble(0.625));
        supervisor.Validate(resolve(0x1234, 0x5678).profile == &profiles[5] &&
                            resolve(0x1234, 0x5678).device == &state.default_device);
        supervisor.Validate(resolve(0x045e, 0x0040).disabled);
        supervisor.Validate(table_claim(&state, 2, "p6") == 0 && resolve(0x1532, 0x0084).profile == &profiles[6]);
        table_release(&state, 2);
        supervisor.Validate(resolve(0x1532, 0x0084).profile == &profiles[5]);
        supervisor.Validate(table_claim(&state, 2, "p6") == 0);
        table_release(&state, 1);
        supervisor.Validate(resolve(0x1532, 0x0084).profile == &profiles[6]);
        table_release(&state, 2);
        supervisor.Validate(resolve(0x1532, 0x0084).profile == &profiles[2] && state.claim_count == 0);
        supervisor.Validate(table_claim(&state, 3, "missing") == -ENOENT && table_claim(&state, 3, "") == -EINVAL);
        for (int i = 0; i < YEETMOUSE_MAX_CLAIMS; i++)
            supervisor.Validate(table_claim(&state, 100 + i, "p7") == 0);
        supervisor.Validate(table_claim(&state, 999, "p7") == -ENOSPC);
        supervisor.Validate(table_claim(&state, 100, "p8") == 0 && resolve(0, 0).profile == &profiles[8]);
        for (int i = 0; i < YEETMOUSE_MAX_CLAIMS; i++)
            table_release(&state, 100 + i);

        supervisor.NextTest();
        accel_profile *dropped = nullptr;
        supervisor.Validate(table_drop(&state, "p1", &dropped) == -EBUSY && dropped == nullptr);
        supervisor.Validate(table_claim(&state, 4, "p9") == 0 && table_drop(&state, "p9", &dropped) == -EBUSY);
        table_release(&state, 4);
        supervisor.Validate(table_drop(&state, "p9", &dropped) == 0 && dropped == &profiles[9] &&
                            table_find(&state, "p9") == -1);
        supervisor.Validate(table_drop(&state, "p9", &dropped) == -ENOENT);
        supervisor.Validate(table_load(&state, "fresh", &profiles[9], &replaced) == 0 && table_find(&state, "fresh") == 9);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during profile table\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestProfileFiles() {
    TestSupervisor supervisor{"Profile Files"};

    auto devices = [](const std::string &text) {
        std::istringstream stream(text);
        return Profiles::ReadDevices(stream);
    };
    auto refused = [&](const std::string &text, const std::string &reason) {
        try {
            devices(text);
        } catch (const Profiles::Refused &refusal) {
            return std::string(refusal.what()).find(reason) != std::string::npos;
        }
        return false;
    };
    const std::string good = "046d:c539 power preScale=0.625 minTime=1 maxTime=100 fixedTime=0 "
                             "windowsId=HID\\VID_046D&PID_C539&MI_01&Col01\n"
                             "\n"
                             "045e:0040 disabled\n"
                             "1532:0084 jump.v2 fixedTime=1 minTime=0.125 maxTime=50 preScale=2\n";

    try {
        supervisor.NextTest();
        std::vector<Profiles::DeviceLine> lines = devices(good);
        supervisor.Validate(lines.size() == 3);
        supervisor.Validate(lines[0].vendor == 0x046d && lines[0].product == 0xc539 && lines[0].profile == "power" &&
                            lines[0].preScale == 0.625 && lines[0].minTime == 1 && lines[0].maxTime == 100 &&
                            !lines[0].fixedTime && lines[0].windowsId == "HID\\VID_046D&PID_C539&MI_01&Col01");
        supervisor.Validate(lines[1].disabled() && lines[1].vendor == 0x045e);
        supervisor.Validate(lines[2].fixedTime && lines[2].minTime == 0.125 && lines[2].preScale == 2);
        std::vector<Profiles::DeviceLine> again = devices(Profiles::WriteDevices(lines));
        supervisor.Validate(Profiles::WriteDevices(again) == Profiles::WriteDevices(lines) && again.size() == 3);

        supervisor.NextTest();
        supervisor.Validate(refused("46d:c539 power preScale=1 minTime=0 maxTime=100 fixedTime=0", "vendor:product"));
        supervisor.Validate(refused("046d:c539", "names no profile"));
        supervisor.Validate(refused("046d:c539 a/b preScale=1 minTime=0 maxTime=100 fixedTime=0", "not a valid profile"));
        supervisor.Validate(refused("046d:c539 power preScale=1 maxTime=100 fixedTime=0", "minTime is missing"));
        supervisor.Validate(refused("046d:c539 power preScale=1 preScale=2 minTime=0 maxTime=100 fixedTime=0", "twice"));
        supervisor.Validate(refused("046d:c539 power dpi=800 preScale=1 minTime=0 maxTime=100 fixedTime=0",
                                    "not a device setting"));
        supervisor.Validate(refused("046d:c539 power preScale=1 minTime=0 maxTime=100 fixedTime=2", "not a device setting"));
        supervisor.Validate(refused("046d:c539 power preScale=x minTime=0 maxTime=100 fixedTime=0", "not a number"));
        supervisor.Validate(refused(good + "046D:C539 other preScale=1 minTime=0 maxTime=100 fixedTime=0", "listed twice"));

        supervisor.NextTest();
        yeetmouse_devices_args args = Profiles::DevicesArgs(lines);
        __s64 expected = 0;
        supervisor.Validate(DriverHelper::FixedPoint(0.625, expected) && args.count == 3 &&
                            args.devices[0].pre_scale == expected && std::string(args.devices[0].profile) == "power");
        supervisor.Validate(args.devices[1].disabled == 1 && args.devices[1].profile[0] == '\0');
        auto args_refused = [](std::vector<Profiles::DeviceLine> spoiled, const std::string &reason) {
            try {
                Profiles::DevicesArgs(spoiled);
            } catch (const Profiles::Refused &refusal) {
                return std::string(refusal.what()).find(reason) != std::string::npos;
            }
            return false;
        };
        std::vector<Profiles::DeviceLine> spoiled = lines;
        spoiled[0].preScale = 0;
        supervisor.Validate(args_refused(spoiled, "Pre-Scale must be above 0"));
        spoiled = lines;
        spoiled[2].minTime = 0;
        supervisor.Validate(args_refused(spoiled, "Fixed time needs a Min Time above 0"));
        spoiled = std::vector<Profiles::DeviceLine>(YEETMOUSE_MAX_DEVICES + 1, lines[0]);
        supervisor.Validate(args_refused(spoiled, "more than"));

        supervisor.NextTest();
        Parameters curve;
        curve.accelMode = AccelMode_Lut;
        curve.lutSize = 3;
        curve.lutVelocity = true;
        const double speeds[] = {1, 5, 20};
        for (int i = 0; i < 3; i++) {
            curve.lutDataX[i] = speeds[i];
            curve.lutDataY[i] = speeds[i] * 2;
        }
        curve.sens = 1.5f;
        curve.preScale = 0.5f;
        curve.minTime = 1;
        std::string written = Profiles::WriteProfile(curve);
        supervisor.Validate(written.find("preScale") == std::string::npos && written.find("minTime") == std::string::npos &&
                            written.find("maxTime") == std::string::npos && written.find("fixedTime") == std::string::npos);
        std::istringstream profile_text(written);
        Parameters read = Profiles::ReadProfile(profile_text);
        supervisor.Validate(read.accelMode == AccelMode_Lut && read.lutSize == 3 && read.lutVelocity && read.sens == 1.5f &&
                            read.lutDataX[2] == 20 && read.lutDataY[2] == 40);
        bool device_key_refused = false;
        try {
            std::istringstream with_device(written + "preScale=0.5\n");
            Profiles::ReadProfile(with_device);
        } catch (const Profiles::Refused &refusal) {
            device_key_refused = std::string(refusal.what()).find("devices.conf") != std::string::npos;
        }
        supervisor.Validate(device_key_refused);

        supervisor.NextTest();
        std::filesystem::path root = SCRATCH_DIR;
        std::filesystem::remove_all(root);
        supervisor.Validate(Profiles::ProfileNames(root).empty() && Profiles::LoadDevicesFile(root).empty());
        std::filesystem::create_directories(root / "profiles");
        Profiles::SaveFile(root / "profiles" / "power.conf", written);
        Profiles::SaveFile(root / "profiles" / "jump.conf", written);
        Profiles::SaveFile(root / "profiles" / "notes.txt", "not a profile\n");
        Profiles::SaveFile(root / "devices.conf", good);
        supervisor.Validate(Profiles::ProfileNames(root) == std::vector<std::string>{"jump", "power"});
        supervisor.Validate(Profiles::LoadProfileFile(root, "power").lutSize == 3);
        supervisor.Validate(Profiles::LoadDevicesFile(root).size() == 3);
        Profiles::SaveFile(root / "devices.conf", "045e:0040 disabled\n");
        bool temporary_left = false;
        for (const auto &entry : std::filesystem::directory_iterator(root))
            temporary_left |= entry.path().filename().string().rfind("devices.conf.", 0) == 0;
        supervisor.Validate(Profiles::LoadDevicesFile(root).size() == 1 && !temporary_left);

        Profiles::SaveFile(root / "target.txt", "old\n");
        std::filesystem::create_symlink("target.txt", root / "link.txt");
        Profiles::SaveFile(root / "link.txt", "new\n");
        std::ifstream through(root / "target.txt");
        std::string landed((std::istreambuf_iterator<char>(through)), std::istreambuf_iterator<char>());
        supervisor.Validate(std::filesystem::is_symlink(root / "link.txt") && landed == "new\n");
        std::filesystem::create_symlink("missing.txt", root / "dangling.txt");
        bool dangling_refused = false;
        try {
            Profiles::SaveFile(root / "dangling.txt", "new\n");
        } catch (const Profiles::Refused &) {
            dangling_refused = true;
        }
        supervisor.Validate(dangling_refused && std::filesystem::is_symlink(root / "dangling.txt"));
        for (const char *name : {"target.txt", "link.txt", "dangling.txt"})
            std::filesystem::remove(root / name);
        bool bad_name_refused = false;
        try {
            Profiles::LoadProfileFile(root, "../devices");
        } catch (const Profiles::Refused &) {
            bad_name_refused = true;
        }
        supervisor.Validate(bad_name_refused);
        std::filesystem::remove_all(root);

        supervisor.NextTest();
        std::istringstream proc("I: Bus=0003 Vendor=046d Product=c539 Version=0111\n"
                                "N: Name=\"Logitech G502\"\n"
                                "H: Handlers=sysrq kbd event5 yeetmouse \n"
                                "\n"
                                "I: Bus=0003 Vendor=1532 Product=0084 Version=0111\n"
                                "N: Name=\"Razer Keyboard\"\n"
                                "H: Handlers=kbd event6 \n"
                                "\n"
                                "I: Bus=0005 Vendor=05ac Product=0265 Version=0001\n"
                                "N: Name=\"Magic Mouse\"\n"
                                "H: Handlers=event7 yeetmouse\n"
                                "\n"
                                "I: Bus=001c Vendor=05ac Product=0343 Version=0352\n"
                                "N: Name=\"Apple SPI Trackpad\"\n"
                                "H: Handlers=event2 mouse0 \n"
                                "B: PROP=5\n"
                                "B: EV=1b\n"
                                "B: KEY=e520 10000 0 0 0 0\n"
                                "B: ABS=67f800001000003\n"
                                "\n"
                                "I: Bus=0018 Vendor=04f3 Product=2b7c Version=0100\n"
                                "N: Name=\"Touchscreen\"\n"
                                "H: Handlers=event8\n"
                                "B: PROP=2\n"
                                "B: KEY=420 0 0 0 0 0\n"
                                "\n"
                                "I: Bus=0003 Vendor=056a Product=0374 Version=0100\n"
                                "N: Name=\"Pen Tablet\"\n"
                                "H: Handlers=event9\n"
                                "B: PROP=1\n"
                                "B: KEY=1c63 0 0 0 0 0\n");
        std::vector<Profiles::ConnectedMouse> mice = Profiles::ReadConnectedMice(proc);
        supervisor.Validate(mice.size() == 3 && mice[0].vendor == 0x046d && mice[0].product == 0xc539 &&
                            mice[0].name == "Logitech G502" && !mice[0].touchpad && mice[1].vendor == 0x05ac &&
                            mice[1].name == "Magic Mouse" && !mice[1].touchpad);
        supervisor.Validate(mice.size() == 3 && mice[2].name == "Apple SPI Trackpad" && mice[2].product == 0x0343 &&
                            mice[2].touchpad);
        std::istringstream live_text(
            "version 1\ngeneration 3\ndefault digest=1 pre_scale=1 min_time=0 max_time=1 fixed_time=0\n"
            "mouse 046d:407f receiver=046d:c539 line=046d:c539 profile=power name=Logitech G502\n"
            "mouse 046d:c08d line=046d:c08d profile=jump name=Logitech G502 HERO Gaming Mouse\n"
            "mouse 045e:0040 line=045e:0040 disabled name=Microsoft Mouse\n");
        Profiles::LiveStatus live = Profiles::ReadStatus(live_text);
        Profiles::LiveStatus g502_only = live;
        g502_only.mice.resize(1);
        supervisor.Validate(Profiles::LaunchTarget(g502_only) == "power" && Profiles::LaunchTarget(live).empty());
        Profiles::LiveStatus with_unlisted = g502_only;
        with_unlisted.mice.push_back(Profiles::LiveMouse{});
        supervisor.Validate(Profiles::LaunchTarget(with_unlisted) == "power");
        Profiles::LiveStatus claimed = g502_only;
        claimed.mice[0].claimed = true;
        supervisor.Validate(Profiles::LaunchTarget(claimed).empty());
        supervisor.Validate(Profiles::MiceUsing(live, "power") == std::vector<std::string>{"Logitech G502"} &&
                            Profiles::MiceUsing(live, "").empty());
        live.mice[1].profile.clear();
        supervisor.Validate(Profiles::MiceUsing(live, "") ==
                            std::vector<std::string>{"Logitech G502 HERO Gaming Mouse"});

        std::istringstream dup_status(
            "version 1\ngeneration 4\ndefault digest=1 pre_scale=1 min_time=0 max_time=1 fixed_time=0\n"
            "mouse 046d:407f phys=usb-1 uniq=59-e8-1a-79 profile=power name=Logitech G502 System Control\n"
            "mouse 046d:407f phys=usb-1 uniq=59-e8-1a-79 profile=power name=Logitech G502\n"
            "mouse 046d:407f phys=usb-2 uniq=11-22-33-44 profile=power name=Logitech G502\n");
        Profiles::LiveStatus deduped = Profiles::ReadStatus(dup_status);
        supervisor.Validate(deduped.mice.size() == 2 && deduped.mice[0].name == "Logitech G502" &&
                            deduped.mice[0].uniq == "59-e8-1a-79" && deduped.mice[1].uniq == "11-22-33-44");

        // TrayModel snapshot states, pause/resume lines, and menu action lookup:
        std::vector<Profiles::DeviceLine> tray_cfg = {
            {0x046d, 0x407f, "power", 1, 0, 100, false, "59-e8-1a-79", "Logitech G502", ""}};
        Tray::Snapshot tray_off = Tray::BuildSnapshot(std::nullopt, "Offline", "no backend", {"power", "jump"}, tray_cfg, false);
        supervisor.Validate(tray_off.state == Tray::VisualState::Offline &&
                            tray_off.iconName == "yeetmouse-tray-offline");
        Tray::Snapshot tray_active = Tray::BuildSnapshot(deduped, "Kernel driver active", "", {"power", "jump"}, tray_cfg, false);
        supervisor.Validate(tray_active.state == Tray::VisualState::Active &&
                            tray_active.iconName == "yeetmouse-tray-active" &&
                            tray_active.summary == "Kernel driver active · 2 mice");
        const Tray::MenuItem *pause_item = nullptr;
        for (const Tray::MenuItem &item : tray_active.items)
            if (item.action == Tray::ActionKind::TogglePause)
                pause_item = &item;
        supervisor.Validate(pause_item != nullptr && !pause_item->checked &&
                            Tray::FindItem(tray_active.items, pause_item->id) == pause_item);
        std::vector<Profiles::DeviceLine> paused_lines = Tray::BuildPausedLines(deduped, tray_cfg);
        supervisor.Validate(paused_lines.size() == 2 && paused_lines[0].disabled() && paused_lines[1].disabled() &&
                            paused_lines[1].uniq == "11-22-33-44");
        Tray::Snapshot tray_paused = Tray::BuildSnapshot(deduped, "Kernel driver active", "", {"power", "jump"}, tray_cfg, true, true);
        const Tray::MenuItem *toggle_gui_closed = nullptr;
        const Tray::MenuItem *toggle_gui_open = nullptr;
        for (const Tray::MenuItem &item : tray_active.items)
            if (item.action == Tray::ActionKind::OpenGui)
                toggle_gui_closed = &item;
        for (const Tray::MenuItem &item : tray_paused.items)
            if (item.action == Tray::ActionKind::OpenGui)
                toggle_gui_open = &item;
        supervisor.Validate(tray_paused.state == Tray::VisualState::Paused &&
                            tray_paused.iconName == "yeetmouse-tray-paused" &&
                            toggle_gui_closed != nullptr && toggle_gui_closed->label == "Show YeetMouse" &&
                            toggle_gui_open != nullptr && toggle_gui_open->label == "Hide YeetMouse" &&
                            tray_paused.fingerprint !=
                                Tray::BuildSnapshot(deduped, "Kernel driver active", "", {"power", "jump"}, tray_cfg, true, false)
                                    .fingerprint);
        const Tray::MenuItem *quit_item = nullptr;
        for (const Tray::MenuItem &item : tray_active.items)
            if (item.action == Tray::ActionKind::Quit)
                quit_item = &item;
        supervisor.Validate(quit_item != nullptr && quit_item->label == "Quit YeetMouse");

        std::filesystem::path tmp_cfg_root =
            std::filesystem::temp_directory_path() / ("yeetmouse-gui-test-" + std::to_string(static_cast<long>(getpid())));
        std::filesystem::path gui_cfg = tmp_cfg_root / "yeetmouse" / "gui.conf";
        std::error_code cfg_ec;
        std::filesystem::remove_all(tmp_cfg_root, cfg_ec);
        supervisor.Validate(!Profiles::ReadCloseToTray(gui_cfg).has_value());
        Profiles::WriteCloseToTray(gui_cfg, true);
        supervisor.Validate(Profiles::ReadCloseToTray(gui_cfg) == std::optional<bool>(true));
        Profiles::WriteCloseToTray(gui_cfg, false);
        supervisor.Validate(Profiles::ReadCloseToTray(gui_cfg) == std::optional<bool>(false));
        std::filesystem::remove_all(tmp_cfg_root, cfg_ec);

        const char *test_pid_file = "yeetmouse-unit-test.pid";
        long holder = 0;
        int lock_fd = Profiles::ClaimPidLock(test_pid_file, &holder);
        supervisor.Validate(lock_fd >= 0 && holder == 0 &&
                            Profiles::RunningPid(test_pid_file) == static_cast<long>(getpid()));
        long contended_holder = 0;
        int second_fd = Profiles::ClaimPidLock(test_pid_file, &contended_holder);
        supervisor.Validate(second_fd < 0 && contended_holder == static_cast<long>(getpid()));
        Profiles::ReleasePidLock(lock_fd, test_pid_file);
        supervisor.Validate(Profiles::RunningPid(test_pid_file) == 0);

        Parameters from;
        from.sens = 0.3f;
        from.minTime = 1;
        from.truncateCarry = true;
        from.accelMode = AccelMode_Power;
        from.accel = 1;
        from.exponent = 0.15f;
        Parameters to;
        to.accelMode = AccelMode_Jump;
        to.accel = 2;
        to.exponent = 0;
        to.midpoint = 9.75f;
        Profiles::CarryGlobals(from, to);
        supervisor.Validate(to.sens == 0.3f && to.minTime == 1 && to.truncateCarry && to.accelMode == AccelMode_Jump &&
                            to.accel == 2 && to.exponent == 0 && to.midpoint == 9.75f);

        for (AccelMode mode : {AccelMode_Linear, AccelMode_Power, AccelMode_Classic, AccelMode_Motivity,
                               AccelMode_Synchronous, AccelMode_Natural, AccelMode_Jump}) {
            Parameters defaults = Profiles::CurveDefaults(mode);
            std::optional<std::string> refusal = Profiles::DriverRefusal(defaults, "defaults");
            supervisor.Validate(defaults.accelMode == mode && !refusal);
        }
        Parameters stalled = Profiles::CurveDefaults(AccelMode_Linear);
        stalled.accel = 0;
        std::optional<std::string> reason = Profiles::DriverRefusal(stalled, "stalled");
        supervisor.Validate(reason && reason->find("Linear") != std::string::npos &&
                            reason->find("Acceleration above 0") != std::string::npos);

        supervisor.NextTest();
        std::filesystem::remove_all(root);
        auto edit_refused = [](const std::function<void()> &edit, const std::string &reason) {
            try {
                edit();
            } catch (const Profiles::Refused &refusal) {
                return std::string(refusal.what()).find(reason) != std::string::npos;
            }
            return false;
        };
        Parameters defaults;
        defaults.preScale = 0.75f;
        defaults.minTime = 0.5f;
        Profiles::SaveProfile(root, "power", curve);
        Profiles::SaveProfile(root, "jump", curve);
        auto mode = std::filesystem::status(root / "profiles" / "power.conf").permissions();
        supervisor.Validate((mode & std::filesystem::perms::group_write) != std::filesystem::perms::none);
        supervisor.Validate(edit_refused([&] { Profiles::SaveProfile(root, "disabled", curve); }, "not a valid"));
        std::vector<Profiles::DeviceLine> assigned = Profiles::AssignDevice(root, defaults, 0x046d, 0xc539, "power", {});
        supervisor.Validate(assigned.size() == 1 && assigned[0].preScale == 0.75 && assigned[0].minTime == 0.5 &&
                            Profiles::LoadDevicesFile(root).size() == 1);
        assigned = Profiles::AssignDevice(root, defaults, 0x046d, 0xc539, "jump", {"preScale=0.625"});
        supervisor.Validate(assigned.size() == 1 && assigned[0].profile == "jump" && assigned[0].preScale == 0.625 &&
                            assigned[0].minTime == 0.5);
        assigned = Profiles::AssignDevice(root, defaults, 0x1532, 0x0084, Profiles::Disabled, {});
        supervisor.Validate(assigned.size() == 2 && assigned[1].disabled());
        supervisor.Validate(edit_refused([&] { Profiles::AssignDevice(root, defaults, 0x1234, 1, "missing", {}); },
                                         "cannot open"));
        supervisor.Validate(edit_refused([&] { Profiles::AssignDevice(root, defaults, 0x1234, 1, "power", {"dpi=800"}); },
                                         "not a device setting"));
        supervisor.Validate(edit_refused([&] { Profiles::AssignDevice(root, defaults, 0x1234, 1, "power", {"preScale=0"}); },
                                         "Pre-Scale must be above 0"));
        supervisor.Validate(Profiles::LoadDevicesFile(root).size() == 2);
        supervisor.Validate(Profiles::ProfileUsers(Profiles::LoadDevicesFile(root), "jump") ==
                            std::vector<std::string>{"046d:c539"});
        supervisor.Validate(edit_refused([&] { Profiles::RemoveProfileFile(root, "jump"); }, "046d:c539 uses jump"));
        Profiles::RemoveProfileFile(root, "power");
        supervisor.Validate(Profiles::ProfileNames(root) == std::vector<std::string>{"jump"});
        supervisor.Validate(Profiles::ForgetDevice(root, 0x046d, 0xc539).size() == 1 &&
                            edit_refused([&] { Profiles::ForgetDevice(root, 0x046d, 0xc539); }, "does not list"));
        assigned = Profiles::AssignDevice(root, defaults, 0x046d, 0x407f, "jump", {}, "59-e8-1a-79", "Logitech G502");
        supervisor.Validate(assigned.size() == 2 && assigned[1].uniq == "59-e8-1a-79" &&
                            assigned[1].name == "Logitech G502");
        assigned = Profiles::AssignDevice(root, defaults, 0x046d, 0xc08d, "jump", {"preScale=0.5"}, "59-e8-1a-79",
                                          "Logitech G502");
        supervisor.Validate(assigned.size() == 2 && assigned[1].product == 0xc08d && assigned[1].preScale == 0.5 &&
                            assigned[1].name == "Logitech G502");
        supervisor.Validate(Profiles::ForgetDevice(root, 0x046d, 0x407f, "59-e8-1a-79").size() == 1);
        std::filesystem::remove_all(root);

        supervisor.NextTest();
        const double resolution = 40, dpi = resolution * 25.4;
        Parameters flat;
        flat.accelMode = AccelMode_Current;
        flat.sens = 1;
        Profiles::TouchpadCurve unaccelerated = Profiles::SampleCurve(flat, resolution);
        bool proportional = unaccelerated.points.size() == Profiles::TouchpadCurvePoints && unaccelerated.step > 0;
        for (std::size_t i = 0; proportional && i < unaccelerated.points.size(); i++) {
            double speed = unaccelerated.step * static_cast<double>(i);
            proportional &= std::fabs(unaccelerated.points[i] - speed * 296.8 / dpi) <= 1e-9 * std::max(speed, 1.0);
        }
        supervisor.Validate(proportional);
        supervisor.Validate(std::fabs(unaccelerated.step * 63 * 1000 / dpi - Profiles::TouchpadCurveTopSpeed) < 1e-9);
        Parameters rising;
        rising.accelMode = AccelMode_Linear;
        rising.accel = 0.05f;
        rising.useSmoothing = false;
        rising.sens = 1;
        Profiles::TouchpadCurve accelerated = Profiles::SampleCurve(rising, resolution);
        bool gains = accelerated.points[0] == 0;
        for (std::size_t i = 2; gains && i < accelerated.points.size(); i++)
            gains &= accelerated.points[i] / static_cast<double>(i) > accelerated.points[i - 1] / static_cast<double>(i - 1);
        supervisor.Validate(gains);
        double counts = accelerated.step * 10 * 1000 / dpi;
        supervisor.Validate(std::fabs(accelerated.points[10] / (accelerated.step * 10 * 296.8 / dpi) - (1 + 0.05 * counts)) <
                            1e-5);
        Parameters capped = rising;
        capped.sens = 2;
        capped.outCap = 1.5f;
        Profiles::TouchpadCurve held = Profiles::SampleCurve(capped, resolution);
        supervisor.Validate(std::fabs(held.points[63] / (held.step * 63 * 296.8 / dpi) - 1.5) < 1e-6);
        std::string text = Profiles::TouchpadCurveText(unaccelerated);
        supervisor.Validate(text.rfind(DriverHelper::FormatDriverNumber(unaccelerated.step) + ":0,", 0) == 0 &&
                            std::count(text.begin(), text.end(), ',') == 63);
        Parameters directional = rising;
        directional.byComponent = true;
        directional.axisSnap = 10;
        supervisor.Validate(edit_refused([&] { Profiles::SampleCurve(directional, resolution); },
                                         "by-component curves, angle snapping"));
        supervisor.Validate(edit_refused([&] { Profiles::SampleCurve(rising, 0); }, "resolution is unknown"));
        std::istringstream recorded("05ac:0343 39\n046D:C539 12.5\n");
        std::map<std::string, double> resolutions = Profiles::ReadTouchpadResolutions(recorded);
        supervisor.Validate(resolutions.size() == 2 && resolutions.at("05ac:0343") == 39 && resolutions.at("046d:c539") == 12.5);
        std::istringstream broken("05ac 39\n");
        supervisor.Validate(edit_refused([&] { Profiles::ReadTouchpadResolutions(broken); }, "vendor:product"));
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during profile files\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestRawAccelSetup() {
    TestSupervisor supervisor{"Raw Accel Setup"};

    auto refusal = [](const std::function<void()> &action) {
        try {
            action();
        } catch (const Profiles::Refused &refused) {
            return std::string(refused.what());
        }
        return std::string();
    };

    try {
        supervisor.NextTest();
        uint16_t vendor = 0, product = 0;
        Profiles::ParseWindowsId("HID\\VID_046D&PID_C539&MI_01&Col01", vendor, product);
        supervisor.Validate(vendor == 0x046d && product == 0xc539);
        Profiles::ParseWindowsId("HID\\{00001124-0000-1000-8000-00805f9b34fb}_VID&0002046d_PID&b016&Col01", vendor, product);
        supervisor.Validate(vendor == 0x046d && product == 0xb016);
        supervisor.Validate(!refusal([&] { Profiles::ParseWindowsId("USB\\ROOT_HUB30", vendor, product); }).empty());

        std::ifstream file(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        RawAccel::Settings original = RawAccel::Read(file);
        RawAccel::Profile jump = original.profiles.at(0);
        jump.name = "jump";
        jump.x.mode = RawAccel::Mode::Jump;
        jump.x.gain = true;
        jump.x.smooth = 0.5;
        jump.x.cap = {12, 2};
        RawAccel::Profile classic = original.profiles.at(0);
        classic.name = "classic.v2";
        classic.x.mode = RawAccel::Mode::Classic;
        classic.x.gain = false;
        classic.x.acceleration = 0.02;
        classic.x.exponentClassic = 2;
        classic.x.cap = {0, 0.7};
        original.profiles.push_back(jump);
        original.profiles.push_back(classic);
        RawAccel::Device second_interface = original.devices.at(0);
        second_interface.id = "HID\\VID_046D&PID_C539&MI_02&Col01";
        RawAccel::Device bluetooth = original.devices.at(0);
        bluetooth.id = "HID\\{00001124-0000-1000-8000-00805f9b34fb}_VID&0002046d_PID&b016&Col01";
        bluetooth.profile = "jump";
        bluetooth.config.dpi = 1600;
        bluetooth.config.pollTimeLock = true;
        RawAccel::Device switched_off = original.devices.at(0);
        switched_off.id = "HID\\VID_045E&PID_0040";
        switched_off.config.disable = true;
        RawAccel::Device unnamed = original.devices.at(0);
        unnamed.id = "HID\\VID_1532&PID_0084&MI_00";
        unnamed.profile = "";
        unnamed.config.dpi = 400;
        original.devices.push_back(second_interface);
        original.devices.push_back(bluetooth);
        original.devices.push_back(switched_off);
        original.devices.push_back(unnamed);

        supervisor.NextTest();
        Profiles::Setup setup = Profiles::FromRawAccel(original);
        supervisor.Validate(setup.profiles.size() == 3 && setup.profiles[0].first == "default" &&
                            setup.profiles[1].first == "jump" && setup.profiles[2].first == "classic.v2");
        supervisor.Validate(setup.devices.size() == 4);
        const Profiles::DeviceLine &g502 = setup.devices.at(0);
        supervisor.Validate(g502.vendor == 0x046d && g502.product == 0xc539 && g502.profile == "default" &&
                            g502.preScale == 1.25 && g502.minTime == 1 && !g502.fixedTime &&
                            g502.windowsId == original.devices[0].id + "," + second_interface.id);
        const Profiles::DeviceLine &wireless = setup.devices.at(1);
        supervisor.Validate(wireless.product == 0xb016 && wireless.profile == "jump" && wireless.preScale == 0.625 &&
                            wireless.fixedTime && wireless.minTime == 1);
        supervisor.Validate(setup.devices.at(2).disabled() && setup.devices.at(3).profile == "default" &&
                            setup.devices.at(3).preScale == 2.5);
        Parameters expected_defaults = RawAccel::ToParameters(original.profiles[0], original.defaultDeviceConfig);
        supervisor.Validate(Profiles::WriteProfile(setup.defaults) == Profiles::WriteProfile(expected_defaults) &&
                            setup.defaults.preScale == expected_defaults.preScale);

        supervisor.NextTest();
        RawAccel::Settings spaced = original;
        spaced.profiles[2].name = "My Profile";
        supervisor.Validate(refusal([&] { Profiles::FromRawAccel(spaced); }).find("rename it") != std::string::npos);
        RawAccel::Settings dangling = original;
        dangling.devices[2].profile = "missing";
        supervisor.Validate(refusal([&] { Profiles::FromRawAccel(dangling); }).find("does not hold") != std::string::npos);
        RawAccel::Settings clashing = original;
        clashing.devices[1].profile = "jump";
        supervisor.Validate(refusal([&] { Profiles::FromRawAccel(clashing); }).find("different settings") != std::string::npos);

        supervisor.NextTest();
        std::vector<std::string> skipped;
        RawAccel::Settings exported = Profiles::ToRawAccel(setup, skipped);
        supervisor.Validate(skipped.empty() && exported.profiles.size() == 3);
        supervisor.Validate(exported.profiles[0].name == original.profiles[0].name &&
                            exported.profiles[1].name == "classic.v2" && exported.profiles[2].name == "jump");
        for (const RawAccel::Profile &before : original.profiles) {
            auto after = std::find_if(exported.profiles.begin(), exported.profiles.end(),
                                      [&](const RawAccel::Profile &profile) { return profile.name == before.name; });
            supervisor.Validate(after != exported.profiles.end() &&
                                VectorsMatch(RawAccel::ToParameters(before, original.defaultDeviceConfig), *after,
                                             exported.defaultDeviceConfig, 1e-6));
        }
        supervisor.Validate(exported.devices.size() == original.devices.size());
        for (const RawAccel::Device &before : original.devices) {
            auto after = std::find_if(exported.devices.begin(), exported.devices.end(),
                                      [&](const RawAccel::Device &device) { return device.id == before.id; });
            bool same = after != exported.devices.end() && after->config.disable == before.config.disable;
            if (same && !before.config.disable) {
                std::string profile = before.profile.empty() ? original.profiles[0].name : before.profile;
                Parameters was = RawAccel::ToParameters(original.profiles[0], before.config);
                Parameters is = RawAccel::ToParameters(exported.profiles[0], after->config);
                same = after->profile == profile && was.preScale == is.preScale && was.minTime == is.minTime &&
                       was.maxTime == is.maxTime && was.fixedTime == is.fixedTime;
            }
            supervisor.Validate(same);
        }
        Profiles::Setup local = setup;
        local.devices[3].windowsId.clear();
        std::vector<std::string> local_skipped;
        supervisor.Validate(Profiles::ToRawAccel(local, local_skipped).devices.size() == original.devices.size() - 1 &&
                            local_skipped.size() == 1 && local_skipped[0].find("1532:0084") != std::string::npos);

        supervisor.NextTest();
        std::filesystem::path etc = SCRATCH_DIR;
        std::filesystem::remove_all(etc);
        Profiles::WriteSetup(etc, setup);
        std::vector<std::string> reread_skipped;
        Profiles::Setup reread = Profiles::ReadSetup(etc);
        supervisor.Validate(RawAccel::Write(Profiles::ToRawAccel(reread, reread_skipped)) == RawAccel::Write(exported));
        supervisor.Validate(refusal([&] { Profiles::WriteSetup(etc, setup); }).find("already exists") != std::string::npos);
        supervisor.Validate(Profiles::CheckSetup(etc).empty());
        std::ofstream(etc / "yeetmouse" / "devices.conf", std::ios::app)
            << "1234:5678 missing preScale=1 minTime=0 maxTime=100 fixedTime=0\n";
        std::ofstream(etc / "yeetmouse" / "profiles" / "broken.conf") << "sens=abc\naccelMode=AccelMode_Linear\n";
        std::ofstream(etc / "yeetmouse" / "profiles" / "stalled.conf") << "accelMode=AccelMode_Jump\nmidpoint=0\n";
        std::vector<std::string> problems = Profiles::CheckSetup(etc);
        auto names = [&](const std::string &text) {
            return std::any_of(problems.begin(), problems.end(),
                               [&](const std::string &problem) { return problem.find(text) != std::string::npos; });
        };
        supervisor.Validate(problems.size() == 3 && names("\"missing\"") && names("broken") &&
                            names("\"stalled\" is refused: "));
        std::ofstream(etc / "yeetmouse" / "devices.conf", std::ios::app) << "not-an-id power\n";
        problems = Profiles::CheckSetup(etc);
        supervisor.Validate(problems.size() == 3 && names("not-an-id") && names("broken") && names("stalled"));
        std::ofstream(etc / "yeetmouse" / "default.conf") << "accelMode=AccelMode_Linear\naccel=0\n";
        problems = Profiles::CheckSetup(etc);
        supervisor.Validate(problems.size() == 4 && names("default.conf is refused: Linear needs an Acceleration above 0"));
        std::filesystem::remove_all(etc);
        problems = Profiles::CheckSetup(etc);
        supervisor.Validate(problems.size() == 1 && names("cannot open"));

        supervisor.NextTest();
        std::filesystem::path root = SCRATCH_DIR;
        std::filesystem::remove_all(root);
        Profiles::SaveProfile(root, "mine", setup.defaults);
        Profiles::AssignDevice(root, setup.defaults, 0x05ac, 0x0265, "mine", {});
        Profiles::MergeSetup(root, setup);
        supervisor.Validate(Profiles::ProfileNames(root) == std::vector<std::string>{"classic.v2", "default", "jump", "mine"});
        std::vector<Profiles::DeviceLine> merged = Profiles::LoadDevicesFile(root);
        supervisor.Validate(merged.size() == 5 && merged[0].vendor == 0x05ac && merged[1].windowsId == setup.devices[0].windowsId);
        supervisor.Validate(refusal([&] { Profiles::MergeSetup(root, setup); }).find("already exists") != std::string::npos);
        std::filesystem::remove(root / "profiles" / "jump.conf");
        std::filesystem::remove(root / "profiles" / "default.conf");
        std::filesystem::remove(root / "profiles" / "classic.v2.conf");
        supervisor.Validate(refusal([&] { Profiles::MergeSetup(root, setup); }).find("already in devices.conf") !=
                            std::string::npos);
        supervisor.Validate(Profiles::ProfileNames(root) == std::vector<std::string>{"mine"});

        Profiles::Setup stalled = setup;
        stalled.devices.clear();
        stalled.profiles = {{"stalled", setup.defaults}};
        stalled.profiles[0].second.accelMode = AccelMode_Jump;
        stalled.profiles[0].second.midpoint = 0;
        supervisor.Validate(refusal([&] { Profiles::MergeSetup(root, stalled); }).find("Jump needs a Midpoint above 0") !=
                                std::string::npos &&
                            Profiles::ProfileNames(root) == std::vector<std::string>{"mine"});
        std::ofstream(root / "profiles" / "stalled.conf") << "accelMode=AccelMode_Jump\nmidpoint=0\n";
        std::size_t listed = Profiles::LoadDevicesFile(root).size();
        supervisor.Validate(refusal([&] { Profiles::AssignDevice(root, setup.defaults, 0x1234, 0x5678, "stalled", {}); })
                                    .find("Jump needs a Midpoint above 0") != std::string::npos &&
                            Profiles::LoadDevicesFile(root).size() == listed);
        std::filesystem::remove_all(root);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during Raw Accel setup\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestConfigFiles() {
    TestSupervisor supervisor{"Config Files"};

    auto import = [](std::istream &stream) {
        static char lut_data[MAX_LUT_TEXT_LEN];
        bool is_config_h = false;
        return ConfigHelper::ImportAny(stream, lut_data, is_config_h);
    };

    try {
        supervisor.NextTest();
        std::ifstream sample(FIXTURES_DIR "/../../install_files/yeetmouse.conf.sample");
        auto shipped = import(sample);
        supervisor.Validate(shipped && shipped->accelMode == AccelMode_Linear && shipped->accel == 0.1f &&
                            shipped->maxTime == 100 && shipped->yCurve.lutSize == 0 && shipped->lutSize == 0);

        supervisor.NextTest();
        std::string oversized;
        for (int i = 1; i <= 300; i++)
            oversized += std::to_string(i) + ",1;";
        for (const char *key : {"LUT_size", "LUT_size_y"}) {
            std::stringstream declared(std::string("accelMode=AccelMode_Lut\n") + key + "=1000\nLUT_data=" + oversized +
                                       "\nLUT_data_y=" + oversized + "\n");
            supervisor.Validate(!import(declared));
        }
        static double wide_x[MAX_LUT_ARRAY_SIZE], wide_y[MAX_LUT_ARRAY_SIZE];
        std::vector<char> wide(oversized.begin(), oversized.end());
        wide.push_back('\0');
        supervisor.Validate(DriverHelper::ParseUserLutData(wide.data(), wide_x, wide_y, 1000) == 0);

        supervisor.NextTest();
        Parameters written;
        written.accelMode = AccelMode_Lut;
        written.lutVelocity = true;
        written.lutSize = 3;
        written.byComponent = true;
        written.yCurve.accelMode = AccelMode_Lut;
        written.yCurve.lutSize = 3;
        const double speeds[] = {1, 5, 20}, scales[] = {1, 1.5, 2.5};
        for (int i = 0; i < 3; i++) {
            written.lutDataX[i] = written.yCurve.lutDataX[i] = speeds[i];
            written.lutDataY[i] = speeds[i] * scales[i];
            written.yCurve.lutDataY[i] = scales[i];
        }
        written.axisSnap = 15;
        written.inputSmoothHalfLife = 0.5f;
        written.ratioLR = 0.8f;
        written.minTime = 0.125f;
        written.clockOnAnyReport = true;
        std::istringstream text(ConfigHelper::ExportPlainText(written, false));
        auto read = import(text);
        bool tables = read && read->lutSize == 3 && read->yCurve.lutSize == 3;
        for (int i = 0; tables && i < 3; i++) {
            tables &= read->lutDataX[i] == speeds[i] && read->lutDataY[i] == speeds[i] * scales[i];
            tables &= read->yCurve.lutDataX[i] == speeds[i] && read->yCurve.lutDataY[i] == scales[i];
        }
        supervisor.Validate(tables);
        supervisor.Validate(read && read->byComponent && read->lutVelocity && read->yCurve.accelMode == AccelMode_Lut &&
                            read->axisSnap == 15 && read->inputSmoothHalfLife == 0.5f && read->ratioLR == 0.8f &&
                            read->minTime == 0.125f && read->clockOnAnyReport && !read->truncateCarry);

        supervisor.NextTest();
        std::filesystem::path bin = std::filesystem::path(SCRATCH_DIR) / "bin";
        std::filesystem::remove_all(SCRATCH_DIR);
        std::filesystem::create_directories(bin);
        const char *saved_path = std::getenv("PATH");
        std::string original_path = saved_path ? saved_path : "";
        auto fake_zenity = [&](const std::string &script) {
            std::ofstream(bin / "zenity") << "#!/bin/sh\n" << script << "\n";
            std::filesystem::permissions(bin / "zenity", std::filesystem::perms::owner_all);
        };
        setenv("PATH", (bin.string() + ":" + original_path).c_str(), 1);
        fake_zenity("for a in \"$@\"; do case \"$a\" in --save) echo /chosen/to-save.conf; exit 0;; esac; done\n"
                    "echo \"/chosen/with \\\"quotes\\\" and spaces.conf\"");
        supervisor.Validate(ConfigHelper::ChooseFile("Pick", false) == std::string("/chosen/with \"quotes\" and spaces.conf"));
        supervisor.Validate(ConfigHelper::ChooseFile("Pick", true) == std::string("/chosen/to-save.conf"));
        fake_zenity("echo /cancelled.conf; exit 1");
        supervisor.Validate(!ConfigHelper::ChooseFile("Pick", false));
        setenv("PATH", bin.string().c_str(), 1);
        std::filesystem::remove(bin / "zenity");
        supervisor.Validate(!ConfigHelper::ChooseFile("Pick", false));
        setenv("PATH", original_path.c_str(), 1);
        std::filesystem::remove_all(SCRATCH_DIR);

        supervisor.NextTest();
        supervisor.Validate(DriverHelper::RunProgram({"sh", "-c", "exit 3"}) == 3);
        supervisor.Validate(DriverHelper::RunProgram({"true"}) == 0);
        supervisor.Validate(DriverHelper::RunProgram({"/nonexistent/program"}) != 0);
        supervisor.Validate(DriverHelper::RunProgram({}) == -1);

        supervisor.NextTest();
        {
            CustomCurve two;
            two.points = {{5, 1}, {50, 2}};
            two.control_points = {{ImVec2{40, 1}, ImVec2{20, 2}}, {ImVec2{0, 0}, ImVec2{0, 0}}};
            two.SmoothBezier();
            supervisor.Validate(two.control_points.size() == 1);

            CustomCurve empty_curve;
            empty_curve.points.clear();
            empty_curve.control_points.clear();
            double lx[YEETMOUSE_LUT_POINTS] = {}, ly[YEETMOUSE_LUT_POINTS] = {};
            supervisor.Validate(empty_curve.ExportCurveToLUT(lx, ly) == 0);

            Parameters single_lut;
            single_lut.accelMode = AccelMode_Lut;
            single_lut.sens = 1.5f;
            single_lut.preScale = 1.0f;
            single_lut.lutSize = 1;
            single_lut.lutDataX[0] = 5.0;
            single_lut.lutDataY[0] = 2.0;
            CachedFunction single_fn(0.2f, &single_lut);
            supervisor.Validate(std::fabs(single_fn.EvalFuncAt(10.0f) - 3.0f) < 1e-4f);

            char local_lut[MAX_LUT_TEXT_LEN] = {};
            bool hdr = false;
            std::istringstream cfg("#define SENSITIVITY 1.25\n\nbare_line_no_eq\n");
            auto parsed_cfg = ConfigHelper::ImportAny(cfg, local_lut, hdr);
            supervisor.Validate(hdr);
            std::istringstream plain("\n\nsens=1.5\nnoequals\n");
            bool plain_hdr = false;
            auto parsed_plain = ConfigHelper::ImportAny(plain, local_lut, plain_hdr);
            supervisor.Validate(parsed_plain && std::fabs(parsed_plain->sens - 1.5f) < 1e-4f);
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during config files\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

void Tests::TestSupervisor::Validate(bool res) {
    if (result && !res) // Prints only on the first occurrence
        printf(RED "Test failed!\n" RESET);

    result &= res;
}

void Tests::TestSupervisor::NextTest() {
    TestPass();

    _result &= result;
    result = true;

    printf("Running test #%d for %s\n", test_idx, test_name);

    test_idx++;

    start_time = std::chrono::steady_clock::now();
}

Tests::TestSupervisor::~TestSupervisor() {
    TestPass();
    printf("\n");
}

void Tests::TestSupervisor::TestPass() {
    auto end_time = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time);
    auto seconds = duration.count() / 1000000;
    auto millis = duration.count() / 1000;

    if (test_idx > 1) {
        printf("Test #%d: %s (%lds %ldms %ld\xC2\xB5s)\n" RESET, test_idx - 1, result ? GREEN "Passed" : RED "Failed",
               seconds, millis, duration.count() % 1000);
    }
}

bool Tests::IsAccelValueGood(FP_LONG value) {
    if (value >= FP64_FromInt(100000) || value < 0)
        return false;

    return true;
}

bool Tests::IsCloseEnough(FP_LONG value1, float value2, float tolerance) {
    return std::abs(FP64_ToFloat(value1) - value2) < tolerance;
}

bool Tests::IsCloseEnoughRelative(FP_LONG value1, float value2, float tolerance) {
    return std::abs(FP64_ToFloat(value1) - value2) / std::abs(value2) < tolerance;
}

float Tests::lerp(float a, float b, float t) {
    return a + t * (b - a);
}

bool Tests::TestDriverStatus() {
    TestSupervisor supervisor{"Driver Status"};

    auto read = [](const std::string &text) {
        std::istringstream stream(text);
        return Profiles::ReadStatus(stream);
    };
    auto refused = [&](const std::string &text) {
        try {
            read(text);
            return false;
        } catch (const Profiles::Refused &) {
            return true;
        }
    };
    const std::string head = "version 1\ngeneration 1\n"
                             "default digest=1 pre_scale=1 min_time=0 max_time=1 fixed_time=0\n";
    const std::string g502_line = "device 046d:c539 profile=power pre_scale=4294967296 min_time=268435456 "
                                  "max_time=429496729600 fixed_time=0\n";

    try {
        supervisor.NextTest();
        Profiles::LiveStatus status = read(
            "version 1\n"
            "generation 42\n"
            "default digest=00000000000000ff pre_scale=5368709120 min_time=0 max_time=429496729600 fixed_time=1\n"
            "default refused reason=LpNorm must be at least 1, the domain weights above 0\n"
            "profile power digest=0123456789abcdef\n" + g502_line +
            "device 045e:0040 disabled\n"
            "claim profile=power\n"
            "mouse 046d:407f receiver=046d:c539 line=046d:c539 profile=power claimed name=Logitech G502\n"
            "mouse 1234:5678 default name=two\\012lines \\134 slash\n");
        supervisor.Validate(status.generation == 42 && status.defaultDigest == 0xff &&
                            status.preScale == 5368709120ll && status.maxTime == 429496729600ll && status.fixedTime);
        supervisor.Validate(status.defaultRefused == std::string("LpNorm must be at least 1, the domain weights above 0"));
        supervisor.Validate(status.profiles.size() == 1 && status.profiles.at("power") == 0x0123456789abcdefull);
        supervisor.Validate(status.devices.size() == 2 && status.devices[0].profile == "power" &&
                            status.devices[0].minTime == 268435456 && status.devices[1].disabled &&
                            status.devices[1].vendor == 0x045e);
        supervisor.Validate(status.claims == std::vector<std::string>{"power"});
        supervisor.Validate(status.mice.size() == 2 &&
                            status.mice[0].receiver == std::pair<uint16_t, uint16_t>{0x046d, 0xc539} &&
                            status.mice[0].line == status.mice[0].receiver && status.mice[0].claimed &&
                            status.mice[0].profile == "power" && status.mice[0].name == "Logitech G502");
        supervisor.Validate(status.mice[1].profile.empty() && !status.mice[1].disabled && !status.mice[1].receiver &&
                            !status.mice[1].line && status.mice[1].name == "two\nlines \\ slash");

        supervisor.NextTest();
        supervisor.Validate(!refused(head) && !read(head).defaultRefused);
        for (const std::string &bad : {std::string("version 2\ngeneration 1\ndefault digest=1 pre_scale=1 min_time=0 "
                                                   "max_time=1 fixed_time=0\n"),
                                       std::string("generation 1\n"), std::string("version 1\ngeneration 1\n"),
                                       head + "mouse 046d:c08b name=x\n",
                                       head + "mouse 046d:c08b default disabled name=x\n",
                                       head + "profile power digest=xyz\n",
                                       head + "device 046d:c08b profile=power\n",
                                       head + "device 46d:c08b disabled\n",
                                       head + "surprise\n"})
            supervisor.Validate(refused(bad));

        supervisor.NextTest();
        Parameters params;
        std::optional<uint64_t> digest = Profiles::ProfileDigest(params, "default");
        __s64 pre_scale = 0, min_time = 0, max_time = 0;
        supervisor.Validate(digest && DriverHelper::FixedPoint(params.preScale, pre_scale) &&
                            DriverHelper::FixedPoint(params.minTime, min_time) &&
                            DriverHelper::FixedPoint(params.maxTime, max_time));
        Profiles::LiveStatus live = read(head);
        live.defaultDigest = digest.value_or(0);
        live.preScale = pre_scale;
        live.minTime = min_time;
        live.maxTime = max_time;
        live.fixedTime = params.fixedTime;
        supervisor.Validate(Profiles::DefaultIsLive(live, params));
        Parameters scaled = params;
        scaled.preScale *= 2;
        supervisor.Validate(!Profiles::DefaultIsLive(live, scaled));
        Parameters curved = params;
        curved.sens += 0.5f;
        supervisor.Validate(!Profiles::DefaultIsLive(live, curved));
        live.defaultRefused = "refused";
        supervisor.Validate(!Profiles::DefaultIsLive(live, params));

        supervisor.NextTest();
        Profiles::LiveStatus devices = read(head + g502_line);
        Profiles::DeviceLine line;
        line.vendor = 0x046d;
        line.product = 0xc539;
        line.profile = "power";
        line.preScale = 1;
        line.minTime = 0.0625;
        line.maxTime = 100;
        supervisor.Validate(Profiles::DeviceIsLive(devices, line));
        Profiles::DeviceLine changed = line;
        changed.minTime = 0.125;
        supervisor.Validate(!Profiles::DeviceIsLive(devices, changed));
        changed = line;
        changed.profile = "jump";
        supervisor.Validate(!Profiles::DeviceIsLive(devices, changed));
        changed = line;
        changed.product = 0x1234;
        supervisor.Validate(!Profiles::DeviceIsLive(devices, changed));
        changed = line;
        changed.profile = Profiles::Disabled;
        supervisor.Validate(!Profiles::DeviceIsLive(devices, changed));
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during the driver status\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestSetupWrites() {
    TestSupervisor supervisor{"Setup Writes"};
    namespace fs = std::filesystem;

    try {
        supervisor.NextTest();
        const std::string text = "046d:c539 power preScale=1 minTime=0 maxTime=100 fixedTime=0\n"
                                 "zzzz:0000 power\n"
                                 "1532:0084 jump preScale=1\n"
                                 "045e:0040 disabled\n"
                                 "046d:c539 jump preScale=1 minTime=0 maxTime=100 fixedTime=0\n";
        std::istringstream mixed(text);
        std::vector<std::string> problems;
        std::vector<Profiles::DeviceLine> lines = Profiles::ReadDevices(mixed, problems);
        supervisor.Validate(lines.size() == 2 && lines[0].profile == "power" && lines[1].disabled() &&
                            problems.size() == 3 && problems[0].find("line 2") != std::string::npos &&
                            problems[1].find("line 3") != std::string::npos &&
                            problems[2].find("line 5") != std::string::npos);
        std::istringstream strict(text);
        bool threw = false;
        try {
            Profiles::ReadDevices(strict);
        } catch (const Profiles::Refused &refused) {
            threw = std::string(refused.what()).find("line 2") != std::string::npos;
        }
        supervisor.Validate(threw);

        supervisor.NextTest();
        std::vector<Profiles::DeviceLine> wanted = lines;
        Profiles::DeviceLine jump = lines[0];
        jump.product = 0x0084;
        jump.profile = "jump";
        Profiles::DeviceLine flat = lines[0];
        flat.product = 0x0001;
        flat.preScale = 0;
        wanted.push_back(jump);
        wanted.push_back(flat);
        problems.clear();
        std::vector<Profiles::DeviceLine> usable = Profiles::LoadableLines(wanted, {"power"}, problems);
        supervisor.Validate(usable.size() == 2 && usable[0].product == 0xc539 && usable[1].disabled() &&
                            problems.size() == 2 && problems[0].find("046d:0084") == 0 &&
                            problems[1].find("Pre-Scale") != std::string::npos);
        std::vector<Profiles::DeviceLine> many;
        for (int i = 0; i <= YEETMOUSE_MAX_DEVICES; i++) {
            Profiles::DeviceLine line = lines[0];
            line.product = static_cast<uint16_t>(i);
            many.push_back(line);
        }
        problems.clear();
        supervisor.Validate(Profiles::LoadableLines(many, {"power"}, problems).size() == YEETMOUSE_MAX_DEVICES &&
                            problems.size() == 1);

        supervisor.NextTest();
        fs::path root = fs::path(SCRATCH_DIR) / "writes";
        fs::remove_all(root);
        fs::create_directories(root);
        Profiles::SaveFile(root / "a.conf", "one\n");
        Profiles::SaveFile(root / "a.conf", "two\n");
        std::ifstream saved(root / "a.conf");
        std::string content((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
        struct stat info{};
        supervisor.Validate(content == "two\n" && stat((root / "a.conf").c_str(), &info) == 0 &&
                            (info.st_mode & 0777) == 0664 &&
                            std::distance(fs::directory_iterator(root), fs::directory_iterator()) == 1);
        threw = false;
        try {
            Profiles::SaveFile(root / "missing" / "a.conf", "x");
        } catch (const Profiles::Refused &) {
            threw = true;
        }
        supervisor.Validate(threw);

        supervisor.NextTest();
        int other = open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        {
            Profiles::SetupLock lock(root);
            supervisor.Validate(other >= 0 && flock(other, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK);
        }
        supervisor.Validate(flock(other, LOCK_EX | LOCK_NB) == 0);
        close(other);
        threw = false;
        try {
            Profiles::SetupLock missing(root / "missing");
        } catch (const Profiles::Refused &) {
            threw = true;
        }
        supervisor.Validate(threw);

        supervisor.NextTest();
        fs::path etc = fs::path(SCRATCH_DIR) / "etc", seed = fs::path(SCRATCH_DIR) / "seed";
        auto contents = [](const fs::path &path) {
            std::ifstream stream(path);
            return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        };
        auto setup_refused = [&](const std::optional<fs::path> &from) {
            try {
                Profiles::SetupEtc(etc, from);
                return false;
            } catch (const Profiles::Refused &) {
                return true;
            }
        };
        fs::remove_all(etc);
        fs::remove_all(seed);
        fs::create_directories(seed / "profiles");
        std::ofstream(seed / "default.conf") << "sens=0.5\n";
        std::ofstream(seed / "devices.conf") << "045e:0040 disabled\n";
        std::ofstream(seed / "profiles" / "jump.conf") << "sens=2\n";
        std::ofstream(seed / "profiles" / "power.conf") << "sens=3\n";
        fs::create_directories(etc);
        supervisor.Validate(setup_refused(seed));
        fs::create_directories(etc / "yeetmouse" / "profiles");
        std::ofstream(etc / "yeetmouse.conf") << "sens=0.25\n";
        std::ofstream(etc / "yeetmouse" / "profiles" / "jump.conf") << "sens=9\n";
        Profiles::SetupEtc(etc, seed);
        supervisor.Validate(fs::is_symlink(etc / "yeetmouse.conf") &&
                            fs::read_symlink(etc / "yeetmouse.conf") == fs::path("yeetmouse") / "default.conf" &&
                            contents(etc / "yeetmouse.conf") == "sens=0.25\n" &&
                            contents(etc / "yeetmouse" / "profiles" / "jump.conf") == "sens=9\n" &&
                            contents(etc / "yeetmouse" / "profiles" / "power.conf") == "sens=3\n" &&
                            contents(etc / "yeetmouse" / "devices.conf") == "045e:0040 disabled\n");
        Profiles::SetupEtc(etc, seed);
        supervisor.Validate(contents(etc / "yeetmouse" / "default.conf") == "sens=0.25\n");

        fs::remove(etc / "yeetmouse.conf");
        std::ofstream(etc / "yeetmouse.conf") << "sens=0.75\n";
        supervisor.Validate(setup_refused(std::nullopt) && !fs::is_symlink(etc / "yeetmouse.conf") &&
                            contents(etc / "yeetmouse.conf") == "sens=0.75\n" &&
                            contents(etc / "yeetmouse" / "default.conf") == "sens=0.25\n");
        fs::remove(etc / "yeetmouse.conf");
        fs::create_symlink("elsewhere.conf", etc / "yeetmouse.conf");
        supervisor.Validate(setup_refused(std::nullopt) && fs::read_symlink(etc / "yeetmouse.conf") == "elsewhere.conf");
        fs::remove(etc / "yeetmouse.conf");
        fs::remove(etc / "yeetmouse" / "default.conf");
        Profiles::SetupEtc(etc, seed);
        supervisor.Validate(contents(etc / "yeetmouse.conf") == "sens=0.5\n");
        fs::remove_all(etc);
        fs::remove_all(seed);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during setup writes\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestPacketPath() {
    TestSupervisor supervisor{"Packet Path"};

    static accel_profile plain, general;
    static accel_device device;
    auto curve = [](accel_profile &p, int mode, bool exact) {
        p = {};
        p.x.mode = static_cast<char>(mode);
        p.x.use_smoothing = mode == AccelMode_Synchronous;
        p.x.acceleration = FP64_FromDouble(mode == AccelMode_Synchronous ? 1.6 : 0.05);
        p.x.exponent = FP64_FromDouble(1.5);
        p.x.midpoint = FP64_FromDouble(mode == AccelMode_Synchronous ? 0.5 : 1.6);
        p.x.motivity = FP64_FromDouble(2);
        p.sensitivity = FP64_FromDouble(0.7);
        p.ratio_yx = FP64_FromDouble(1.3);
        p.output_cap = FP64_FromDouble(4);
        p.input_cap = FP64_FromDouble(90);
        p.offset = FP64_FromDouble(0.5);
        p.rotation_angle = FP64_FromDouble(0.3);
        p.angle_snap_threshold = FP64_FromDouble(0.2);
        p.lp_norm = FP64_FromInt(2);
        p.domain_x = p.domain_y = p.range_x = p.range_y = p.ratio_lr = p.ratio_ud = FP64_1;
        p.exact_math = exact;
        return update_profile_constants(&p) == nullptr;
    };

    try {
        supervisor.NextTest();
        device = {};
        device.pre_scale = FP64_FromDouble(0.8);
        device.max_time = FP64_100;
        std::mt19937 rng(20261009);
        std::uniform_int_distribution<int> counts(-120, 120);
        std::uniform_real_distribution<double> times(0.125, 5);
        for (int mode = AccelMode_Current; mode <= AccelMode_Jump; mode++)
            for (bool exact : {false, true}) {
                bool built = curve(plain, mode, exact) && curve(general, mode, exact);
                general.plain = 0;
                accel_state plain_state{}, general_state{};
                bool same = built && plain.plain;
                for (int i = 0; same && i < 5000; i++) {
                    FP_LONG px = FP64_FromInt(counts(rng)), py = FP64_FromInt(counts(rng)), gx = px, gy = py;
                    FP_LONG ms = FP64_FromDouble(times(rng));
                    accel_packet(&plain, &device, &plain_state, &px, &py, ms);
                    accel_packet(&general, &device, &general_state, &gx, &gy, ms);
                    same = px == gx && py == gy;
                }
                supervisor.Validate(same);
            }
        curve(plain, AccelMode_Linear, false);
        plain.lp_norm = FP64_FromInt(3);
        update_profile_constants(&plain);
        supervisor.Validate(!plain.plain);
        curve(plain, AccelMode_Linear, false);
        plain.by_component = 1;
        update_profile_constants(&plain);
        supervisor.Validate(!plain.plain);

        supervisor.NextTest();
        double fast_error = 0, exact_error = 0;
        for (bool exact : {false, true}) {
            curve(plain, AccelMode_Power, exact);
            plain.x.acceleration = FP64_FromDouble(1.25);
            plain.x.exponent = FP64_FromDouble(0.37);
            plain.x.midpoint = 0;
            update_profile_constants(&plain);
            double worst = 0;
            for (double speed = 0.05; speed < 200; speed *= 1.013) {
                double truth = std::pow(speed * 1.25, 0.37);
                double got = static_cast<double>(accel_power(&plain.x, FP64_FromDouble(speed))) / 4294967296.0;
                worst = std::max(worst, std::fabs(got - truth) / truth);
            }
            (exact ? exact_error : fast_error) = worst;
        }
        supervisor.Validate(exact_error < 1e-6 && exact_error < fast_error / 4);

        supervisor.NextTest();
        static accel_profile table_curve;
        table_curve = {};
        table_curve.by_component = 1;
        table_curve.offset = FP64_1;
        table_curve.sensitivity = table_curve.ratio_yx = FP64_1;
        table_curve.lp_norm = FP64_FromInt(2);
        table_curve.domain_x = table_curve.domain_y = table_curve.range_x = table_curve.range_y = FP64_1;
        table_curve.ratio_lr = table_curve.ratio_ud = FP64_1;
        for (accel_curve *c : {&table_curve.x, &table_curve.y}) {
            c->mode = AccelMode_Lut;
            c->lut_size = 2;
            c->lut_x[0] = FP64_FromInt(1);
            c->lut_y[0] = FP64_FromDouble(0.5);
            c->lut_x[1] = FP64_FromInt(50);
            c->lut_y[1] = FP64_FromInt(2);
        }
        supervisor.Validate(update_profile_constants(&table_curve) == nullptr);
        device = {};
        device.pre_scale = FP64_1;
        device.max_time = FP64_100;
        accel_state table_state{};
        FP_LONG slow_x = FP64_1, slow_y = -FP64_1;
        accel_packet(&table_curve, &device, &table_state, &slow_x, &slow_y, FP64_1);
        supervisor.Validate(slow_x == FP64_FromDouble(0.5) && slow_y == -FP64_FromDouble(0.5));
        FP_LONG still_x = 0, still_y = 0;
        accel_packet(&table_curve, &device, &table_state, &still_x, &still_y, FP64_1);
        supervisor.Validate(still_x == 0 && still_y == 0);

        supervisor.NextTest();
        static profile_table table;
        static accel_mouse mouse;
        static accel_profile fast_curve, slow_curve;
        curve(fast_curve, AccelMode_Current, false);
        curve(slow_curve, AccelMode_Current, false);
        fast_curve.sensitivity = FP64_FromInt(2);
        slow_curve.sensitivity = FP64_FromDouble(0.5);
        fast_curve.offset = slow_curve.offset = 0;
        fast_curve.rotation_angle = slow_curve.rotation_angle = 0;
        fast_curve.angle_snap_threshold = slow_curve.angle_snap_threshold = 0;
        fast_curve.output_cap = slow_curve.output_cap = 0;
        fast_curve.ratio_yx = slow_curve.ratio_yx = FP64_1;
        update_profile_constants(&fast_curve);
        update_profile_constants(&slow_curve);
        table = {};
        table.generation = 1;
        table.default_profile = &slow_curve;
        table.default_device.pre_scale = FP64_1;
        table.default_device.max_time = FP64_100;
        table.profiles[0].profile = &fast_curve;
        std::strcpy(table.profiles[0].name, "fast");
        mouse = {};
        mouse.path = {0x046d, 0xc08b, false, 0, 0, ""};
        auto move = [&](long long now) {
            int x = 10, y = 0;
            accel_mouse_packet(&mouse, &table, now, &x, &y);
            return x;
        };
        supervisor.Validate(move(1000000) == 5);
        table.devices[0] = {0x046d, 0xc08b, false, 0, table.default_device, ""};
        table.device_count = 1;
        supervisor.Validate(move(2000000) == 5);
        table.generation = 2;
        supervisor.Validate(move(3000000) == 20);
        table.devices[0].disabled = true;
        table.generation = 3;
        supervisor.Validate(move(4000000) == 10 && mouse.state.last_report_ns == 3000000);
        supervisor.Validate(!accel_mouse_idle_clock(&mouse, &table));

        static accel_profile timed_curve;
        static profile_table fixed_table, measured_table;
        static accel_mouse fixed_mouse, measured_mouse;
        curve(timed_curve, AccelMode_Linear, false);
        fixed_table = {};
        fixed_table.generation = 1;
        fixed_table.default_profile = &timed_curve;
        fixed_table.default_device.pre_scale = FP64_1;
        fixed_table.default_device.min_time = FP64_1;
        fixed_table.default_device.max_time = FP64_100;
        measured_table = fixed_table;
        fixed_table.default_device.fixed_time = 1;
        fixed_mouse = {};
        measured_mouse = {};
        bool same_motion = true;
        for (int i = 1; i <= 50; i++) {
            int fx = 3 * i, fy = -i, mx = fx, my = fy;
            accel_mouse_packet(&fixed_mouse, &fixed_table, 7000000000ll * i, &fx, &fy);
            accel_mouse_packet(&measured_mouse, &measured_table, 1000000ll * i, &mx, &my);
            same_motion &= fx == mx && fy == my && fixed_mouse.state.last_report_ns == 7000000000ll * i;
        }
        supervisor.Validate(same_motion);

        supervisor.NextTest();
        supervisor.Validate(yeetmouse_times_problem(FP64_FromInt(5), FP64_FromInt(2), false) != nullptr &&
                            yeetmouse_times_problem(FP64_FromInt(2), FP64_FromInt(2), true) == nullptr);
        Parameters inverted;
        inverted.minTime = 5;
        inverted.maxTime = 2;
        supervisor.Validate(Profiles::DefaultRefusal(inverted).value_or("").find("Max Time") != std::string::npos);
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during the packet path\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

namespace {
    /* Feeding the daemon's packet processor synthetic evdev events needs the
     * same event shapes a real mouse produces; time is stamped from the
     * packet's timestamp so the events look like evdev handed them over. */
    struct input_event Motion(int type, int code, int value) {
        struct input_event event = {};

        event.type = static_cast<__u16>(type);
        event.code = static_cast<__u16>(code);
        event.value = value;
        return event;
    }

    struct EmittedEvent {
        int type, code, value;

        bool operator==(const EmittedEvent &other) const {
            return type == other.type && code == other.code && value == other.value;
        }
    };

    /* Feeds synthetic events through the daemon's packet processor and
     * collects everything the mirror would emit for them. */
    std::vector<EmittedEvent> FeedEvents(yeetmouse_stream *stream, const profile_table *table,
                                         const std::vector<struct input_event> &events, long long now_ns) {
        struct yeetmouse_out out = {};
        std::vector<EmittedEvent> emitted;

        for (const struct input_event &event : events) {
            struct input_event stamped = event;

            stamped.time.tv_sec = static_cast<decltype(stamped.time.tv_sec)>(now_ns / 1000000000ll);
            stamped.time.tv_usec = static_cast<decltype(stamped.time.tv_usec)>((now_ns % 1000000000ll) / 1000);
            yeetmouse_stream_event(stream, table, &stamped, now_ns, &out);
        }
        for (unsigned i = 0; i < out.count; i++)
            emitted.push_back({out.events[i].type, out.events[i].code, out.events[i].value});
        return emitted;
    }

    /* The motion pair the mirror would emit for one REL_X/REL_Y/SYN packet. */
    bool FeedMotion(yeetmouse_stream *stream, const profile_table *table, int dx, int dy, long long now_ns, int *out_x,
                    int *out_y) {
        std::vector<struct input_event> events = {Motion(EV_REL, REL_X, dx), Motion(EV_REL, REL_Y, dy),
                                                  Motion(EV_SYN, SYN_REPORT, 0)};
        auto emitted = FeedEvents(stream, table, events, now_ns);

        *out_x = *out_y = 0;
        bool seen_x = false, seen_y = false;
        for (const EmittedEvent &event : emitted) {
            if (event.type == EV_REL && event.code == REL_X) {
                *out_x = event.value;
                seen_x = true;
            }
            if (event.type == EV_REL && event.code == REL_Y) {
                *out_y = event.value;
                seen_y = true;
            }
        }
        return seen_x || seen_y;
    }

    /* The device settings a Parameters' timing fields describe. */
    accel_device DeviceArgsFor(const Parameters &params) {
        accel_device device = {};
        __s64 value = 0;

        if (DriverHelper::FixedPoint(params.preScale, value))
            device.pre_scale = value;
        if (DriverHelper::FixedPoint(params.minTime, value))
            device.min_time = value;
        if (DriverHelper::FixedPoint(params.maxTime, value))
            device.max_time = value;
        device.fixed_time = params.fixedTime;
        return device;
    }

    /* Packet gaps whose microsecond timestamps are exact, so the engine's
     * measured time and the oracle's agree to the last bit. */
    const double ParityIntervals[] = {0.05, 0.3, 0.9, 1.0, 1.4, 2.0, 8.0, 30.0, 150.0};
    const int ParityIntervalCount = sizeof(ParityIntervals) / sizeof(ParityIntervals[0]);
} // namespace

bool Tests::TestUserspaceParity() {
    TestSupervisor supervisor{"Userspace Packet Path"};

    try {
        /* The stream processor and a direct engine call over the same table
         * agree exactly, on every curve mode, in both math flavours. This is
         * the parity the port owes: the daemon must not change a single
         * count the kernel path produced. */
        supervisor.NextTest();
        for (int mode = AccelMode_Linear; mode <= AccelMode_CustomCurve; mode++) {
            for (bool exact : {false, true}) {
                Parameters params = Profiles::CurveDefaults(static_cast<AccelMode>(mode));

                params.exactMath = exact;
                if (mode == AccelMode_Lut || mode == AccelMode_CustomCurve) {
                    params.lutSize = 2;
                    params.lutDataX[0] = 1;
                    params.lutDataY[0] = 0.5;
                    params.lutDataX[1] = 50;
                    params.lutDataY[1] = 2;
                }
                yeetmouse_profile_args args{};
                bool built = DriverHelper::ProfileArgs(params, "parity", args);

                struct yeetcore *core = yeetcore_new();
                const char *problem = nullptr;
                accel_device device = DeviceArgsFor(params);

                if (built)
                    built = yeetcore_set_default(core, &args, &device, &problem) == 0;
                if (!built && problem)
                    fprintf(stderr, "the parity setup was refused: %s\n", problem);

                const profile_table *table = built ? yeetcore_table(core) : nullptr;
                struct accel_mouse direct = {};
                struct yeetmouse_stream stream = {};

                direct.path = {0x1234, 0x5678, false, 0, 0, ""};
                yeetmouse_stream_init(&stream);
                stream.mouse.path = direct.path;

                std::mt19937 rng(1000 + mode);
                long long now = 0;
                for (int i = 0; i < 400 && built; i++) {
                    int dx = static_cast<int>(rng() % 121) - 60;
                    int dy = static_cast<int>(rng() % 121) - 60;

                    if (dx == 0 && dy == 0)
                        continue;
                    now += static_cast<long long>(ParityIntervals[rng() % ParityIntervalCount] * 1e6);
                    int stream_x = 0, stream_y = 0, direct_x = dx, direct_y = dy;
                    bool emitted = FeedMotion(&stream, table, dx, dy, now, &stream_x, &stream_y);

                    accel_mouse_packet(&direct, table, now, &direct_x, &direct_y);
                    built = emitted && stream_x == direct_x && stream_y == direct_y;
                }
                supervisor.Validate(built);
                yeetcore_free(core);
            }
        }

        /* A rig of the daemon side and the oracle side of one configuration,
         * built from the same Raw Accel profile and device settings. */
        std::ifstream file(FIXTURES_DIR "/rawaccel/power-velocity-output-cap.json");
        RawAccel::Settings settings = RawAccel::Read(file);
        const RawAccel::Profile oracle_profile = settings.profiles.at(0);
        const RawAccel::DeviceConfig fixture_device = settings.devices.at(0).config;

        struct Rig {
            struct yeetcore *core = nullptr;
            RawAccelOracle *oracle = nullptr;
            yeetmouse_stream stream = {};
            bool built = false;

            Rig() = default;

            ~Rig() {
                yeetcore_free(core);
                delete oracle;
            }

            Rig(const Rig &) = delete;
            Rig &operator=(const Rig &) = delete;

            Rig(Rig &&other) : core(other.core), oracle(other.oracle), stream(other.stream), built(other.built) {
                other.core = nullptr;
                other.oracle = nullptr;
                other.built = false;
            }

            Rig &operator=(Rig &&) = delete;

            const profile_table *table() const { return built ? yeetcore_table(core) : nullptr; }
        };

        auto rig = [&](const RawAccel::DeviceConfig &device_config,
                       const std::function<void(Parameters &)> &adjust = {}) {
            Rig result;
            Parameters params = RawAccel::ToParameters(oracle_profile, device_config);

            if (adjust)
                adjust(params);
            yeetmouse_profile_args args{};
            result.built = DriverHelper::ProfileArgs(params, "parity", args);
            result.core = yeetcore_new();
            const char *problem = nullptr;
            accel_device device = DeviceArgsFor(params);

            if (result.built)
                result.built = yeetcore_set_default(result.core, &args, &device, &problem) == 0;
            if (!result.built && problem)
                fprintf(stderr, "the parity rig was refused: %s\n", problem);
            result.oracle = new RawAccelOracle(oracle_profile, device_config);
            yeetmouse_stream_init(&result.stream);
            result.stream.mouse.path = {0x046d, 0xc539, false, 0, 0, ""};
            return result;
        };

        /* Against RawAccelOracle on the fixture's power profile: 5000 random
         * packets whose emitted counts sum to within one count of the
         * oracle's, the way the engine's parity is already proven. */
        supervisor.NextTest();
        {
            Rig parity = rig(fixture_device);
            std::mt19937 rng(7);
            long long now = 0;
            long sum_x = 0, sum_y = 0, oracle_x = 0, oracle_y = 0;

            for (int i = 0; i < 5000 && parity.built; i++) {
                int dx = static_cast<int>(rng() % 161) - 80;
                int dy = static_cast<int>(rng() % 161) - 80;

                if (dx == 0 && dy == 0)
                    continue;
                double ms = ParityIntervals[rng() % ParityIntervalCount];
                now += static_cast<long long>(ms * 1e6);
                int out_x = 0, out_y = 0;

                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &out_x, &out_y);
                RawAccelOracle::Output expected = parity.oracle->Packet(dx, dy, ms);
                sum_x += out_x;
                sum_y += out_y;
                oracle_x += expected.countsX;
                oracle_y += expected.countsY;
                parity.built = std::labs(sum_x - oracle_x) <= 1 && std::labs(sum_y - oracle_y) <= 1;
            }
            supervisor.Validate(parity.built);
        }

        /* The timing rules: a minimum time clamps fast packets in the daemon
         * exactly where it clamps them in the oracle. */
        supervisor.NextTest();
        {
            RawAccel::DeviceConfig device = fixture_device;

            device.minimumTime = 5;
            device.maximumTime = 100;
            device.pollTimeLock = false;
            device.pollingRate = 0;
            Rig parity = rig(device);
            std::mt19937 rng(11);
            long long now = 0;
            long sum_x = 0, sum_y = 0, oracle_x = 0, oracle_y = 0;

            for (int i = 0; i < 2000 && parity.built; i++) {
                int dx = static_cast<int>(rng() % 161) - 80;
                int dy = static_cast<int>(rng() % 161) - 80;

                if (dx == 0 && dy == 0)
                    continue;
                now += 1000000; // 1 ms gaps, below the 5 ms floor
                int out_x = 0, out_y = 0;

                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &out_x, &out_y);
                RawAccelOracle::Output expected = parity.oracle->Packet(dx, dy, 1.0);
                sum_x += out_x;
                sum_y += out_y;
                oracle_x += expected.countsX;
                oracle_y += expected.countsY;
                parity.built = std::labs(sum_x - oracle_x) <= 1 && std::labs(sum_y - oracle_y) <= 1;
            }
            supervisor.Validate(parity.built);
        }

        /* Fixed time: every packet takes the locked time no matter how far
         * apart the timestamps are. */
        supervisor.NextTest();
        {
            RawAccel::DeviceConfig device = fixture_device;

            device.pollTimeLock = true;
            device.pollingRate = 1000;
            Rig parity = rig(device);
            std::mt19937 rng(13);
            long long now = 0;
            long sum_x = 0, sum_y = 0, oracle_x = 0, oracle_y = 0;

            for (int i = 0; i < 2000 && parity.built; i++) {
                int dx = static_cast<int>(rng() % 161) - 80;
                int dy = static_cast<int>(rng() % 161) - 80;

                if (dx == 0 && dy == 0)
                    continue;
                now += (i % 2) ? 30000000 : 50000; // wildly uneven gaps
                int out_x = 0, out_y = 0;

                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &out_x, &out_y);
                RawAccelOracle::Output expected = parity.oracle->Packet(dx, dy, 1.0);
                sum_x += out_x;
                sum_y += out_y;
                oracle_x += expected.countsX;
                oracle_y += expected.countsY;
                parity.built = std::labs(sum_x - oracle_x) <= 1 && std::labs(sum_y - oracle_y) <= 1;
            }
            supervisor.Validate(parity.built);
        }

        /* The idle clock: a click restarts the packet clock when the profile
         * wants it, so the next motion is measured from the click. Without
         * that, the second motion below would be measured from the first and
         * the sums would drift apart. */
        supervisor.NextTest();
        {
            RawAccel::DeviceConfig device = fixture_device;

            device.minimumTime = 0.05;
            device.maximumTime = 100;
            device.pollTimeLock = false;
            device.pollingRate = 0;
            Rig parity = rig(device, [](Parameters &params) {
                params.clockOnAnyReport = true;
                params.minTime = 0.05;
                params.maxTime = 100;
                params.fixedTime = false;
            });
            std::mt19937 rng(17);
            long long now = 0;
            long sum_x = 0, sum_y = 0, oracle_x = 0, oracle_y = 0;
            bool click_silent = true;

            for (int i = 0; i < 1000 && parity.built; i++) {
                int dx = static_cast<int>(rng() % 161) - 80;
                int dy = static_cast<int>(rng() % 161) - 80;

                if (dx == 0 && dy == 0)
                    continue;
                now += 2000000;
                int out_x = 0, out_y = 0;
                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &out_x, &out_y);
                now += 300000;
                auto click = FeedEvents(&parity.stream, parity.table(), {Motion(EV_SYN, SYN_REPORT, 0)}, now);
                click_silent &= click.size() == 1 && click[0].type == EV_SYN;
                now += 2000000; // measured from the click, not from the motion
                int next_x = 0, next_y = 0;
                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &next_x, &next_y);
                RawAccelOracle::Output first = parity.oracle->Packet(dx, dy, 2.0);
                RawAccelOracle::Output second = parity.oracle->Packet(dx, dy, 2.0);

                sum_x += out_x + next_x;
                sum_y += out_y + next_y;
                oracle_x += first.countsX + second.countsX;
                oracle_y += first.countsY + second.countsY;
                parity.built = std::labs(sum_x - oracle_x) <= 2 && std::labs(sum_y - oracle_y) <= 2;
            }
            supervisor.Validate(click_silent);
            supervisor.Validate(parity.built);
        }

        /* A report carrying two REL_X events sums them, the way Raw Accel
         * does; the kernel driver's keep-the-last quirk is documented and
         * not what the daemon does. */
        supervisor.NextTest();
        {
            Rig parity = rig(fixture_device);
            long long now = 0;
            long sum_x = 0, sum_y = 0, oracle_x = 0, oracle_y = 0;

            for (int i = 0; i < 1000 && parity.built; i++) {
                now += 1000000;
                std::vector<struct input_event> events = {Motion(EV_REL, REL_X, 3), Motion(EV_REL, REL_X, 5),
                                                          Motion(EV_REL, REL_Y, 10), Motion(EV_SYN, SYN_REPORT, 0)};
                auto emitted = FeedEvents(&parity.stream, parity.table(), events, now);
                int out_x = 0, out_y = 0;

                for (const EmittedEvent &event : emitted) {
                    if (event.type == EV_REL && event.code == REL_X)
                        out_x = event.value;
                    if (event.type == EV_REL && event.code == REL_Y)
                        out_y = event.value;
                }
                RawAccelOracle::Output expected = parity.oracle->Packet(8, 10, 1.0);
                sum_x += out_x;
                sum_y += out_y;
                oracle_x += expected.countsX;
                oracle_y += expected.countsY;
                parity.built = std::labs(sum_x - oracle_x) <= 1 && std::labs(sum_y - oracle_y) <= 1;
            }
            supervisor.Validate(parity.built);
        }

        /* Buttons and wheel pass through untouched, a motionless report
         * emits no motion, and a disabled device's packets come through raw. */
        supervisor.NextTest();
        {
            Rig parity = rig(fixture_device);
            std::vector<struct input_event> click = {Motion(EV_KEY, BTN_LEFT, 1), Motion(EV_REL, REL_WHEEL, 2),
                                                     Motion(EV_SYN, SYN_REPORT, 0)};
            auto emitted = FeedEvents(&parity.stream, parity.table(), click, 1000000);
            std::vector<EmittedEvent> expected = {{EV_KEY, BTN_LEFT, 1}, {EV_REL, REL_WHEEL, 2}, {EV_SYN, SYN_REPORT, 0}};

            supervisor.Validate(emitted == expected);

            auto silent = FeedEvents(&parity.stream, parity.table(), {Motion(EV_SYN, SYN_REPORT, 0)}, 2000000);

            supervisor.Validate(silent.size() == 1 && silent[0].type == EV_SYN && silent[0].code == SYN_REPORT);

            RawAccel::DeviceConfig disabled = fixture_device;

            disabled.disable = true;
            RawAccelOracle oracle(oracle_profile, disabled);
            yeetmouse_devices_args devices{};

            devices.count = 1;
            devices.devices[0].vendor = 0x046d;
            devices.devices[0].product = 0xc539;
            devices.devices[0].disabled = 1;
            bool disabled_ok = yeetcore_set_devices(parity.core, &devices) == 0;

            long long now = 3000000;
            for (int i = 0; i < 200 && disabled_ok; i++) {
                int dx = (i % 41) - 20;
                int dy = -((i % 31) - 15);
                now += 1000000;
                int out_x = 0, out_y = 0;

                FeedMotion(&parity.stream, parity.table(), dx, dy, now, &out_x, &out_y);
                RawAccelOracle::Output raw = oracle.Packet(dx, dy, 1.0);
                disabled_ok = out_x == raw.countsX && out_y == raw.countsY;
            }
            supervisor.Validate(disabled_ok);
        }
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during the userspace packet path\n", ex.what());
        supervisor.result = false;
    }

    return supervisor.GetResult();
}

bool Tests::TestDaemonIPC() {
    TestSupervisor supervisor{"Daemon IPC"};
    std::string socket = std::string(SCRATCH_DIR) + "/yeetmouse-ipc-test.sock";
    std::string notify_path = std::string(SCRATCH_DIR) + "/yeetmouse-notify.sock";

    std::filesystem::create_directories(SCRATCH_DIR);
    unlink(socket.c_str());
    unlink(notify_path.c_str());

    int notify_fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    struct sockaddr_un notify_addr {};
    notify_addr.sun_family = AF_UNIX;
    if (notify_fd >= 0 && notify_path.size() < sizeof(notify_addr.sun_path)) {
        std::memcpy(notify_addr.sun_path, notify_path.c_str(), notify_path.size() + 1);
        if (bind(notify_fd, reinterpret_cast<struct sockaddr *>(&notify_addr), sizeof(notify_addr)) < 0) {
            close(notify_fd);
            notify_fd = -1;
        }
    }

    pid_t daemon = fork();

    if (daemon < 0) {
        if (notify_fd >= 0)
            close(notify_fd);
        fprintf(stderr, "cannot start the daemon: %s\n", std::strerror(errno));
        return false;
    }
    if (daemon == 0) {
        if (notify_fd >= 0) {
            close(notify_fd);
            setenv("NOTIFY_SOCKET", notify_path.c_str(), 1);
        }
        int log_fd = open((std::string(SCRATCH_DIR) + "/yeetmoused-test.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);

        if (log_fd >= 0) {
            dup2(log_fd, STDOUT_FILENO);
            dup2(log_fd, STDERR_FILENO);
            close(log_fd);
        }
        execlp(YEETMOUSED_BIN, "yeetmoused", "--socket", socket.c_str(), static_cast<char *>(nullptr));
        _exit(127);
    }

    bool up = false;

    for (int i = 0; i < 50 && !up; i++) {
        struct stat info;

        up = stat(socket.c_str(), &info) == 0 && S_ISSOCK(info.st_mode);
        if (!up)
            usleep(100 * 1000);
    }
    setenv("YEETMOUSE_SOCKET", socket.c_str(), 1);

    try {
        supervisor.Validate(up);
        if (!up)
            throw Profiles::Refused("the daemon never created its socket");

        if (notify_fd >= 0) {
            struct pollfd pfd {notify_fd, POLLIN, 0};
            char nbuf[64] = {};
            ssize_t nread = poll(&pfd, 1, 2000) > 0 ? recv(notify_fd, nbuf, sizeof(nbuf) - 1, 0) : -1;
            close(notify_fd);
            notify_fd = -1;
            unlink(notify_path.c_str());
            supervisor.Validate(nread > 0 && std::string(nbuf, static_cast<size_t>(nread)).find("READY=1") != std::string::npos);
        }

        /* PING answers, and the status parses with the very code the GUI and
         * yeetmousectl use. */
        supervisor.NextTest();
        Profiles::Daemon::Connection probe;
        std::string reply;

        supervisor.Validate(probe.Request(YEETMOUSE_IPC_PING, nullptr, 0, reply) == 0 &&
                            reply.compare(0, 11, "yeetmoused ") == 0);

        Profiles::LiveStatus live = Profiles::DriverStatus();

        supervisor.Validate(live.generation >= 1 && live.defaultDigest != 0 && !live.defaultRefused);

        /* A profile round trip through the client code: load, digest match,
         * refuse to drop while a device line uses it, then drop it. */
        supervisor.NextTest();
        Parameters params = Profiles::CurveDefaults(AccelMode_Linear);

        params.sens = 1.2f;
        Profiles::DriverLoad("ipctest", params);
        live = Profiles::DriverStatus();
        std::optional<uint64_t> digest = Profiles::ProfileDigest(params, "ipctest");

        supervisor.Validate(digest && live.profiles.count("ipctest") && live.profiles.at("ipctest") == *digest);

        std::vector<Profiles::DeviceLine> lines = {{0x046d, 0xc08b, "ipctest", 1, 0, 100, false, "", "", ""}};

        Profiles::DriverSetDevices(lines);
        live = Profiles::DriverStatus();
        supervisor.Validate(live.devices.size() == 1 && live.devices[0].profile == "ipctest" &&
                            live.devices[0].vendor == 0x046d);

        bool busy = false;

        try {
            Profiles::DriverDrop("ipctest");
        } catch (const Profiles::Refused &refused) {
            busy = refused.code == EBUSY;
        }
        supervisor.Validate(busy);

        /* A claim lives for its connection and dies with it. */
        supervisor.NextTest();
        {
            Profiles::Daemon::Connection claimer;

            claimer.Claim("ipctest");
            live = Profiles::DriverStatus();
            supervisor.Validate(!live.claims.empty() && live.claims.back() == "ipctest");

            bool unknown = false;

            try {
                claimer.Claim("no-such-profile");
            } catch (const Profiles::Refused &refused) {
                unknown = refused.code == ENOENT;
            }
            supervisor.Validate(unknown);
        }
        live = Profiles::DriverStatus();
        supervisor.Validate(live.claims.empty());

        /* The staged parameters: set, read back, applied, and a refusal that
         * names the offending value and leaves the previous default live. */
        supervisor.NextTest();
        Profiles::Daemon::SetParam("Sensitivity", "1.5");
        auto staged = Profiles::Daemon::GetParams();

        supervisor.Validate(staged.count("Sensitivity") && staged.at("Sensitivity") == "1.5");

        __u64 before = Profiles::DriverStatus().defaultDigest;

        Profiles::Daemon::Apply();
        __u64 after = Profiles::DriverStatus().defaultDigest;

        supervisor.Validate(before != after);

        Profiles::Daemon::SetParam("LpNorm", "0");
        bool refused_apply = false;

        try {
            Profiles::Daemon::Apply();
        } catch (const Profiles::Refused &refused) {
            refused_apply = refused.code == EINVAL;
        }
        supervisor.Validate(refused_apply);

        auto problem = Profiles::Daemon::ConsumeProblem();

        supervisor.Validate(problem && problem->find("Lp Norm") != std::string::npos);
        live = Profiles::DriverStatus();
        supervisor.Validate(live.defaultRefused && live.defaultRefused->find("Lp Norm") != std::string::npos);

        Profiles::Daemon::SetParam("LpNorm", "2");
        Profiles::Daemon::Apply();
        live = Profiles::DriverStatus();
        supervisor.Validate(!live.defaultRefused && live.defaultDigest == after);

        /* The protocol's error paths. */
        supervisor.NextTest();
        supervisor.Validate(probe.Request(999, nullptr, 0, reply) == -ENOTTY);
        supervisor.Validate(probe.Request(YEETMOUSE_IPC_DROP_PROFILE, "short", 5, reply) == -EINVAL);
        supervisor.Validate(probe.Request(YEETMOUSE_IPC_GET_PARAM, "Nope\x00", 5, reply) == -EINVAL);

        /* Clean up the daemon's state so a rerun starts fresh. */
        Profiles::DriverSetDevices({});
        Profiles::DriverDrop("ipctest");
    } catch (std::exception &ex) {
        fprintf(stderr, "Exception: %s during the daemon IPC\n", ex.what());
        supervisor.result = false;
    }

    unsetenv("YEETMOUSE_SOCKET");
    kill(daemon, SIGTERM);
    int status = 0;

    while (waitpid(daemon, &status, 0) < 0 && errno == EINTR)
        ;
    supervisor.Validate(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    unlink(socket.c_str());
    if (notify_fd >= 0) {
        close(notify_fd);
        unlink(notify_path.c_str());
    }

    return supervisor.GetResult();
}
