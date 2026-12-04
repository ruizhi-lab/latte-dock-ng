/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "activityservice.h"

namespace Latte {
namespace Tasks {

ActivityService::ActivityService(QObject *parent)
  : QObject(parent)
  , m_consumer(this)
{
    connect(&m_consumer, &KActivities::Consumer::serviceStatusChanged, this, [this](KActivities::Consumer::ServiceStatus) { updateRunning(); });
    updateRunning();
}

bool
ActivityService::running() const
{ return m_running; }

void
ActivityService::updateRunning()
{
    const bool running = m_consumer.serviceStatus() == KActivities::Consumer::Running;
    if (m_running == running) {
        return;
    }

    m_running = running;
    Q_EMIT runningChanged();
}

}
}
