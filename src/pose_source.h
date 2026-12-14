#pragma once
#include "config.h"

struct HeadPose {
    float yaw = 0, pitch = 0, roll = 0;   // derece
    float x = 0, y = 0, z = 0;            // metre (oda olcekli hareket)
};

void     InitPoseSource(const Config& cfg);
HeadPose GetHeadPose();
void     SetRenderedEye(int eye);
void     ShutdownPoseSource();
