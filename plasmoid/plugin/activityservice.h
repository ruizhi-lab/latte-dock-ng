/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef ACTIVITYSERVICE_H
#define ACTIVITYSERVICE_H

#include <KActivities/Consumer>

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace Latte {
namespace Tasks {

class ActivityService : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ActivityService)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)

  public:
    explicit ActivityService(QObject *parent = nullptr);

    bool running() const;

  Q_SIGNALS:
    void runningChanged();

  private:
    void updateRunning();

    KActivities::Consumer m_consumer;
    bool m_running{ false };
};

}
}

#endif
