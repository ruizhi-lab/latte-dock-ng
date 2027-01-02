#include <QCoreApplication>
#include <QDBusConnection>
#include <QEvent>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPointF>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringList>
#include <QVariant>
#include <QWindow>

#include <chrono>
#include <thread>

static int collectAppletItems(QQuickItem *item, QList<QQuickItem *> &out)
{
    if (!item) {
        return 0;
    }
    int count = 0;
    const QString cls = QString::fromLatin1(item->metaObject()->className());
    if (cls.startsWith(QStringLiteral("AppletItem_")) || cls == QLatin1String("AppletItem")) {
        out.append(item);
        ++count;
    }
    for (QQuickItem *child : item->childItems()) {
        count += collectAppletItems(child, out);
    }
    return count;
}

static QQuickItem *findFloatingGapPropertyItem(QQuickItem *item)
{
    if (!item) {
        return nullptr;
    }
    if (item->property("hasFloatingGapInputEventsDisabled").isValid()) {
        return item;
    }
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = findFloatingGapPropertyItem(child)) {
            return found;
        }
    }
    return nullptr;
}

class InputSimPosProbe : public QObject
{
    Q_OBJECT
public:
    explicit InputSimPosProbe(QObject *parent) : QObject(parent)
    {
        qApp->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress && watched) {
            const QByteArray cls = watched->metaObject()->className();
            if (cls.startsWith("TaskMouseArea")) {
                ++m_taskPressCount;
            }
        }
        return QObject::eventFilter(watched, event);
    }

public Q_SLOTS:
    QString items()
    {
        QString out;
        for (QWindow *w : QGuiApplication::allWindows()) {
            const QString cls = QString::fromLatin1(w->metaObject()->className());
            if (cls != QLatin1String("Latte::OriginalView")) {
                continue;
            }
            auto *qw = qobject_cast<QQuickWindow *>(w);
            QList<QQuickItem *> list;
            if (qw && qw->contentItem()) {
                collectAppletItems(qw->contentItem(), list);
            }
            QQuickItem *fgItem = qw && qw->contentItem() ? findFloatingGapPropertyItem(qw->contentItem()) : nullptr;
            const int fgp = fgItem ? (fgItem->property("hasFloatingGapInputEventsDisabled").toBool() ? 1 : 0) : -1;
            out += QStringLiteral("WIN %1 inEdit=%2 bp=%3 pos=%4,%5 size=%6x%7 fgp=%8\n")
                       .arg(w->title().section(QLatin1Char(' '), 0, 0))
                       .arg(w->property("inEditMode").toBool() ? 1 : 0)
                       .arg(w->property("blueprintEditing").toBool() ? 1 : 0)
                       .arg(w->x())
                       .arg(w->y())
                       .arg(w->width())
                       .arg(w->height())
                       .arg(fgp);
            for (QQuickItem *it : list) {
                const QPointF gc = it->mapToGlobal(QPointF(it->width() / 2.0, it->height() / 2.0));
                out += QStringLiteral("ITEM win=%1 id=%2 plugin=%3 gx=%4 gy=%5 w=%6 h=%7 canSort=%8 isDrag=%9\n")
                           .arg(w->title().section(QLatin1Char(' '), 0, 0))
                           .arg(it->property("backendAppletId").toInt())
                           .arg(it->property("pluginName").toString())
                           .arg(gc.x(), 0, 'f', 1)
                           .arg(gc.y(), 0, 'f', 1)
                           .arg(it->width(), 0, 'f', 1)
                           .arg(it->height(), 0, 'f', 1)
                           .arg(it->property("canSortApplet").toBool() ? 1 : 0)
                           .arg(it->property("isSortDragging").toBool() ? 1 : 0);
            }
        }
        return out;
    }

    QString popupSummary()
    {
        QString out;
        for (QWindow *w : QGuiApplication::allWindows()) {
            if (!w->isVisible()) {
                continue;
            }
            const QString title = w->title();
            const QString cls = QString::fromLatin1(w->metaObject()->className());
            if (cls == QLatin1String("Latte::OriginalView") || title.contains(QStringLiteral("#view#"))
                || title.contains(QStringLiteral("#subwindow#")) || title.contains(QStringLiteral("configview#")) || cls.contains(QStringLiteral("GhostWindow"))) {
                continue;
            }
            if (w->width() <= 0 || w->height() <= 0) {
                continue;
            }
            out += QStringLiteral("POP class=%1 type=%2 w=%3 h=%4 title=%5\n")
                       .arg(cls)
                       .arg(static_cast<int>(w->type()))
                       .arg(w->width())
                       .arg(w->height())
                       .arg(title);
        }
        return out;
    }

    QString closePopups()
    {
        int closed = 0;
        for (QWindow *w : QGuiApplication::allWindows()) {
            if (!w->isVisible()) {
                continue;
            }
            const QString title = w->title();
            const QString cls = QString::fromLatin1(w->metaObject()->className());
            if (cls == QLatin1String("Latte::OriginalView") || title.contains(QStringLiteral("#view#"))
                || title.contains(QStringLiteral("#subwindow#")) || title.contains(QStringLiteral("configview#")) || cls.contains(QStringLiteral("GhostWindow"))) {
                continue;
            }
            if (w->width() <= 0 || w->height() <= 0) {
                continue;
            }
            const int wt = static_cast<int>(w->type());
            if (wt == 9 || wt == 13 || cls.contains(QLatin1String("Menu")) || cls.contains(QLatin1String("Dialog"))
                || cls.contains(QLatin1String("AppletPopup")) || cls.contains(QLatin1String("Dashboard"))) {
                w->close();
                ++closed;
            }
        }
        return QStringLiteral("closed %1").arg(closed);
    }

    QString setBlueprint(bool on)
    {
        for (QWindow *w : QGuiApplication::allWindows()) {
            if (QString::fromLatin1(w->metaObject()->className()) == QLatin1String("Latte::OriginalView")) {
                w->setProperty("blueprintEditing", on);
                return QStringLiteral("blueprint=%1").arg(w->property("blueprintEditing").toBool() ? 1 : 0);
            }
        }
        return QStringLiteral("no-view");
    }

    QString taskPressCount()
    {
        return QString::number(m_taskPressCount);
    }

    QString clearEvents()
    {
        m_taskPressCount = 0;
        return QStringLiteral("ok");
    }

private:
    int m_taskPressCount{0};
};

static void registerProbeLater()
{
    std::thread([]() {
        for (int i = 0; i < 100 && !QCoreApplication::instance(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
        QMetaObject::invokeMethod(qApp, []() {
            // Heap-allocated with no parent and intentionally never deleted: avoids
            // parent-driven deletion plus atexit/static destructor double-free on exit.
            auto *probe = new InputSimPosProbe(nullptr);
            QDBusConnection::sessionBus().registerObject(QStringLiteral("/Probe"), probe, QDBusConnection::ExportAllSlots);
            QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.latte.inputsimprobe"));
        }, Qt::QueuedConnection);
    }).detach();
}

__attribute__((constructor)) static void init_inputsimposprobe()
{
    registerProbeLater();
}

#include "inputsimposprobe.moc"
