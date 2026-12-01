#ifndef ROBOT_SERVO_CONTROLLER_H
#define ROBOT_SERVO_CONTROLLER_H

#include <driver/gpio.h>
#include <driver/ledc.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <string>

// Định nghĩa 4 chân điều khiển servo SG90 cho robot hình người
#ifndef SERVO_RIGHT_ARM_GPIO
#define SERVO_RIGHT_ARM_GPIO GPIO_NUM_45
#endif
#ifndef SERVO_RIGHT_LEG_GPIO
#define SERVO_RIGHT_LEG_GPIO GPIO_NUM_47
#endif
#ifndef SERVO_LEFT_ARM_GPIO
#define SERVO_LEFT_ARM_GPIO GPIO_NUM_21
#endif
#ifndef SERVO_LEFT_LEG_GPIO
#define SERVO_LEFT_LEG_GPIO GPIO_NUM_20
#endif

enum class RobotServo {
    kRightArm = 0,
    kRightLeg = 1,
    kLeftArm  = 2,
    kLeftLeg  = 3,
};

class RobotServoController {
public:
    RobotServoController();
    ~RobotServoController();

    bool SetAngle(RobotServo servo, int angle);
    bool MovePart(const std::string& part, const std::string& direction);
    bool StartAction(const std::string& action, int steps = 3, int speed_ms = 250);
    bool SetPose(const std::string& pose);
    void Stop();
    bool IsMoving() const;

private:
    static constexpr gpio_num_t kServoPins[] = {
        SERVO_RIGHT_ARM_GPIO, SERVO_RIGHT_LEG_GPIO,
        SERVO_LEFT_ARM_GPIO, SERVO_LEFT_LEG_GPIO
    };
    static constexpr ledc_channel_t kServoChannels[] = {
        LEDC_CHANNEL_4, LEDC_CHANNEL_5, LEDC_CHANNEL_6, LEDC_CHANNEL_7
    };
    static constexpr int kServoFrequencyHz = 50;
    static constexpr int kPulseMinUs = 500;
    static constexpr int kPulseMaxUs = 2500;
    static constexpr int kMaxAngle = 180;

    bool initialized_ = false;
    int current_angles_[4] = {90, 90, 90, 90};

    TaskHandle_t task_handle_ = nullptr;
    std::atomic<bool> is_moving_{false};
    std::atomic<bool> stop_requested_{false};
    std::string current_action_{"stand"};
    int action_steps_{3};
    int action_speed_ms_{250};

    void EnsureInitialized();
    void EnsureTaskRunning();
    void TaskLoop();
    bool WriteAngle(RobotServo servo, int angle);
    bool SmoothMoveTo(int r_arm, int r_leg, int l_arm, int l_leg, int duration_ms);
    void ExecuteAction(const std::string& action, int steps, int speed_ms);
};

#endif // ROBOT_SERVO_CONTROLLER_H
