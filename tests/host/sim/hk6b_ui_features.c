// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// Host-only adapter: aggregate the actual UI service capabilities.
// Do not link ui_svc_stub.c here: host flags remove weak attributes.

#include "ui/ui_svc.h"

uint32_t ui_svc_features(void)
{
    return ui_svc_feat_voice()
         | ui_svc_feat_data()
         | ui_svc_feat_storage()
         | ui_svc_feat_radio()
         | ui_svc_feat_ext();
}
