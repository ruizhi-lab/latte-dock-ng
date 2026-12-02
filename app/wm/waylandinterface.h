/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef WAYLANDINTERFACE_H
#define WAYLANDINTERFACE_H

// local
#include <QStringList>
#include <config-latte.h>
#include "abstractwindowinterface.h"
#include "windowinfowrap.h"

// Qt
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>

// KDE
#include <KWindowEffects>

namespace KWayland {
namespace Client {
class PlasmaWindow;
class PlasmaShell;
class PlasmaWindowManagement;
class PlasmaVirtualDesktopManagement;
}
}


namespace Latte {
class Corona;
namespace Private {
//! this class is used to create the struts inside wayland
class GhostWindow;
}
}

namespace Latte {
namespace WindowSystem {
class PlasmaPanelTracker;

class WaylandInterface : public AbstractWindowInterface
{
    Q_OBJECT

public:
    explicit WaylandInterface(QObject *parent = nullptr);
    ~WaylandInterface() override;

    void setViewExtraFlags(QObject *view, bool isPanelWindow = true, Latte::Types::Visibility mode = Latte::Types::WindowsGoBelow) override;
    void setViewStruts(QWindow &view, QScreen &screen, const QRect &rect,
                       Plasma::Types::Location location) override;
    void setWindowOnActivities(const WindowId &wid, const QStringList &nextactivities) override;

    void removeViewStruts(QWindow &view) override;

    WindowId activeWindow() override;
    WindowInfoWrap requestInfo(WindowId wid) override;
    WindowInfoWrap requestInfoActive() override;
    QList<QRect> plasmaPanelGeometries() override;
    QList<QRect> livePlasmaPanelGeometries() override;

    void skipTaskBar(const QDialog &dialog) override;
    void slideWindow(QWindow &view, Slide location) override;
    void enableBlurBehind(QWindow &view) override;

    void requestActivate(WindowId wid) override;
    void requestClose(WindowId wid) override;
    void requestMoveWindow(WindowId wid, QPoint from) override;
    void requestToggleIsOnAllDesktops(WindowId wid) override;
    void requestToggleKeepAbove(WindowId wid) override;
    void requestToggleMinimized(WindowId wid) override;
    void requestToggleMaximized(WindowId wid) override;
    void setKeepAbove(WindowId wid, bool active) override;
    void setKeepBelow(WindowId wid, bool active) override;

    bool windowCanBeDragged(WindowId wid) override;
    bool windowCanBeMaximized(WindowId wid) override;

    QIcon iconFor(WindowId wid) override;
    WindowId winIdFor(QString appId, QRect geometry) override;
    WindowId winIdFor(QString appId, QString title) override;

    AppData appDataFor(WindowId wid) override;

    void setActiveEdge(QWindow *view, bool active)  override;

    void switchToNextVirtualDesktop() override;
    void switchToPreviousVirtualDesktop() override;
    void activateVirtualDesktop(const QString &id) override;

    void setFrameExtents(QWindow *view, const QMargins &margins) override;
    void setInputMask(QWindow *window, const QRect &rect) override;

    void registerIgnoredWindow(WindowId wid) override;
    void unregisterIgnoredWindow(WindowId wid) override;

    void initWindowManagement(KWayland::Client::PlasmaWindowManagement *windowManagement);

    //! VirtualDesktopsSupport
    void initVirtualDesktopManagement(KWayland::Client::PlasmaVirtualDesktopManagement *virtualDesktopManagement);


private Q_SLOTS:
    void updateWindow();
    void updateWindowGeometry();
    void updateWindowTitle();
    void updateWindowCache();
    void windowUnmapped();

private:
    bool isAcceptableWindow(const KWayland::Client::PlasmaWindow *w);
    bool isValidWindow(const KWayland::Client::PlasmaWindow *w);
    bool isFullScreenWindow(const KWayland::Client::PlasmaWindow *w) const;
    bool isPlasmaPanel(const KWayland::Client::PlasmaWindow *w) const;
    bool isSidepanel(const KWayland::Client::PlasmaWindow *w) const;
    QList<KWayland::Client::PlasmaWindow *> managedWindows() const;
    void windowCreatedProxy(KWayland::Client::PlasmaWindow *w);
    void trackWindow(KWayland::Client::PlasmaWindow *w);
    void untrackWindow(KWayland::Client::PlasmaWindow *w);

    KWayland::Client::PlasmaWindow *windowFor(WindowId wid);
    KWayland::Client::PlasmaShell *waylandCoronaInterface() const;

    //! VirtualDesktopsSupport
    void setCurrentDesktop(QString desktop);
    void addDesktop(const QString &id, quint32 position);


private:
    friend class Private::GhostWindow;
    mutable QMap<QWindow *, Private::GhostWindow *> m_ghostWindows;

    //! Cache last strut parameters per view to avoid recreating GhostWindow
    //! (a heavy QQuickView with Wayland layer-shell surface) when nothing changed.
    struct StrutCacheEntry
    {
        QRect rect;
        Plasma::Types::Location location{Plasma::Types::Floating};
        QString screenName;
    };

    mutable QHash<QWindow *, StrutCacheEntry> m_strutCache;

    QPointer<KWayland::Client::PlasmaWindowManagement> m_windowManagement;
    PlasmaPanelTracker *m_panelTracker{nullptr};

    //! Windows whose PlasmaWindow signals are connected, see trackWindow().
    QSet<WindowId> m_trackedWindows;

    //! VirtualDesktopsSupport
    QPointer<KWayland::Client::PlasmaVirtualDesktopManagement> m_virtualDesktopManagement;
    QStringList m_desktops;


    Latte::Corona *m_corona{nullptr};
};

}
}

#endif // WAYLANDINTERFACE_H
