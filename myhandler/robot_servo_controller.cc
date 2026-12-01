#include "robot_servo_controller.h"

#define TAG "RobotServo"

RobotServoController::RobotServoController() = default;

RobotServoController::~RobotServoController() {
    Stop();
}

bool RobotServoController::SetAngle(RobotServo servo, int angle) {
    EnsureInitialized();
    angle = std::clamp(angle, 0, 180);
    return WriteAngle(servo, angle);
}

bool RobotServoController::MovePart(const std::string& part, const std::string& direction) {
    int angle;
    if (direction == "up") {
        angle = 45;
    } else if (direction == "down") {
        angle = 135;
    } else if (direction == "center") {
        angle = 90;
    } else {
        return false;
    }

    if (part == "right_arm") return SetAngle(RobotServo::kRightArm, angle);
    if (part == "right_leg") return SetAngle(RobotServo::kRightLeg, angle);
    if (part == "left_arm") return SetAngle(RobotServo::kLeftArm, angle);
    if (part == "left_leg") return SetAngle(RobotServo::kLeftLeg, angle);
    if (part == "arms") {
        return SetAngle(RobotServo::kRightArm, angle) &&
               SetAngle(RobotServo::kLeftArm, angle);
    }
    if (part == "legs") {
        return SetAngle(RobotServo::kRightLeg, angle) &&
               SetAngle(RobotServo::kLeftLeg, angle);
    }
    if (part == "all") {
        return SetAngle(RobotServo::kRightArm, angle) &&
               SetAngle(RobotServo::kRightLeg, angle) &&
               SetAngle(RobotServo::kLeftArm, angle) &&
               SetAngle(RobotServo::kLeftLeg, angle);
    }
    return false;
}

bool RobotServoController::StartAction(const std::string& action, int steps, int speed_ms) {
    EnsureInitialized();
    EnsureTaskRunning();

    stop_requested_ = true;
    int wait_count = 0;
    while (is_moving_ && wait_count++ < 15) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    stop_requested_ = false;

    current_action_ = action;
    action_steps_ = std::max(1, std::min(steps, 50));
    action_speed_ms_ = std::max(80, std::min(speed_ms, 1500));
    xTaskNotifyGive(task_handle_);
    return true;
}

bool RobotServoController::SetPose(const std::string& pose) {
    return StartAction(pose, 3, 250);
}

void RobotServoController::Stop() {
    stop_requested_ = true;
    int wait_count = 0;
    while (is_moving_ && wait_count++ < 15) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    stop_requested_ = false;
    SmoothMoveTo(90, 90, 90, 90, 200);
}

bool RobotServoController::IsMoving() const {
    return is_moving_.load();
}

void RobotServoController::EnsureInitialized() {
    if (initialized_) return;

    ledc_timer_config_t timer_config = {};
    timer_config.speed_mode = LEDC_LOW_SPEED_MODE;
    timer_config.duty_resolution = LEDC_TIMER_14_BIT;
    timer_config.timer_num = LEDC_TIMER_1;
    timer_config.freq_hz = kServoFrequencyHz;
    timer_config.clk_cfg = LEDC_AUTO_CLK;
    esp_err_t err = ledc_timer_config(&timer_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize servo PWM timer: %s", esp_err_to_name(err));
        return;
    }

    for (size_t i = 0; i < 4; ++i) {
        ledc_channel_config_t channel_config = {};
        channel_config.gpio_num = kServoPins[i];
        channel_config.speed_mode = LEDC_LOW_SPEED_MODE;
        channel_config.channel = kServoChannels[i];
        channel_config.intr_type = LEDC_INTR_DISABLE;
        channel_config.timer_sel = LEDC_TIMER_1;
        channel_config.duty = 0;
        channel_config.hpoint = 0;
        err = ledc_channel_config(&channel_config);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize servo PWM channel %d: %s", (int)i, esp_err_to_name(err));
            return;
        }
    }
    initialized_ = true;

    for (size_t i = 0; i < 4; ++i) {
        WriteAngle(static_cast<RobotServo>(i), 90);
        current_angles_[i] = 90;
    }
}

void RobotServoController::EnsureTaskRunning() {
    if (task_handle_ == nullptr) {
        xTaskCreatePinnedToCore(
            [](void* arg) {
                static_cast<RobotServoController*>(arg)->TaskLoop();
            },
            "robot_motion",
            4096,
            this,
            5,
            &task_handle_,
            1
        );
    }
}

void RobotServoController::TaskLoop() {
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        is_moving_ = true;
        ExecuteAction(current_action_, action_steps_, action_speed_ms_);
        is_moving_ = false;
    }
}

bool RobotServoController::WriteAngle(RobotServo servo, int angle) {
    const size_t index = static_cast<size_t>(servo);
    if (index >= 4) return false;
    angle = std::clamp(angle, 0, 180);
    const int pulse_us =
        kPulseMinUs + (angle * (kPulseMaxUs - kPulseMinUs) / kMaxAngle);
    const uint32_t duty = static_cast<uint32_t>(
        (static_cast<uint64_t>(pulse_us) * (1 << LEDC_TIMER_14_BIT) *
         kServoFrequencyHz) /
        1000000);
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, kServoChannels[index], duty);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set duty on channel %d: %s", (int)index, esp_err_to_name(err));
        return false;
    }
    err = ledc_update_duty(LEDC_LOW_SPEED_MODE, kServoChannels[index]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to update duty on channel %d: %s", (int)index, esp_err_to_name(err));
        return false;
    }
    current_angles_[index] = angle;
    return true;
}

bool RobotServoController::SmoothMoveTo(int r_arm, int r_leg, int l_arm, int l_leg, int duration_ms) {
    EnsureInitialized();
    r_arm = std::clamp(r_arm, 0, 180);
    r_leg = std::clamp(r_leg, 0, 180);
    l_arm = std::clamp(l_arm, 0, 180);
    l_leg = std::clamp(l_leg, 0, 180);

    const int step_time_ms = 20;
    int steps = duration_ms / step_time_ms;
    if (steps <= 1) {
        WriteAngle(RobotServo::kRightArm, r_arm);
        WriteAngle(RobotServo::kRightLeg, r_leg);
        WriteAngle(RobotServo::kLeftArm, l_arm);
        WriteAngle(RobotServo::kLeftLeg, l_leg);
        vTaskDelay(pdMS_TO_TICKS(duration_ms));
        return true;
    }

    float start_ra = current_angles_[0];
    float start_rl = current_angles_[1];
    float start_la = current_angles_[2];
    float start_ll = current_angles_[3];

    for (int i = 1; i <= steps; ++i) {
        if (stop_requested_) {
            return false;
        }
        float t = (float)i / steps;
        int ra = (int)(start_ra + (r_arm - start_ra) * t);
        int rl = (int)(start_rl + (r_leg - start_rl) * t);
        int la = (int)(start_la + (l_arm - start_la) * t);
        int ll = (int)(start_ll + (l_leg - start_ll) * t);

        WriteAngle(RobotServo::kRightArm, ra);
        WriteAngle(RobotServo::kRightLeg, rl);
        WriteAngle(RobotServo::kLeftArm, la);
        WriteAngle(RobotServo::kLeftLeg, ll);

        vTaskDelay(pdMS_TO_TICKS(step_time_ms));
    }
    return true;
}

void RobotServoController::ExecuteAction(const std::string& action, int steps, int speed_ms) {
    ESP_LOGI(TAG, "Executing robot action: %s (steps: %d, speed: %dms)",
             action.c_str(), steps, speed_ms);

    if (action == "stand" || action == "home") {
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "sit") {
        SmoothMoveTo(90, 150, 90, 30, speed_ms * 2);
    } else if (action == "bow") {
        SmoothMoveTo(60, 105, 120, 75, speed_ms);
        vTaskDelay(pdMS_TO_TICKS(1000));
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "hands_up" || action == "arms_up") {
        SmoothMoveTo(30, 90, 150, 90, speed_ms);
    } else if (action == "hands_down" || action == "arms_down") {
        SmoothMoveTo(150, 90, 30, 90, speed_ms);
    } else if (action == "greet" || action == "wave") {
        SmoothMoveTo(45, 90, 90, 90, speed_ms);
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(120, 90, 90, 90, speed_ms);
            SmoothMoveTo(45, 90, 90, 90, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "wave_left") {
        SmoothMoveTo(90, 90, 135, 90, speed_ms);
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(90, 90, 60, 90, speed_ms);
            SmoothMoveTo(90, 90, 135, 90, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "wave_both") {
        SmoothMoveTo(45, 90, 135, 90, speed_ms);
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(120, 90, 60, 90, speed_ms);
            SmoothMoveTo(45, 90, 135, 90, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "cheer") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(30, 80, 150, 100, speed_ms);
            SmoothMoveTo(60, 100, 120, 80, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "walk_forward" || action == "walk") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(65, 70, 115, 110, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
            if (stop_requested_) break;
            SmoothMoveTo(115, 110, 65, 70, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "walk_backward") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(115, 110, 65, 70, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
            if (stop_requested_) break;
            SmoothMoveTo(65, 70, 115, 110, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "turn_left") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(60, 65, 120, 65, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "turn_right") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(120, 115, 60, 115, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "dance") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(45, 75, 115, 75, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
            if (stop_requested_) break;
            SmoothMoveTo(115, 105, 45, 105, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms / 2);
            if (stop_requested_) break;
            SmoothMoveTo(35, 80, 145, 100, speed_ms);
            SmoothMoveTo(90, 90, 90, 90, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else if (action == "warmup") {
        for (int i = 0; i < steps; ++i) {
            if (stop_requested_) break;
            SmoothMoveTo(30, 90, 150, 90, speed_ms);
            SmoothMoveTo(150, 90, 30, 90, speed_ms);
            SmoothMoveTo(90, 70, 90, 110, speed_ms);
            SmoothMoveTo(90, 110, 90, 70, speed_ms);
        }
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    } else {
        SmoothMoveTo(90, 90, 90, 90, speed_ms);
    }
}
