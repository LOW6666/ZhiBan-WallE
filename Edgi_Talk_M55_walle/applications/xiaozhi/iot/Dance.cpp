/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "thing.h"
#include <rtthread.h>
#include <rtdevice.h>

#define TAG "Dance"

namespace iot
{
    class Dance : public Thing
    {
    public:
        Dance() : Thing("Dance", "Dance Command Device (UART5)")
        {
            InitUart5();

            methods_.AddMethod("Send", "Send text through UART5", ParameterList({
                Parameter("text", "Text to send", kValueTypeString, true)
            }), [this](const ParameterList &p) {
                SendStr(p["text"].string().c_str());
            });

            methods_.AddMethod("Dance", "Send dance sequence", ParameterList(),
                std::bind(&Dance::SendDanceSeq, this));

            methods_.AddMethod("Salute", "Send salute sequence", ParameterList(),
                std::bind(&Dance::SendSaluteSeq, this));

            methods_.AddMethod("Forward", "Send forward sequence", ParameterList(),
                std::bind(&Dance::SendForwardSeq, this));

            methods_.AddMethod("Backward", "Send backward sequence", ParameterList(),
                std::bind(&Dance::SendBackwardSeq, this));

            methods_.AddMethod("Left", "Send left turn sequence", ParameterList(),
                std::bind(&Dance::SendLeftSeq, this));

            methods_.AddMethod("Right", "Send right turn sequence", ParameterList(),
                std::bind(&Dance::SendRightSeq, this));

            methods_.AddMethod("Sleep", "Send sleep command (A2)", ParameterList(),
                std::bind(&Dance::SendSleepSeq, this));

            methods_.AddMethod("WhatAmIDoing", "Reply to 'what am I doing' question (H)", ParameterList(),
                std::bind(&Dance::SendWhatAmIDoingSeq, this));

            methods_.AddMethod("LeftArmUp", "Left arm up (L100)", ParameterList(),
                std::bind(&Dance::SendLeftArmUpSeq, this));

            methods_.AddMethod("LeftArmDown", "Left arm down (L0)", ParameterList(),
                std::bind(&Dance::SendLeftArmDownSeq, this));

            methods_.AddMethod("RightArmUp", "Right arm up (R100)", ParameterList(),
                std::bind(&Dance::SendRightArmUpSeq, this));

            methods_.AddMethod("RightArmDown", "Right arm down (R0)", ParameterList(),
                std::bind(&Dance::SendRightArmDownSeq, this));

            methods_.AddMethod("HeadLeft", "Head tilt left (j)", ParameterList(),
                std::bind(&Dance::SendHeadLeftSeq, this));

            methods_.AddMethod("HeadRight", "Head tilt right (l)", ParameterList(),
                std::bind(&Dance::SendHeadRightSeq, this));

            methods_.AddMethod("HeadCenter", "Head center (k)", ParameterList(),
                std::bind(&Dance::SendHeadCenterSeq, this));
        }

    private:
        rt_device_t uart5_dev_ = nullptr;

        void InitUart5(void)
        {
            uart5_dev_ = rt_device_find("uart5");
            if (uart5_dev_) {
                if (rt_device_open(uart5_dev_, RT_DEVICE_OFLAG_RDWR) == RT_EOK) {
                    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
                    config.baud_rate = BAUD_RATE_115200;
                    rt_device_control(uart5_dev_, RT_DEVICE_CTRL_CONFIG, &config);
                    rt_kprintf("[%s] UART5 ok (115200 baud)\n", TAG);
                    return;
                }
                uart5_dev_ = nullptr;
            }
            rt_kprintf("[%s] UART5 init failed\n", TAG);
        }

        inline void SendStr(const char* data)
        {
            if (uart5_dev_ && data) {
                rt_device_write(uart5_dev_, 0, data, rt_strlen(data));
            }
        }

        void SendDanceSeq()
        {
            SendStr("D\n");
            rt_kprintf("[%s] Dance done\n", TAG);
        }

        void SendSaluteSeq()
        {
            SendStr("P\n");
            rt_kprintf("[%s] Salute done\n", TAG);
        }

        void SendForwardSeq()
        {
            SendStr("Y\n");
            rt_kprintf("[%s] Forward done\n", TAG);
        }

        void SendBackwardSeq()
        {
            SendStr("M\n");
            rt_kprintf("[%s] Backward done\n", TAG);
        }

        void SendLeftSeq()
        {
            SendStr("J\n");
            rt_kprintf("[%s] Left done\n", TAG);
        }

        void SendRightSeq()
        {
            SendStr("K\n");
            rt_kprintf("[%s] Right done\n", TAG);
        }

        void SendSleepSeq()
        {
            SendStr("A2\n");
            rt_kprintf("[%s] Sleep command sent\n", TAG);
        }

        void SendWhatAmIDoingSeq()
        {
            SendStr("H\n");
            rt_kprintf("[%s] What am I doing reply sent\n", TAG);
        }

        void SendLeftArmUpSeq()
        {
            SendStr("L100\n");
            rt_kprintf("[%s] Left arm up done\n", TAG);
        }

        void SendLeftArmDownSeq()
        {
            SendStr("L0\n");
            rt_kprintf("[%s] Left arm down done\n", TAG);
        }

        void SendRightArmUpSeq()
        {
            SendStr("R100\n");
            rt_kprintf("[%s] Right arm up done\n", TAG);
        }

        void SendRightArmDownSeq()
        {
            SendStr("R0\n");
            rt_kprintf("[%s] Right arm down done\n", TAG);
        }

        void SendHeadLeftSeq()
        {
            SendStr("j\n");
            rt_kprintf("[%s] Head left done\n", TAG);
        }

        void SendHeadRightSeq()
        {
            SendStr("l\n");
            rt_kprintf("[%s] Head right done\n", TAG);
        }

        void SendHeadCenterSeq()
        {
            SendStr("k\n");
            rt_kprintf("[%s] Head center done\n", TAG);
        }
    };

} // namespace iot

DECLARE_THING(Dance);