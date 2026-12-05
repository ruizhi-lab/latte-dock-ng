/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTE_TASKMODELCOMPAT_H
#define LATTE_TASKMODELCOMPAT_H

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace Latte::Tasks {

class TaskModelCompat : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

  public:
    Q_INVOKABLE bool requiresDelegateGeometry(const QObject *model) const
    {
        // Inspect the loaded model. QML can coerce a delegate to a QRect on older Plasma.
        return model && model->metaObject()->indexOfMethod("requestPublishDelegateGeometry(QModelIndex,QRect,QObject*)") >= 0;
    }
};

}

#endif
