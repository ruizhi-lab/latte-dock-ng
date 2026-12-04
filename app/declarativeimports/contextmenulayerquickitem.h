/*
    SPDX-FileCopyrightText: 2022 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef CONTEXTMENULAYERQUICKITEM_H
#define CONTEXTMENULAYERQUICKITEM_H

// Qt
#include <QHash>
#include <QVariantList>
#include <QMenu>
#include <QMetaMethod>
#include <QQuickItem>
#include <QQuickView>
#include <QPointer>
#include <QMouseEvent>
#include <QObject>
#include <QtQml/qqmlregistration.h>

// Plasma
#include <Plasma/Plasma>

namespace Plasma {
class Applet;
class Containment;
class Types;
}

namespace Latte {
class View;
}

namespace Latte {

class ContextMenuLayerQuickItem : public QQuickItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ContextMenuLayer)
    Q_PROPERTY(bool menuIsShown READ menuIsShown NOTIFY menuChanged)
    Q_PROPERTY(QObject *view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(bool closeActiveWindowEnabled READ closeActiveWindowEnabled WRITE setCloseActiveWindowEnabled NOTIFY closeActiveWindowEnabledChanged)

public:
    ContextMenuLayerQuickItem(QQuickItem *parent = nullptr);
    ~ContextMenuLayerQuickItem() override;

    QObject *view() const;
    void setView(QObject *view);

    bool menuIsShown() const;
    Q_INVOKABLE QString widgetName(int appletId) const;
    Q_INVOKABLE QVariantList widgetEditActions(int appletId);
    Q_INVOKABLE void triggerWidgetEditAction(int appletId, const QString &actionId);

    bool closeActiveWindowEnabled() const;
    void setCloseActiveWindowEnabled(bool enabled);

Q_SIGNALS:
    void menuChanged();
    void viewChanged();
    void closeActiveWindowEnabledChanged();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private Q_SLOTS:
    void onMenuAboutToHide();

private:
    Plasma::Applet *editedWidget(int appletId) const;
    void showMenu(Plasma::Applet *applet, const QString &trigger, const QPoint &position);
    QHash<QString, QAction *> addAppletActions(QMenu *desktopMenu, Plasma::Applet *applet, const QString &trigger);
    void addContainmentActions(QMenu *desktopMenu, const QString &trigger);
    void updateAppletContainsMethod();

    QPoint popUpRelevantToParent(const QRect &parentItem, const QRect popUpRect);
    QPoint popUpRelevantToGlobalPoint(const QRect &parentItem, const QRect popUpRect);

    QPoint popUpTopLeft(Plasma::Applet *applet, const QRect popUpRect);

    Plasma::Containment *containmentById(uint id);


private:
    Plasma::Types::ItemStatus m_lastContainmentStatus{Plasma::Types::UnknownStatus};

    QPointer<QMenu> m_contextMenu;
    QMetaMethod m_appletContainsMethod;
    //! The containment root item that implements appletContainsPos(). It is
    //! recreated with the containment QML while the cached QMetaMethod stays
    //! valid, so the item must be guarded independently of the method.
    QPointer<QQuickItem> m_appletContainsMethodItem;

    Latte::View *m_latteView{nullptr};
    bool m_closeActiveWindowEnabled{false};

    friend class Latte::View;
};

}

#endif // DOCKMENUMANAGER_H
